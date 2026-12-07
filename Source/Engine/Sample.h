#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>
#include <array>

namespace torquise
{
/** An audio sample at the session sample rate, plus a min/max overview for
    the waveform display. Created on a background or message thread, then
    handed to the audio thread through a SampleSlot. */
struct Sample
{
    juce::AudioBuffer<float> audio;     // always 2 channels
    juce::String name;
    juce::File file;
    double sourceTempo = 0.0;           // 0 = unknown

    static constexpr int overviewPoints = 1024;
    std::vector<float> overviewMin, overviewMax;

    int length() const noexcept { return audio.getNumSamples(); }

    /** (Re)builds the waveform overview from the audio. */
    void buildOverview()
    {
        overviewMin.assign (overviewPoints, 0.0f);
        overviewMax.assign (overviewPoints, 0.0f);
        const int n = length();
        if (n == 0)
            return;
        for (int p = 0; p < overviewPoints; ++p)
        {
            const int a = (int) ((juce::int64) p * n / overviewPoints);
            const int b = juce::jmax (a + 1, (int) ((juce::int64) (p + 1) * n / overviewPoints));
            float lo = 0.0f, hi = 0.0f;
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            {
                auto r = audio.findMinMax (ch, a, b - a);
                lo = juce::jmin (lo, r.getStart());
                hi = juce::jmax (hi, r.getEnd());
            }
            overviewMin[(size_t) p] = lo;
            overviewMax[(size_t) p] = hi;
        }
    }
};

/** Lock-free hand-over of samples between the message thread and the audio
    thread.

    The message thread offers a sample with offer(); the audio thread picks
    it up at a musically sensible moment (immediately or at the next loop
    boundary) with acquire(). Retired samples are never freed on the audio
    thread: they go back through retire() and are deleted by collectGarbage()
    on the message thread. */
class SampleSlot
{
public:
    ~SampleSlot()
    {
        collectGarbage();
        delete pending.exchange (nullptr);
        delete current.exchange (nullptr);
        for (auto* s : graveyard) delete s;
    }

    // --- message thread ------------------------------------------------------
    void offer (std::unique_ptr<Sample> s, bool atBoundary)
    {
        waitForBoundary.store (atBoundary);
        if (auto* old = pending.exchange (s.release()))
            delete old;   // never seen by the audio thread
    }

    /** Requests that the current sample be removed ("Empty"). */
    void clear() { clearRequested.store (true); }

    /** Frees retired samples. Each one is kept for one extra call so no
        audio block can still be reading it (call from a ~10 Hz timer). */
    void collectGarbage()
    {
        for (auto* s : graveyard) delete s;
        graveyard.clear();
        int start1, size1, start2, size2;
        fifo.prepareToRead (fifo.getNumReady(), start1, size1, start2, size2);
        for (int i = 0; i < size1; ++i) graveyard.push_back (retiredRing[(size_t) (start1 + i)]);
        for (int i = 0; i < size2; ++i) graveyard.push_back (retiredRing[(size_t) (start2 + i)]);
        fifo.finishedRead (size1 + size2);
    }

    bool hasPending() const noexcept { return pending.load() != nullptr; }

    /** Read-only access for the UI (waveform): the playing sample, or the
        one waiting to be picked up (e.g. while the audio device is off).
        Valid until the next collectGarbage() call. */
    const Sample* peek() const noexcept
    {
        if (auto* c = current.load()) return c;
        return pending.load();
    }

    // --- audio thread --------------------------------------------------------
    Sample* get() const noexcept { return current.load (std::memory_order_acquire); }

    /** Swaps in a pending sample. Returns true when the sample changed. */
    bool acquire (bool atLoopBoundary) noexcept
    {
        if (clearRequested.exchange (false))
        {
            retire (current.exchange (nullptr));
            return true;
        }
        if (pending.load() == nullptr || (waitForBoundary.load() && ! atLoopBoundary && current.load() != nullptr))
            return false;
        if (auto* p = pending.exchange (nullptr))
        {
            retire (current.exchange (p));
            return true;
        }
        return false;
    }

    /** Installs a sample produced on the audio thread (finished recording). */
    void install (Sample* s) noexcept { retire (current.exchange (s)); }

private:
    void retire (Sample* s) noexcept
    {
        if (s == nullptr)
            return;
        int start1, size1, start2, size2;
        fifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)
            retiredRing[(size_t) start1] = s;
        fifo.finishedWrite (size1);
        // A full FIFO would mean the message thread is stalled for many
        // seconds; the sample is then intentionally leaked rather than freed
        // on the audio thread.
    }

    static constexpr int ringSize = 32;
    std::array<Sample*, ringSize> retiredRing {};
    juce::AbstractFifo fifo { ringSize };
    std::atomic<Sample*> current { nullptr }, pending { nullptr };
    std::atomic<bool> waitForBoundary { false }, clearRequested { false };
    std::vector<Sample*> graveyard;   // message thread only
};

} // namespace torquise
