#include "DrumMachine.h"

namespace torquise
{
namespace
{
    float expMap (float v, float lo, float hi) noexcept
    {
        return lo * std::pow (hi / lo, juce::jlimit (0.0f, 127.0f, v) / 127.0f);
    }
    float tauMul (double seconds, double sr) noexcept { return (float) std::exp (-1.0 / juce::jmax (1.0, seconds * sr)); }
    double octaveRate (float v) noexcept { return std::pow (2.0, (juce::jlimit (0.0f, 127.0f, v) - 64.0) / 64.0); }

    enum Row { PC = 0, OH, CH, HT, LT, SD, BD };
    constexpr std::array<double, 6> hhRatios { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

    /** Index of the decay and colour parameters of a row's voice (into p[]). */
    int decayIndex (int row) { switch (row) { case BD: return 4; case SD: return 3; case HT: case LT: return 3; case CH: return 2; case OH: return 3; default: return 5; } }
    int colourIndex (int row) { switch (row) { case BD: case SD: case PC: return 2; default: return -1; } }
}

void DrumMachine::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    out.setSize (2, juce::jmax (1, maxBlockSize));
    strip.prepare (sr);
    for (auto& v : voices) v.active = false;
    numPending = numNoteOffs = 0;
    clock = 0;
    toneL.reset(); toneR.reset();
    lastTone = -1.0f;
}

void DrumMachine::start (const Trig& t, const Params& prm)
{
    auto& v = voices[(size_t) t.row];
    v = Voice();
    v.active = true;
    v.row = t.row;
    v.vel = t.vel;
    v.p = t.p;
    const auto& p = t.p;
    const double sr = sampleRate;

    // CH chokes OH (as on the 808/909)
    if (t.row == CH && voices[OH].active)
        voices[OH].killStep = 1.0f / (float) (0.004 * sr);

    const bool soft = prm.softAttack;
    v.attackEnv = 0.0f;
    v.attackInc = 1.0f / (float) ((soft ? 0.004 : 0.0005) * sr);

    float pan = 0.0f;   // -1..1
    switch (t.row)
    {
        case BD:
            v.pitchEnv = 1.0f + p[3] / 127.0f * 7.0f;  v.pitchMul = tauMul (0.025, sr);
            v.amp = 1.0f;   v.ampMul = tauMul (expMap (p[4], 0.05f, 1.2f), sr);
            v.amp2 = p[2] / 127.0f * 0.6f;  v.amp2Mul = tauMul (0.003, sr);    // click
            break;
        case SD:
            v.amp = 1.0f;   v.ampMul = tauMul (expMap (p[3], 0.03f, 0.4f), sr);         // tone
            v.amp2 = 1.0f;  v.amp2Mul = tauMul (expMap (p[3], 0.05f, 0.6f), sr);       // noise
            v.f1.setup (sr, 3200.0, 0.8);
            break;
        case HT: case LT:
            v.pitchEnv = 1.35f;  v.pitchMul = tauMul (0.06, sr);
            v.amp = 1.0f;   v.ampMul = tauMul (expMap (p[3], 0.08f, 1.2f), sr);
            pan = (t.row == LT ? -1.0f : 1.0f) * p[4] / 127.0f * 0.6f;
            break;
        case CH: case OH:
            v.amp = 1.0f;
            v.ampMul = tauMul (t.row == CH ? expMap (p[2], 0.01f, 0.25f) : expMap (p[3], 0.08f, 1.5f), sr);
            v.f1.setup (sr, 9000.0, 1.2);
            v.f2.setup (sr, 7000.0, 0.7);
            pan = (t.row == CH ? -1.0f : 1.0f) * p[4] / 127.0f * 0.35f;
            for (size_t k = 0; k < v.hhPh.size(); ++k) v.hhPh[k] = rng.nextDouble();
            break;
        default: // PC: 2-op FM
            v.amp = 1.0f;   v.ampMul = tauMul (expMap (p[5], 0.02f, 1.0f), sr);
            v.amp2 = 1.0f;  v.amp2Mul = tauMul (0.03, sr);                              // index env
            v.attackInc = 1.0f / (float) (expMap (p[4], soft ? 0.004f : 0.0005f, 0.05f) * sr);
            pan = (p[6] - 64.0f) / 64.0f;
            break;
    }

    // sample mode
    if (prm.sampleMode[(size_t) t.row] && slots[(size_t) t.row].get() != nullptr)
    {
        v.sample = true;
        v.pos = 0.0;
        v.rate = octaveRate (p[1]);
        const float decay = p[(size_t) decayIndex (t.row)];
        v.amp = 1.0f;
        v.ampMul = decay >= 126.5f ? 1.0f : tauMul (expMap (decay, 0.05f, 3.0f), sr);
        const int ci = colourIndex (t.row);
        const float cutoff = ci < 0 ? 18000.0f : 200.0f * std::pow (2.0f, p[(size_t) ci] / 127.0f * 6.5f);
        v.f1.setup (sr, cutoff, 0.707);
        v.f2.setup (sr, cutoff, 0.707);
    }

    pan = juce::jlimit (-1.0f, 1.0f, pan);
    v.panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * juce::MathConstants<float>::sqrt2;
    v.panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * juce::MathConstants<float>::sqrt2;
}

void DrumMachine::render (Voice& v, float& outL, float& outR)
{
    const double sr = sampleRate;
    const auto& p = v.p;
    float x = 0.0f, xr = 0.0f;
    bool stereo = false;

    if (v.sample)
    {
        const auto* s = slots[(size_t) v.row].get();
        if (s == nullptr || v.pos >= s->length() - 1) { v.active = false; return; }
        const int len = s->length();
        x  = v.f1.process (audio::hermite (s->audio.getReadPointer (0), len, v.pos)).low;
        xr = v.f2.process (audio::hermite (s->audio.getReadPointer (1), len, v.pos)).low;
        stereo = true;
        v.pos += v.rate;
        v.amp *= v.ampMul;
    }
    else switch (v.row)
    {
        case BD:
        {
            const double f = (35.0 + p[1] / 127.0 * 55.0) * v.pitchEnv;
            v.ph1 += f / sr;
            const float click = v.amp2 * (rng.nextFloat() * 2.0f - 1.0f);
            const float drive = 1.0f + p[2] / 127.0f * 3.0f;
            x = std::tanh ((float) std::sin (juce::MathConstants<double>::twoPi * v.ph1) * v.amp * drive + click) / std::tanh (drive);
            v.pitchEnv = 1.0f + (v.pitchEnv - 1.0f) * v.pitchMul;
            v.amp *= v.ampMul;
            v.amp2 *= v.amp2Mul;
            break;
        }
        case SD:
        {
            const double r = octaveRate (p[1]);
            v.ph1 += 180.0 * r / sr;
            v.ph2 += 330.0 * r / sr;
            const float tone = 0.6f * (float) std::sin (juce::MathConstants<double>::twoPi * v.ph1)
                             + 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * v.ph2);
            const float noise = v.f1.process (rng.nextFloat() * 2.0f - 1.0f).band * 2.0f;
            const float c = p[2] / 127.0f;
            x = tone * v.amp * (1.0f - 0.6f * c) + noise * v.amp2 * (0.3f + 0.7f * c);
            v.amp *= v.ampMul;
            v.amp2 *= v.amp2Mul;
            break;
        }
        case HT: case LT:
        {
            const double base = v.row == LT ? 60.0 * std::pow (3.0, p[1] / 127.0) : 110.0 * std::pow (3.0, p[2] / 127.0);
            v.ph1 += base * v.pitchEnv / sr;
            x = (float) std::sin (juce::MathConstants<double>::twoPi * v.ph1) * v.amp;
            v.pitchEnv = 1.0f + (v.pitchEnv - 1.0f) * v.pitchMul;
            v.amp *= v.ampMul;
            break;
        }
        case CH: case OH:
        {
            const double r = octaveRate (p[1]);
            float sum = 0.0f;
            for (size_t k = 0; k < hhRatios.size(); ++k)
            {
                v.hhPh[k] += hhRatios[k] * 2.0 * r / sr;
                v.hhPh[k] -= std::floor (v.hhPh[k]);
                sum += v.hhPh[k] < 0.5 ? 1.0f : -1.0f;
            }
            const float band = v.f1.process (sum / 6.0f).band;
            x = v.f2.process (band).high * v.amp * 2.5f;
            v.amp *= v.ampMul;
            break;
        }
        default: // PC
        {
            const double fc = 150.0 * std::pow (16.0, p[1] / 127.0);
            const double ratio = 1.0 + p[2] / 127.0 * 3.0;
            const double index = p[3] / 127.0 * 8.0 * v.amp2;
            v.ph2 += fc * ratio / sr;
            v.ph1 += fc / sr;
            const double mod = std::sin (juce::MathConstants<double>::twoPi * v.ph2) * index;
            x = (float) std::sin (juce::MathConstants<double>::twoPi * v.ph1 + mod) * v.amp;
            v.amp *= v.ampMul;
            v.amp2 *= v.amp2Mul;
            break;
        }
    }

    if (v.attackEnv < 1.0f) v.attackEnv = juce::jmin (1.0f, v.attackEnv + v.attackInc);
    if (v.killStep > 0.0f) v.kill = juce::jmax (0.0f, v.kill - v.killStep);
    const float g = v.vel * audio::knobToGain (p[0]) * v.attackEnv * v.kill * 0.5f;   // headroom for 7 voices + accent
    if (! stereo) xr = x;
    outL += x * g * v.panL;
    outR += xr * g * v.panR;
    ++v.age;
    if (v.kill <= 0.0f || (v.age > 64 && v.amp < 1.0e-4f))
        v.active = false;
}

void DrumMachine::process (const BlockContext& ctx, const Params& prm, const StepEvent* events, int numEvents,
                           PatternStore& pat, bool fill, juce::MidiBuffer& midiOut)
{
    const int n = ctx.numSamples;
    out.clear (0, n);
    for (auto& s : slots) s.acquire (true);

    for (int e = 0; e < numEvents; ++e)
    {
        const auto ev = events[e];
        const int s = (int) (ev.step % PatternStore::etrSteps);
        const juce::int64 cycle = ev.step / PatternStore::etrSteps;
        currentStep.store (s);
        const bool accent = pat.getEtr (PatternStore::ac, s);

        for (int row = 0; row < numRows; ++row)
        {
            if (! pat.getEtr (row, s))
                continue;
            auto& attr = pat.etrAttr (row, s);
            const int cond = attr.condition.load();
            if (cond != 0)
            {
                const bool ok = evaluateCondition (cond, cycle, fill, lastCondition[(size_t) row]);
                if (cond < 9) lastCondition[(size_t) row] = ok;
                if (! ok) continue;
            }
            if (attr.probability.load() < 0.999f && rng.nextFloat() > attr.probability.load())
                continue;

            Trig t;
            t.row = row;
            t.vel = (float) attr.velocity.load() / 100.0f * (accent ? 1.35f : 1.0f);
            for (int k = 0; k < 7; ++k)
            {
                const float lock = pat.getEtrLock (row, s, k);
                t.p[(size_t) k] = std::isnan (lock) ? prm.voice[(size_t) row][(size_t) k] : lock;
            }
            const int ratchet = juce::jlimit (1, 8, attr.ratchet.load());
            for (int k = 0; k < ratchet; ++k)
            {
                t.at = clock + ev.offset + (juce::int64) (k * ctx.samplesPerStep / ratchet);
                if (numPending < (int) pending.size())
                    pending[(size_t) numPending++] = t;
            }
        }
    }

    auto* L = out.getWritePointer (0);
    auto* R = out.getWritePointer (1);
    std::array<float, numRows> peaks {};
    const float hold = 1.0f + prm.sRate / 127.0f * 31.0f;

    if (std::abs (prm.tone - lastTone) > 0.01f)
    {
        lastTone = prm.tone;
        const double fc = prm.tone < 64.0f ? 800.0 * std::pow (22.5, prm.tone / 64.0) : 2500.0;
        toneL.setup (sampleRate, fc, 0.707);
        toneR.setup (sampleRate, fc, 0.707);
    }
    const float shelf = prm.tone > 64.0f ? (prm.tone - 64.0f) / 63.0f * 1.8f : 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const juce::int64 now = clock + i;
        for (int k = 0; k < numPending;)
        {
            if (pending[(size_t) k].at <= now)
            {
                const auto& t = pending[(size_t) k];
                start (t, prm);
                if (prm.midiOn && numNoteOffs < (int) noteOffs.size())
                {
                    const int note = juce::jlimit (0, 127, prm.midiNote[(size_t) t.row]);
                    const auto velocity = (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (t.vel * 100.0f));
                    midiOut.addEvent (juce::MidiMessage::noteOn (prm.midiChannel, note, velocity), i);
                    noteOffs[(size_t) numNoteOffs++] = { now + (juce::int64) (0.06 * sampleRate), note };
                }
                pending[(size_t) k] = pending[(size_t) --numPending];
            }
            else ++k;
        }
        for (int k = 0; k < numNoteOffs;)
        {
            if (noteOffs[(size_t) k].at <= now)
            {
                midiOut.addEvent (juce::MidiMessage::noteOff (prm.midiChannel, noteOffs[(size_t) k].note), i);
                noteOffs[(size_t) k] = noteOffs[(size_t) --numNoteOffs];
            }
            else ++k;
        }

        float l = 0.0f, r = 0.0f;
        for (auto& v : voices)
            if (v.active)
            {
                float vl = 0.0f, vr = 0.0f;
                render (v, vl, vr);
                l += vl;
                r += vr;
                peaks[(size_t) v.row] = juce::jmax (peaks[(size_t) v.row], std::abs (vl));
            }

        // S Rate: sample & hold decimation
        if (hold > 1.01f)
        {
            if ((holdCounter += 1.0f) >= hold) { holdCounter -= hold; holdL = l; holdR = r; }
            l = holdL; r = holdR;
        }
        // Tone: low-pass below the centre, high shelf above
        if (prm.tone < 63.5f)      { l = toneL.process (l).low;  r = toneR.process (r).low; }
        else if (shelf > 0.0f)     { l += toneL.process (l).high * shelf; r += toneR.process (r).high * shelf; }

        L[i] = l;
        R[i] = r;
    }
    clock += n;
    if (! ctx.running)
    {
        numPending = 0;
        currentStep.store (-1);
    }
    for (int row = 0; row < numRows; ++row)
        rowLevel[(size_t) row].store (juce::jmax (peaks[(size_t) row], rowLevel[(size_t) row].load() * 0.8f));

    strip.process (L, R, n, prm.strip);
}

} // namespace torquise
