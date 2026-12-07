#include "RcySlicer.h"

namespace torquise
{
namespace
{
    float lockOr (float lock, float base) noexcept { return std::isnan (lock) ? base : lock; }

    /** 0..127 → seconds, exponential between lo and hi. */
    float expMap (float v, float lo, float hi) noexcept
    {
        return lo * std::pow (hi / lo, juce::jlimit (0.0f, 127.0f, v) / 127.0f);
    }
}

void RcySlicer::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    out.setSize (2, juce::jmax (1, maxBlockSize));
    strip.prepare (sr);
    for (auto& v : voices) v.active = false;
    numPending = 0;
    clock = 0;
}

void RcySlicer::schedule (const Trigger& t)
{
    if (numPending < (int) pending.size())
        pending[(size_t) numPending++] = t;
}

void RcySlicer::start (const Trigger& t)
{
    const auto* s = slot.get();
    if (s == nullptr || s->length() < 8)
        return;

    // Fade out whatever is playing (3 ms), start the next voice.
    const float killSamples = (float) (0.003 * sampleRate);
    for (auto& v : voices)
        if (v.active && v.killStep <= 0.0f)
            v.killStep = 1.0f / killSamples;

    auto& v = voices[(size_t) nextVoice];
    nextVoice = (nextVoice + 1) % (int) voices.size();

    const int k = juce::jlimit (0, SliceDetector::numSlices - 1, t.slice);
    v.start = (double) juce::jlimit (0, s->length() - 1, slices[(size_t) k].load());
    v.end   = (double) juce::jlimit ((int) v.start + 1, s->length(), slices[(size_t) k + 1].load());
    v.reverse = t.reverse;
    v.pos = t.reverse ? v.end - 1.0 : v.start;
    v.targetRate = t.rate;
    v.glideCoeff = t.glide <= 0.5f ? 0.0f : (float) std::exp (-1.0 / (expMap (t.glide, 0.005f, 0.5f) * sampleRate));
    v.rate = v.glideCoeff > 0.0f ? lastRate : t.rate;
    lastRate = t.rate;
    v.gain = t.gain;
    v.env = 0.0f;
    v.attacking = true;
    const float attackSec = t.attack <= 0.5f ? 0.0015f : expMap (t.attack, 0.0015f, 0.25f);
    v.attackInc = 1.0f / (float) juce::jmax (1.0, attackSec * sampleRate);
    v.decayMul = t.decay >= 126.5f ? 1.0f : (float) std::exp (-1.0 / (expMap (t.decay, 0.01f, 2.0f) * sampleRate));
    v.killGain = 1.0f;
    v.killStep = 0.0f;
    v.filter = t.filter;
    if (t.filter)
        for (auto& f : v.lp) { f.setup (sampleRate, t.cutoff, t.q); f.reset(); }
    v.active = true;
}

void RcySlicer::renderVoice (Voice& v, const Sample& s, float& l, float& r)
{
    const int len = s.length();
    if (v.glideCoeff > 0.0f)
        v.rate = v.targetRate + v.glideCoeff * (v.rate - v.targetRate);

    float a = audio::hermite (s.audio.getReadPointer (0), len, v.pos);
    float b = audio::hermite (s.audio.getReadPointer (1), len, v.pos);

    // envelope
    if (v.attacking)
    {
        v.env += v.attackInc;
        if (v.env >= 1.0f) { v.env = 1.0f; v.attacking = false; }
    }
    else
        v.env *= v.decayMul;

    // 2 ms fade before the slice boundary (declick)
    const double remaining = v.reverse ? (v.pos - v.start) : (v.end - v.pos);
    const double fadeLen = 0.002 * sampleRate * std::abs (v.rate);
    const float edge = remaining < fadeLen ? (float) juce::jmax (0.0, remaining / fadeLen) : 1.0f;

    if (v.killStep > 0.0f)
        v.killGain = juce::jmax (0.0f, v.killGain - v.killStep);

    const float g = v.gain * v.env * edge * v.killGain;
    if (v.filter)
    {
        a = v.lp[0].process (a).low;
        b = v.lp[1].process (b).low;
    }
    l += a * g;
    r += b * g;

    v.pos += v.reverse ? -std::abs (v.rate) : std::abs (v.rate);
    if (remaining <= 0.0 || v.killGain <= 0.0f || v.env < 1.0e-5f)
        v.active = false;
}

void RcySlicer::process (const BlockContext& ctx, const Params& p, const StepEvent* events, int numEvents,
                         PatternStore& pat, bool fill)
{
    const int n = ctx.numSamples;
    out.clear (0, n);
    slot.acquire (true);

    // ---- step events → triggers (with ratchets/rolls spread across the step) ----
    for (int e = 0; e < numEvents; ++e)
    {
        const auto ev = events[e];
        const int s = (int) (ev.step % PatternStore::rcySteps);
        const juce::int64 cycle = ev.step / PatternStore::rcySteps;
        currentStep.store (s);

        if (pat.getRcy (PatternStore::step, s) < 0.5f)
            continue;
        auto& attr = pat.rcyAttr (s);
        const int cond = attr.condition.load();
        if (cond != 0)
        {
            const bool ok = evaluateCondition (cond, cycle, fill, lastCondition);
            if (cond < 9) lastCondition = ok;
            if (! ok) continue;
        }
        if (attr.probability.load() < 0.999f && rng.nextFloat() > attr.probability.load())
            continue;

        Trigger t;
        const float tune   = lockOr (pat.getRcyLock (s, 0), p.tune);
        t.glide            = lockOr (pat.getRcyLock (s, 1), p.glide);
        t.attack           = lockOr (pat.getRcyLock (s, 2), p.attack);
        t.decay            = lockOr (pat.getRcyLock (s, 3), p.decay);
        const float fF     = lockOr (pat.getRcyLock (s, 4), p.filterF);
        const float fQ     = lockOr (pat.getRcyLock (s, 5), p.filterQ);

        t.slice = juce::roundToInt (pat.getRcy (PatternStore::slice, s) * (PatternStore::rcySlices - 1));
        const double semis = (pat.getRcy (PatternStore::pitch, s) - 0.5) * 24.0;
        t.rate = audio::tuneToRate (tune) * std::pow (2.0, semis / 12.0);
        t.reverse = pat.getRcy (PatternStore::reverse, s) > 0.5f;
        t.gain = juce::jmin (1.27f, (float) attr.velocity.load() / 100.0f);
        t.filter = p.filterOn;
        // Filter: global f (60 Hz..18 kHz, exponential) scaled by the lane (down to -5 octaves).
        const float baseHz = 60.0f * std::pow (300.0f, fF / 127.0f);
        t.cutoff = juce::jlimit (30.0f, 18000.0f, baseHz * std::pow (2.0f, -5.0f * (1.0f - pat.getRcy (PatternStore::filter, s))));
        t.q = 0.5f + fQ / 127.0f * 7.5f;

        const int rolls = juce::jmax (attr.ratchet.load(), 1 + juce::roundToInt (pat.getRcy (PatternStore::roll, s) * 7.0f));
        const double stepLen = ctx.samplesPerStep;
        for (int k = 0; k < rolls; ++k)
        {
            t.at = clock + ev.offset + (juce::int64) (k * stepLen / rolls);
            schedule (t);
        }
    }

    // ---- render ------------------------------------------------------------------
    auto* L = out.getWritePointer (0);
    auto* R = out.getWritePointer (1);
    const auto* s = slot.get();
    for (int i = 0; i < n; ++i)
    {
        const juce::int64 now = clock + i;
        for (int k = 0; k < numPending;)
        {
            if (pending[(size_t) k].at <= now)
            {
                start (pending[(size_t) k]);
                pending[(size_t) k] = pending[(size_t) --numPending];
            }
            else ++k;
        }
        float l = 0.0f, r = 0.0f;
        if (s != nullptr)
            for (auto& v : voices)
                if (v.active)
                    renderVoice (v, *s, l, r);
        L[i] = l;
        R[i] = r;
    }
    clock += n;
    if (! ctx.running)
    {
        numPending = 0;
        currentStep.store (-1);
    }

    // playhead of the newest voice
    float ph = -1.0f;
    if (s != nullptr && s->length() > 0)
        for (auto& v : voices)
            if (v.active && v.killStep <= 0.0f)
                ph = (float) (v.pos / s->length());
    playhead.store (ph);

    strip.process (L, R, n, p.strip);
}

} // namespace torquise
