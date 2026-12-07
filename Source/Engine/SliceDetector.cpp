#include "SliceDetector.h"
#include <algorithm>

namespace torquise
{
SliceDetector::Points SliceDetector::grid (int length)
{
    Points p {};
    for (int k = 0; k <= numSlices; ++k)
        p[(size_t) k] = (int) ((juce::int64) length * k / numSlices);
    return p;
}

int SliceDetector::snapToZeroCrossing (const Sample& s, int pos, int radius)
{
    const int len = s.length();
    if (len < 3 || pos <= 0 || pos >= len - 1)
        return juce::jlimit (0, juce::jmax (0, len - 1), pos);
    const float* a = s.audio.getReadPointer (0);
    const float* b = s.audio.getReadPointer (1);
    auto mono = [a, b] (int i) { return a[i] + b[i]; };
    int best = pos;
    float bestAbs = std::abs (mono (pos));
    for (int d = 1; d <= radius; ++d)
        for (int c : { pos - d, pos + d })
        {
            if (c <= 0 || c >= len - 1) continue;
            const bool crossing = (mono (c - 1) <= 0.0f) != (mono (c) <= 0.0f);
            if (crossing) return c;            // nearest true crossing wins
            if (std::abs (mono (c)) < bestAbs) { bestAbs = std::abs (mono (c)); best = c; }
        }
    return best;
}

SliceDetector::Points SliceDetector::detect (const Sample& s, double sampleRate, float sensitivity)
{
    const int len = s.length();
    constexpr int order = 10, fftSize = 1 << order, hop = 256;
    if (len < fftSize * 2)
        return grid (len);

    // ---- onset strength: spectral flux of log magnitudes -----------------------
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) fftSize), work ((size_t) fftSize * 2), prev ((size_t) fftSize / 2 + 1, 0.0f);
    for (int k = 0; k < fftSize; ++k)
        win[(size_t) k] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / (float) fftSize);

    const float* a = s.audio.getReadPointer (0);
    const float* b = s.audio.getReadPointer (1);
    const int frames = (len - fftSize) / hop;
    std::vector<float> flux ((size_t) frames, 0.0f);

    for (int f = 0; f < frames; ++f)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        const int start = f * hop;
        for (int k = 0; k < fftSize; ++k)
            work[(size_t) k] = 0.5f * (a[start + k] + b[start + k]) * win[(size_t) k];
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        float sum = 0.0f;
        for (int k = 1; k <= fftSize / 2; ++k)
        {
            const float mag = std::log1p (100.0f * work[(size_t) k]);
            sum += juce::jmax (0.0f, mag - prev[(size_t) k]);
            prev[(size_t) k] = mag;
        }
        flux[(size_t) f] = sum;
    }

    // ---- peak picking with an adaptive (moving-median) threshold ----------------
    const int medianRadius = 8;
    const float factor = juce::jmap (juce::jlimit (0.0f, 1.0f, sensitivity), 2.5f, 1.05f);   // more sens = lower threshold
    const int minDistance = juce::jmax (1, (int) (0.040 * sampleRate / hop));

    struct Onset { int frame; float strength; };
    std::vector<Onset> onsets;
    std::vector<float> windowVals;
    for (int f = 1; f < frames - 1; ++f)
    {
        windowVals.clear();
        for (int k = juce::jmax (0, f - medianRadius); k <= juce::jmin (frames - 1, f + medianRadius); ++k)
            windowVals.push_back (flux[(size_t) k]);
        std::nth_element (windowVals.begin(), windowVals.begin() + (long) windowVals.size() / 2, windowVals.end());
        const float threshold = windowVals[windowVals.size() / 2] * factor + 1.0e-3f;
        const float v = flux[(size_t) f];
        if (v > threshold && v >= flux[(size_t) f - 1] && v > flux[(size_t) f + 1])
        {
            if (! onsets.empty() && f - onsets.back().frame < minDistance)
            {
                if (v > onsets.back().strength) onsets.back() = { f, v };
            }
            else
                onsets.push_back ({ f, v });
        }
    }

    // ---- keep the 15 strongest (slice 0 always starts at 0) ---------------------
    std::sort (onsets.begin(), onsets.end(), [] (const Onset& x, const Onset& y) { return x.strength > y.strength; });
    std::vector<int> points { 0 };
    const int minSamples = (int) (0.020 * sampleRate);
    // Time-domain refinement: the flux peak is only accurate to a few
    // hops. Find the envelope maximum around it, then walk back to where the
    // envelope first rose above 10 % of that maximum; start 0.5 ms earlier.
    auto refine = [a, b, len, sampleRate] (int coarse)
    {
        const int radius = fftSize;
        const int lo = juce::jmax (0, coarse - radius), hi = juce::jmin (len - 1, coarse + radius);
        const int smooth = juce::jmax (1, (int) (0.0005 * sampleRate));
        std::vector<float> env ((size_t) (hi - lo + 1), 0.0f);
        float acc = 0.0f;
        for (int i = lo; i <= hi; ++i)
        {
            acc += std::abs (a[i] + b[i]);
            if (i - lo >= smooth) acc -= std::abs (a[i - smooth] + b[i - smooth]);
            env[(size_t) (i - lo)] = acc;
        }
        int peak = 0;
        for (int i = 0; i < (int) env.size(); ++i)
            if (env[(size_t) i] > env[(size_t) peak]) peak = i;
        int start = peak;
        while (start > 0 && env[(size_t) start - 1] > env[(size_t) peak] * 0.1f)
            --start;
        return juce::jmax (0, lo + start - smooth - (int) (0.0005 * sampleRate));
    };

    for (auto& o : onsets)
    {
        const int pos = refine (o.frame * hop + fftSize / 2);
        bool tooClose = false;
        for (int p : points) tooClose = tooClose || std::abs (p - pos) < minSamples;
        if (! tooClose) points.push_back (pos);
        if ((int) points.size() == numSlices) break;
    }

    // ---- fill up by halving the longest segments -----------------------------------
    std::sort (points.begin(), points.end());
    while ((int) points.size() < numSlices)
    {
        int bestIdx = 0, bestLen = -1;
        for (size_t k = 0; k < points.size(); ++k)
        {
            const int end = k + 1 < points.size() ? points[k + 1] : len;
            if (end - points[k] > bestLen) { bestLen = end - points[k]; bestIdx = (int) k; }
        }
        points.insert (points.begin() + bestIdx + 1, points[(size_t) bestIdx] + bestLen / 2);
    }

    Points out {};
    const int radius = (int) (0.002 * sampleRate);
    for (int k = 0; k < numSlices; ++k)
        out[(size_t) k] = k == 0 ? 0 : snapToZeroCrossing (s, points[(size_t) k], radius);
    out[numSlices] = len;
    std::sort (out.begin(), out.end() - 1);
    return out;
}

} // namespace torquise
