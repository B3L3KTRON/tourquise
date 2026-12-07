#include "LoopTrack.h"

namespace torquise
{
namespace
{
    double blockFraction (int block) noexcept
    {
        return block >= 5 ? 0.25 : 1.0 / (double) (1 << juce::jlimit (0, 4, block));
    }

    double wrap (double x, double len) noexcept
    {
        if (len <= 0.0) return 0.0;
        x = std::fmod (x, len);
        return x < 0.0 ? x + len : x;
    }

    /** Grain size knob 0..127 → 10..500 ms (exponential). */
    double grainSeconds (float knob) noexcept
    {
        return 0.010 * std::pow (50.0, juce::jlimit (0.0f, 127.0f, knob) / 127.0);
    }
}

LoopTrack::LoopTrack() = default;

LoopTrack::~LoopTrack()
{
    delete armedBuffer.exchange (nullptr);
    delete recording;   // only non-null if destroyed mid-recording
}

void LoopTrack::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    out.setSize (2, juce::jmax (1, maxBlockSize));
    ring.setSize (2, (int) (sr * 20.0));
    ring.clear();
    ringWrite = 0;

    history.setSize (2, fftSize);
    history.clear();
    historyWrite = 0;
    for (int ch = 0; ch < 2; ++ch)
    {
        freezeMag[(size_t) ch].assign ((size_t) fftSize / 2 + 1, 0.0f);
        olaBuffer[(size_t) ch].assign ((size_t) fftSize, 0.0f);
    }
    fftWork.assign ((size_t) fftSize * 2, 0.0f);
    window.resize ((size_t) fftSize);
    for (int k = 0; k < fftSize; ++k)
        window[(size_t) k] = audio::hann ((float) k / (float) fftSize);

    fadeLength = juce::jmax (16, (int) (sr * 0.005));
    for (auto& f : hpf) { f.setup (sr, 150.0, 0.7071); f.reset(); }
    for (auto& s : sat) s.reset();

    volumeSm.prepare (sr, 0.01);  monoSm.prepare (sr, 0.01);   hpfSm.prepare (sr, 0.01);
    driveSm.prepare (sr, 0.01);   extSm.prepare (sr, 0.01);    freezeMix.prepare (sr, 0.05);
    dubGain.prepare (sr, 0.002);  fadeSm.prepare (sr, 0.5);
    lastCycle = lastStep = -1.0;
}

// ===========================================================================
// message thread

void LoopTrack::armRecording (int bars, double samplesPerStep, double sr)
{
    const int length = juce::jmax (64, (int) std::round (bars * 16.0 * samplesPerStep));
    const int fade = juce::jmax (16, (int) (sr * 0.005));
    auto s = std::make_unique<Sample>();
    s->audio.setSize (2, length + fade);
    s->audio.clear();
    s->name = "LiveREC " + juce::Time::getCurrentTime().formatted ("%H-%M-%S");
    if (auto* old = armedBuffer.exchange (s.release()))
        delete old;
}

const Sample* LoopTrack::takeFinishedRecording() noexcept
{
    return finished.exchange (nullptr);
}

// ===========================================================================
// helpers

double LoopTrack::sourcePosition (const Sample& s, const TrackParams& p, double phase) const noexcept
{
    const double frac = blockFraction (p.block);
    double start = p.block == 5 ? cycleRandomStart : (double) regionStart.load();
    if (p.grid && p.block != 5)
        start = std::floor (start / frac + 0.5) * frac;
    start = juce::jlimit (0.0, 1.0 - frac, start);
    const double local = p.reverse ? 1.0 - phase : phase;
    return (start + local * frac) * (double) s.length();
}

void LoopTrack::startDeclick (double fromPos, double fromRate) noexcept
{
    fadePos = fromPos;
    fadeRate = fromRate;
    fadeRemaining = fadeLength;
}

// ===========================================================================
// engines

void LoopTrack::renderNormal (const Sample& s, const TrackParams& p, const BlockContext& ctx, int i, float& l, float& r)
{
    const double steps = ctx.blockStartSteps + i * ctx.stepsPerSample;
    const double cycleSteps = p.bars * 16.0 * blockFraction (p.block);
    const double phase = wrap (steps, cycleSteps) / cycleSteps;
    const double pos = sourcePosition (s, p, phase);
    const double rate = (p.reverse ? -1.0 : 1.0) * blockFraction (p.block) * s.length() * ctx.stepsPerSample / cycleSteps;

    // A jump that is not the natural loop wrap gets a 5 ms crossfade.
    const double expected = lastReadPos + lastReadRate;
    double d = pos - expected;
    d -= s.length() * std::round (d / s.length());
    if (std::abs (d) > 4.0 + std::abs (rate) && fadeRemaining == 0)
        startDeclick (expected, lastReadRate);

    const int len = s.length();
    l = audio::hermite (s.audio.getReadPointer (0), len, pos);
    r = audio::hermite (s.audio.getReadPointer (1), len, pos);

    if (fadeRemaining > 0)
    {
        const float w = (float) fadeRemaining / (float) fadeLength;
        const float ol = audio::hermite (s.audio.getReadPointer (0), len, fadePos);
        const float orr = audio::hermite (s.audio.getReadPointer (1), len, fadePos);
        l = l * (1.0f - w) + ol * w;
        r = r * (1.0f - w) + orr * w;
        fadePos += fadeRate;
        --fadeRemaining;
    }
    lastReadPos = pos;
    lastReadRate = rate;
}

void LoopTrack::renderStretch (const Sample& s, const TrackParams& p, const BlockContext& ctx, int i, float& l, float& r)
{
    // WSOLA time stretch: Hann grains at 75 % overlap, each one started near
    // the tempo-locked position but shifted (±10 ms) to the offset whose
    // waveform best continues the previous grain (cross-correlation). This
    // keeps overlapping grains in phase, so tonal material does not comb-
    // filter or cancel, and pitch stays untouched.
    const int grainLen = juce::jmax (256, (int) (sampleRate * 0.046));
    const double steps = ctx.blockStartSteps + i * ctx.stepsPerSample;
    const double cycleSteps = p.bars * 16.0 * blockFraction (p.block);
    const double phase = wrap (steps, cycleSteps) / cycleSteps;
    const int len = s.length();
    const double dir = p.reverse ? -1.0 : 1.0;

    if (--grainClock <= 0)
    {
        grainClock = grainLen / 4;
        double start = sourcePosition (s, p, phase);

        if (lastGrain >= 0 && grains[(size_t) lastGrain].active)
        {
            const auto& prev = grains[(size_t) lastGrain];
            const int search = juce::jmax (8, (int) (sampleRate * 0.010));
            const int corrLen = juce::jmin (512, grainLen / 2);
            const float* a = s.audio.getReadPointer (0);
            const float* b = s.audio.getReadPointer (1);
            auto mono = [a, b, len] (double pos) { const int k = (int) wrap (std::floor (pos), len); return a[k] + b[k]; };

            double best = -1.0e30;
            int bestDelta = 0;
            for (int delta = -search; delta <= search; delta += 2)
            {
                double corr = 0.0;
                for (int m = 0; m < corrLen; m += 4)
                    corr += (double) mono (prev.pos + dir * m) * (double) mono (start + delta + dir * m);
                if (corr > best) { best = corr; bestDelta = delta; }
            }
            start += bestDelta;
        }

        for (int g = 0; g < (int) grains.size(); ++g)
            if (! grains[(size_t) g].active)
            {
                grains[(size_t) g] = { true, start, dir, 0, grainLen };
                lastGrain = g;
                break;
            }
    }

    l = r = 0.0f;
    for (auto& g : grains)
    {
        if (! g.active) continue;
        const float w = audio::hann ((float) g.age / (float) g.length);
        l += w * audio::hermite (s.audio.getReadPointer (0), len, wrap (g.pos, len));
        r += w * audio::hermite (s.audio.getReadPointer (1), len, wrap (g.pos, len));
        g.pos += g.rate;
        if (++g.age >= g.length) g.active = false;
    }
    l *= 0.5f;
    r *= 0.5f;
    lastReadPos = sourcePosition (s, p, phase);
    lastReadRate = 1.0;
}

void LoopTrack::renderGrain (const Sample& s, const TrackParams& p, const BlockContext& ctx, int i, float& l, float& r)
{
    const int grainLen = juce::jmax (64, (int) (sampleRate * grainSeconds (p.window)));
    const double steps = ctx.blockStartSteps + i * ctx.stepsPerSample;
    const double cycleSteps = p.bars * 16.0 * blockFraction (p.block);
    const double phase = wrap (steps, cycleSteps) / cycleSteps;
    const int len = s.length();

    if (--grainClock <= 0)
    {
        grainClock = grainLen / 4;
        const double jitter = ((double) rng.nextFloat() - 0.5) * (p.random / 127.0) * blockFraction (p.block) * len;
        for (auto& g : grains)
            if (! g.active)
            {
                g = { true, sourcePosition (s, p, phase) + jitter, (p.reverse ? -1.0 : 1.0) * audio::tuneToRate (p.tune), 0, grainLen };
                break;
            }
    }

    l = r = 0.0f;
    for (auto& g : grains)
    {
        if (! g.active) continue;
        const float w = audio::hann ((float) g.age / (float) g.length);
        l += w * audio::hermite (s.audio.getReadPointer (0), len, wrap (g.pos, len));
        r += w * audio::hermite (s.audio.getReadPointer (1), len, wrap (g.pos, len));
        g.pos += g.rate;
        if (++g.age >= g.length) g.active = false;
    }
    l *= 0.5f;
    r *= 0.5f;
}

void LoopTrack::renderDrill (const Sample& s, const TrackParams& p, const BlockContext& ctx, int i, float& l, float& r)
{
    const double steps = ctx.blockStartSteps + i * ctx.stepsPerSample;
    const double step = std::floor (steps);
    const int len = s.length();
    const float b = p.bleepy / 127.0f;

    if (! juce::exactlyEqual (step, lastStep))
    {
        lastStep = step;
        if (rng.nextFloat() < p.density / 127.0f)
        {
            const double frac = blockFraction (p.block);
            const double base = juce::jlimit (0.0, 1.0 - frac, (double) regionStart.load()) * len;
            double semis = 0.0;
            if (rng.nextFloat() < b * 0.5f) semis = 12.0 * (double) (rng.nextInt (3) - 1);
            else                           semis = std::round (((double) rng.nextFloat() - 0.5) * 2.0 * b * 12.0);
            const bool rev = p.reverse != (rng.nextFloat() < b * 0.3f);

            startDeclick (drillRemain > 0 ? drillPos : lastReadPos, drillRemain > 0 ? drillRate : lastReadRate);
            drillPos  = base + (double) rng.nextInt (16) / 16.0 * frac * len;
            drillRate = (rev ? -1.0 : 1.0) * audio::tuneToRate (p.tune) * std::pow (2.0, semis / 12.0);
            drillGate = (int) (ctx.samplesPerStep * (double) (1 << rng.nextInt (3)) * (1.0 - 0.7 * b));
            drillRemain = drillGate + fadeLength;
            drillAge = 0;
        }
    }

    if (drillRemain <= 0)
    {
        renderNormal (s, p, ctx, i, l, r);
        return;
    }

    const float env = drillAge < drillGate ? 1.0f : juce::jmax (0.0f, 1.0f - (float) (drillAge - drillGate) / (float) fadeLength);
    l = env * audio::hermite (s.audio.getReadPointer (0), len, wrap (drillPos, len));
    r = env * audio::hermite (s.audio.getReadPointer (1), len, wrap (drillPos, len));
    if (fadeRemaining > 0)
    {
        const float w = (float) fadeRemaining / (float) fadeLength;
        l = l * (1.0f - w) + w * audio::hermite (s.audio.getReadPointer (0), len, wrap (fadePos, len));
        r = r * (1.0f - w) + w * audio::hermite (s.audio.getReadPointer (1), len, wrap (fadePos, len));
        fadePos += fadeRate;
        --fadeRemaining;
    }
    drillPos += drillRate;
    ++drillAge;
    if (--drillRemain <= 0)
    {
        // hand back to tempo-locked playback with a crossfade
        startDeclick (drillPos, drillRate);
    }
    lastReadPos = drillPos;
    lastReadRate = drillRate;
}

void LoopTrack::renderExtIn (const TrackParams& p, float& l, float& r)
{
    const int grainLen = juce::jmax (64, (int) (sampleRate * grainSeconds (p.window)));
    const int ringLen = ring.getNumSamples();
    const double rate = (p.reverse ? -1.0 : 1.0) * audio::tuneToRate (p.tune);

    if (--grainClock <= 0)
    {
        grainClock = grainLen / 4;
        // Start far enough behind the write head that a grain never
        // overtakes it, plus a random delay of up to 2 s.
        const double delay = grainLen * juce::jmax (1.0, std::abs (rate)) + 64.0
                             + rng.nextFloat() * (p.random / 127.0) * sampleRate * 2.0;
        for (auto& g : grains)
            if (! g.active)
            {
                g = { true, (double) ringWrite - delay, rate, 0, grainLen };
                break;
            }
    }

    l = r = 0.0f;
    for (auto& g : grains)
    {
        if (! g.active) continue;
        const float w = audio::hann ((float) g.age / (float) g.length);
        l += w * audio::hermite (ring.getReadPointer (0), ringLen, wrap (g.pos, ringLen));
        r += w * audio::hermite (ring.getReadPointer (1), ringLen, wrap (g.pos, ringLen));
        g.pos += g.rate;
        if (++g.age >= g.length) g.active = false;
    }
    l *= 0.5f;
    r *= 0.5f;
}

// ===========================================================================
// freeze

void LoopTrack::freezeCapture()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        std::fill (fftWork.begin(), fftWork.end(), 0.0f);
        const float* h = history.getReadPointer (ch);
        for (int k = 0; k < fftSize; ++k)
            fftWork[(size_t) k] = h[(historyWrite + k) % fftSize] * window[(size_t) k];
        fft.performRealOnlyForwardTransform (fftWork.data(), true);
        for (int b = 0; b <= fftSize / 2; ++b)
            freezeMag[(size_t) ch][(size_t) b] = std::hypot (fftWork[(size_t) (2 * b)], fftWork[(size_t) (2 * b + 1)]);
        std::fill (olaBuffer[(size_t) ch].begin(), olaBuffer[(size_t) ch].end(), 0.0f);
    }
    olaRead = 0;
    hopCounter = 0;
    // Random-phase resynthesis of a Hann-windowed frame at 75 % overlap
    // comes out at ~0.75 × the original RMS; compensate.
    freezeGainCorrection = 1.0f / 0.75f;
}

void LoopTrack::freezeSynthesiseFrame()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& mag = freezeMag[(size_t) ch];
        for (int b = 0; b <= fftSize / 2; ++b)
        {
            const float ph = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            fftWork[(size_t) (2 * b)]     = mag[(size_t) b] * std::cos (ph);
            fftWork[(size_t) (2 * b + 1)] = mag[(size_t) b] * std::sin (ph);
        }
        fftWork[1] = 0.0f;   // DC is real
        fft.performRealOnlyInverseTransform (fftWork.data());
        auto& ola = olaBuffer[(size_t) ch];
        for (int k = 0; k < fftSize; ++k)
            ola[(size_t) ((olaRead + k) % fftSize)] += fftWork[(size_t) k] * window[(size_t) k] * freezeGainCorrection;
    }
}

// ===========================================================================
// recording

void LoopTrack::processRecording (const BlockContext& ctx, const TrackParams& p, int i, double steps, float inL, float inR)
{
    const int state = recState.load();

    // edges of the Rec button
    if (p.rec && ! wasRec)
    {
        if (p.dub && slot.get() != nullptr && p.mode == 0 && p.sync == 0)
            recState.store (recDubArmed);
        else
            recState.store (recArmed);
    }
    else if (! p.rec && wasRec)
    {
        if (state == recRecording)      finishRecording (ctx);           // punch out early
        else if (state == recArmed)     recState.store (recIdle);
        else if (state == recDubArmed)  recState.store (recIdle);
    }
    wasRec = p.rec;

    switch (recState.load())
    {
        case recArmed:
        {
            if (! ctx.running || armedBuffer.load() == nullptr)
                break;
            const double cycleSteps = p.bars * 16.0;
            const double prev = steps - ctx.stepsPerSample;
            if (! juce::exactlyEqual (std::floor (steps / cycleSteps), std::floor (prev / cycleSteps)) || std::abs (wrap (steps, cycleSteps)) < 1.0e-9)
            {
                recording = armedBuffer.exchange (nullptr);
                recFade = fadeLength;
                recLength = recording->audio.getNumSamples() - recFade;
                recWrite = 0;
                recCycleSteps = cycleSteps;
                recState.store (recRecording);
            }
            break;
        }
        case recRecording:
        {
            recording->audio.setSample (0, recWrite, inL);
            recording->audio.setSample (1, recWrite, inR);
            ++recWrite;
            recProgress.store ((float) recWrite / (float) recLength);
            if (recWrite >= recLength + recFade)
                finishRecording (ctx);
            break;
        }
        case recDubArmed:
        {
            // start on the next loop-cycle boundary of the current region
            const double cycleSteps = p.bars * 16.0 * blockFraction (p.block);
            const double prev = steps - ctx.stepsPerSample;
            if (ctx.running && ! juce::exactlyEqual (std::floor (steps / cycleSteps), std::floor (prev / cycleSteps)))
                recState.store (recDubbing);
            break;
        }
        case recDubbing:
        {
            auto* s = slot.get();
            const float g = dubGain.next (p.rec ? 1.0f : 0.0f);
            if (s == nullptr || (! p.rec && g < 1.0e-4f))
            {
                recState.store (recIdle);
                break;
            }
            const int len = s->length();
            const int idx = (int) wrap (std::floor (lastReadPos), len);
            const float keep = 1.0f - g * (1.0f - p.dubFeedback / 127.0f);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = s->audio.getWritePointer (ch);
                d[idx] = d[idx] * keep + (ch == 0 ? inL : inR) * g;
            }
            dubDirty.store (true);
            break;
        }
        default: break;
    }
    juce::ignoreUnused (i);
}

void LoopTrack::finishRecording (const BlockContext& ctx)
{
    if (recording == nullptr)
        return;

    auto& a = recording->audio;
    const int written = juce::jmin (recWrite, recLength);
    const int fade = juce::jmin (recFade, juce::jmax (0, recWrite - written), written);

    // Equal-power crossfade of the over-recorded tail into the head, so the
    // loop point is seamless.
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = a.getWritePointer (ch);
        for (int k = 0; k < fade; ++k)
        {
            const float t = (float) k / (float) fade;
            const float wHead = std::sin (t * juce::MathConstants<float>::halfPi);
            const float wTail = std::cos (t * juce::MathConstants<float>::halfPi);
            d[k] = d[k] * wHead + d[written + k] * wTail;
        }
        // Latency compensation: material arrives late by the interface's
        // round-trip latency → rotate it earlier.
        const int offset = juce::jlimit (-written + 1, written - 1, (int) std::round (ctx.recOffsetMs * ctx.sampleRate / 1000.0));
        if (offset > 0)      std::rotate (d, d + offset, d + written);
        else if (offset < 0) std::rotate (d, d + written + offset, d + written);
    }
    a.setSize (2, juce::jmax (1, written), true, false, true);   // no reallocation

    slot.install (recording);
    finished.store (recording);
    recording = nullptr;
    recProgress.store (0.0f);
    recState.store (recIdle);
    regionStart.store (0.0f);
}

// ===========================================================================

void LoopTrack::process (const BlockContext& ctx, const TrackParams& p)
{
    const int n = ctx.numSamples;
    out.clear (0, n);

    // ---- sample hand-over (immediate offers) -------------------------------
    if (slot.acquire (false))
        startDeclick (lastReadPos, 0.0);

    // ---- per-block settings -------------------------------------------------
    fadeSm.prepare (sampleRate, juce::jmax (0.002, (double) ctx.autofadeSeconds / 5.0));
    if (p.mode != lastBlockMode || p.reverse != lastReverse)
    {
        lastBlockMode = p.mode;
        lastReverse = p.reverse;
        startDeclick (lastReadPos, lastReadRate);
    }

    float inPeak = 0.0f, outPeak = 0.0f;
    auto* L = out.getWritePointer (0);
    auto* R = out.getWritePointer (1);

    auto sourceChannel = [&] (const juce::AudioBuffer<float>* b, int ch, int i) -> float
    {
        if (b == nullptr || b->getNumChannels() == 0 || i >= b->getNumSamples()) return 0.0f;
        return b->getSample (juce::jmin (ch, b->getNumChannels() - 1), i);
    };

    for (int i = 0; i < n; ++i)
    {
        const double steps = ctx.blockStartSteps + i * ctx.stepsPerSample;

        // live input → Ext In ring buffer
        const float inL = sourceChannel (ctx.input, 0, i), inR = sourceChannel (ctx.input, 1, i);
        ring.setSample (0, ringWrite, inL);
        ring.setSample (1, ringWrite, inR);
        ringWrite = (ringWrite + 1) % ring.getNumSamples();

        // recording source
        const juce::AudioBuffer<float>* src = p.recSource == 1 ? ctx.mixPrev : (p.recSource == 2 ? ctx.bus2Prev : ctx.input);
        processRecording (ctx, p, i, steps, sourceChannel (src, 0, i), sourceChannel (src, 1, i));

        // loop-cycle boundaries: follow actions, random regions, queued samples
        if (ctx.running)
        {
            const double cycleSteps = p.bars * 16.0 * blockFraction (p.block);
            const double cycle = std::floor (steps / cycleSteps);
            if (! juce::exactlyEqual (cycle, lastCycle))
            {
                if (lastCycle >= 0.0)
                    cycles.fetch_add (1);
                lastCycle = cycle;
                if (p.block == 5)
                    cycleRandomStart = (double) rng.nextInt (4) * 0.25;
                if (slot.acquire (true))
                    startDeclick (lastReadPos, 0.0);
            }
        }
        else
        {
            lastCycle = -1.0;
        }

        float l = 0.0f, r = 0.0f;
        auto* s = slot.get();
        const bool canPlay = ctx.running && ctx.stepsPerSample > 0.0 && s != nullptr && s->length() > 4;

        if (p.mode == 3)
            renderExtIn (p, l, r);
        else if (canPlay)
        {
            if (p.mode == 1)      renderGrain (*s, p, ctx, i, l, r);
            else if (p.mode == 2) renderDrill (*s, p, ctx, i, l, r);
            else if (p.sync == 1) renderStretch (*s, p, ctx, i, l, r);
            else                  renderNormal (*s, p, ctx, i, l, r);
        }

        // ---- freeze -----------------------------------------------------------
        history.setSample (0, historyWrite, l);
        history.setSample (1, historyWrite, r);
        historyWrite = (historyWrite + 1) % fftSize;

        if (p.freeze && ! frozen)
        {
            freezeCapture();
            frozen = true;
        }
        const float fm = freezeMix.next (p.freeze ? 1.0f : 0.0f);
        if (frozen)
        {
            if (hopCounter == 0)
                freezeSynthesiseFrame();
            const float fl = olaBuffer[0][(size_t) olaRead], fr = olaBuffer[1][(size_t) olaRead];
            olaBuffer[0][(size_t) olaRead] = olaBuffer[1][(size_t) olaRead] = 0.0f;
            olaRead = (olaRead + 1) % fftSize;
            hopCounter = (hopCounter + 1) % hop;
            l += (fl - l) * fm;
            r += (fr - r) * fm;
            if (! p.freeze && fm < 1.0e-4f)
                frozen = false;
        }

        inPeak = juce::jmax (inPeak, std::abs (l), std::abs (r));

        // ---- channel strip ------------------------------------------------------
        const float m = monoSm.next (p.mono ? 1.0f : 0.0f);
        const float mid = 0.5f * (l + r);
        l += (mid - l) * m;
        r += (mid - r) * m;

        const float h = hpfSm.next (p.lowcut ? 1.0f : 0.0f);
        const float hl = hpf[0].process (l).high, hr = hpf[1].process (r).high;
        l += (hl - l) * h;
        r += (hr - r) * h;

        const float d = driveSm.next (p.distort / 127.0f);
        const float drive = 1.0f + d * 24.0f;
        const float makeup = 1.0f / (1.0f + d * 3.0f);
        const float wl = sat[0].process (l * drive) * makeup, wr = sat[1].process (r * drive) * makeup;
        const float dm = juce::jmin (1.0f, d * 10.0f);
        l += (wl - l) * dm;
        r += (wr - r) * dm;

        const float gain = volumeSm.next (audio::knobToGain (p.volume))
                         * fadeSm.next (p.run ? 1.0f : 0.0f)
                         * extSm.next (p.externalGain);
        l *= gain;
        r *= gain;

        L[i] = l;
        R[i] = r;
        outPeak = juce::jmax (outPeak, std::abs (l), std::abs (r));
    }

    // ---- read-outs ------------------------------------------------------------
    inLevel.store (juce::jmax (inPeak, inLevel.load() * 0.8f));
    outLevel.store (juce::jmax (outPeak, outLevel.load() * 0.8f));
    fadeLevel.store (fadeSm.current());
    if (auto* s = slot.get(); s != nullptr && s->length() > 0 && ctx.running && p.mode != 3)
        playhead.store ((float) (wrap (lastReadPos, s->length()) / s->length()));
    else
        playhead.store (-1.0f);
}

} // namespace torquise
