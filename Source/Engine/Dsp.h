#pragma once

#include <JuceHeader.h>
#include <cmath>

namespace torquise::audio
{
/** 4-point, 3rd-order Hermite interpolation (good quality for loop playback
    at varying speed, cheap enough for many voices). */
inline float hermite (const float* d, int len, double pos) noexcept
{
    if (len < 4)
        return len > 0 ? d[juce::jlimit (0, len - 1, (int) pos)] : 0.0f;
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    auto at = [d, len] (int k) { k %= len; if (k < 0) k += len; return d[k]; };
    const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float bNeg = w + a;
    return ((a * f - bNeg) * f + c) * f + x0;
}

/** Raised-cosine (Hann) window value for phase 0..1. */
inline float hann (float phase) noexcept
{
    return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * juce::jlimit (0.0f, 1.0f, phase));
}

/** Zero-delay-feedback state-variable filter (Cytomic/Simper), used as
    12 dB/oct high-pass ("Hpf" switch) and later for the BPF/RCY filters. */
class Svf
{
public:
    void setup (double sampleRate, double cutoff, double q)
    {
        g = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sampleRate * 0.49, cutoff) / sampleRate);
        k = (float) (1.0 / q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0f; }

    struct Out { float low, band, high; };
    Out process (float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, v1, x - k * v1 - v2 };
    }

private:
    float g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
};

/** tanh saturation with first-order antiderivative anti-aliasing (ADAA):
    removes most aliasing of a plain waveshaper without oversampling. */
class AdaaTanh
{
public:
    void reset() noexcept { xPrev = 0.0f; fPrev = 0.0f; }

    float process (float x) noexcept
    {
        const float f = antiderivative (x);
        const float dx = x - xPrev;
        const float y = std::abs (dx) < 1.0e-4f ? std::tanh (0.5f * (x + xPrev))
                                               : (f - fPrev) / dx;
        xPrev = x;
        fPrev = f;
        return y;
    }

private:
    static float antiderivative (float x) noexcept
    {
        // log(cosh(x)), numerically safe for large |x|
        const float a = std::abs (x);
        return a > 15.0f ? a - 0.69314718f : std::log (std::cosh (x));
    }
    float xPrev = 0.0f, fPrev = 0.0f;
};

/** One-pole gain smoother with a time constant in seconds. */
class Smoother
{
public:
    void prepare (double sampleRate, double seconds)
    {
        coeff = seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
    }
    void snap (float v) noexcept { value = v; }
    float next (float target) noexcept { value = target + coeff * (value - target); return value; }
    float current() const noexcept { return value; }
private:
    float coeff = 0.0f, value = 0.0f;
};

/** Volume knob 0..127 → linear gain (127 = 0 dB, 100 ≈ -4 dB, 64 ≈ -12 dB). */
inline float knobToGain (float v) noexcept
{
    const float n = juce::jlimit (0.0f, 127.0f, v) / 127.0f;
    return n * n;
}

/** Tune knob 0..127 (64 = centre) → playback rate, ±24 semitones. */
inline double tuneToRate (float v) noexcept
{
    return std::pow (2.0, (juce::jlimit (0.0f, 127.0f, v) - 64.0) / 64.0 * 24.0 / 12.0);
}

} // namespace torquise::audio
