#pragma once

#include <JuceHeader.h>
#include <array>
#include "Sample.h"

namespace torquise
{
/** Finds the 16 slice start points of a loop for RCY.

    Grid: 16 equal parts. Auto: onset detection by half-wave-rectified
    spectral flux (FFT 1024, hop 256, log magnitudes), adaptive median
    threshold scaled by the sensitivity, 40 ms minimum distance; the 16
    strongest onsets are kept, missing slices are filled by splitting the
    longest segments. Every point is then moved to the nearest zero
    crossing (±2 ms) so slices start without a click. Message thread only. */
struct SliceDetector
{
    static constexpr int numSlices = 16;
    using Points = std::array<int, numSlices + 1>;   // starts + end

    static Points grid (int length);
    static Points detect (const Sample&, double sampleRate, float sensitivity /*0..1*/);
    static int snapToZeroCrossing (const Sample&, int pos, int radius);
};

} // namespace torquise
