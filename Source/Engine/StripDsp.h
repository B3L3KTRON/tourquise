#pragma once

#include "Dsp.h"
#include <array>
#include <atomic>

namespace torquise
{
/** Channel strip DSP shared by RCY and ETR: mono, 12 dB high-pass,
    ADAA distortion, volume, auto-fade, external gain (solo/XFD) and meters.
    (LOP tracks run the identical chain inline.) */
class StripDsp
{
public:
    struct Params
    {
        bool run = false, mono = false, lowcut = false;
        float volume = 100.0f, distort = 0.0f, externalGain = 1.0f, autofadeSeconds = 3.0f;
    };

    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& f : hpf) { f.setup (sr, 150.0, 0.7071); f.reset(); }
        for (auto& s : sat) s.reset();
        volumeSm.prepare (sr, 0.01); monoSm.prepare (sr, 0.01); hpfSm.prepare (sr, 0.01);
        driveSm.prepare (sr, 0.01);  extSm.prepare (sr, 0.01);  fadeSm.prepare (sr, 0.5);
    }

    void process (float* L, float* R, int n, const Params& p)
    {
        fadeSm.prepare (sampleRate, juce::jmax (0.002, (double) p.autofadeSeconds / 5.0));
        float inPeak = 0.0f, outPeak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            inPeak = juce::jmax (inPeak, std::abs (l), std::abs (r));

            const float m = monoSm.next (p.mono ? 1.0f : 0.0f);
            const float mid = 0.5f * (l + r);
            l += (mid - l) * m;
            r += (mid - r) * m;

            const float h = hpfSm.next (p.lowcut ? 1.0f : 0.0f);
            const float hl = hpf[0].process (l).high, hr = hpf[1].process (r).high;
            l += (hl - l) * h;
            r += (hr - r) * h;

            const float d = driveSm.next (p.distort / 127.0f);
            const float drive = 1.0f + d * 24.0f, makeup = 1.0f / (1.0f + d * 3.0f);
            const float wl = sat[0].process (l * drive) * makeup, wr = sat[1].process (r * drive) * makeup;
            const float dm = juce::jmin (1.0f, d * 10.0f);
            l += (wl - l) * dm;
            r += (wr - r) * dm;

            const float g = volumeSm.next (audio::knobToGain (p.volume)) * fadeSm.next (p.run ? 1.0f : 0.0f) * extSm.next (p.externalGain);
            L[i] = l * g;
            R[i] = r * g;
            outPeak = juce::jmax (outPeak, std::abs (L[i]), std::abs (R[i]));
        }
        inLevel.store (juce::jmax (inPeak, inLevel.load() * 0.8f));
        outLevel.store (juce::jmax (outPeak, outLevel.load() * 0.8f));
        fadeLevel.store (fadeSm.current());
    }

    std::atomic<float> inLevel { 0.0f }, outLevel { 0.0f }, fadeLevel { 0.0f };

private:
    double sampleRate = 44100.0;
    std::array<audio::Svf, 2> hpf;
    std::array<audio::AdaaTanh, 2> sat;
    audio::Smoother volumeSm, monoSm, hpfSm, driveSm, extSm, fadeSm;
};

} // namespace torquise
