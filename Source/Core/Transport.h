#pragma once

#include <JuceHeader.h>
#include <atomic>

namespace torquise
{
/** Sample-accurate master clock: tempo, steps per bar, shuffle, run state.

    The clock advances in 1/16 steps. Shuffle delays every second step by up
    to half a step (original cyan/n behaviour). Everything that needs timing
    (RCY steps, ETR patterns, loop lengths in bars, tempo effects) reads from
    here. Real-time safe: no locks, no allocation. */
class Transport
{
public:
    struct Settings
    {
        double bpm = 120.0;
        int stepsPerBar = 16;
        double shuffle = 0.0;   // 0..1
        bool running = false;
    };

    void prepare (double sampleRate);

    /** Call once per audio block. Invokes onStep (sampleOffset, stepIndex)
        for every 1/16 step that starts inside this block. */
    template <typename OnStep>
    void process (const Settings& s, int numSamples, OnStep&& onStep)
    {
        if (! s.running)
        {
            if (wasRunning)
                reset();
            wasRunning = false;
            blockStartSteps = linearSteps;
            stepsPerSampleNow = 0.0;
            return;
        }

        if (! wasRunning)
        {
            reset();
            wasRunning = true;
            samplesToNextStep = 0.0;   // fire step 0 immediately
        }

        const double stepLen = samplesPerStep (s.bpm);
        blockStartSteps = linearSteps;
        stepsPerSampleNow = 1.0 / stepLen;
        linearSteps += (double) numSamples * stepsPerSampleNow;

        double pos = 0.0;
        while (pos + samplesToNextStep < (double) numSamples)
        {
            pos += samplesToNextStep;
            const int offset = juce::jlimit (0, numSamples - 1, (int) pos);
            onStep (offset, stepCounter);
            currentStep.store ((int) (stepCounter % juce::jmax (1, s.stepsPerBar)));

            // Shuffle: even steps get longer, odd steps shorter, sum stays 2 steps.
            const double swing = juce::jlimit (0.0, 1.0, s.shuffle) * 0.5 * stepLen;
            samplesToNextStep = (stepCounter % 2 == 0) ? stepLen + swing : stepLen - swing;
            ++stepCounter;
        }
        samplesToNextStep -= ((double) numSamples - pos);
        samplePosition += numSamples;
    }

    /** Un-swung position in 1/16 steps at the start of the current block and
        its rate. Loops lock to this clock so they never drift; shuffle only
        affects the step sequencers. stepsPerSample is 0 while stopped. */
    double getBlockStartSteps() const noexcept { return blockStartSteps; }
    double getStepsPerSample() const noexcept  { return stepsPerSampleNow; }
    bool isRunning() const noexcept            { return wasRunning; }

    double samplesPerStep (double bpm) const { return sampleRate * 60.0 / juce::jmax (1.0, bpm) / 4.0; }

    /** Current 1/16 step inside the bar, for the UI (-1 when stopped). */
    int getCurrentStep() const noexcept { return wasRunningUi.load() ? currentStep.load() : -1; }
    void publishRunState (bool r) noexcept { wasRunningUi.store (r); }

private:
    void reset();

    double sampleRate = 44100.0;
    double samplesToNextStep = 0.0;
    juce::int64 stepCounter = 0;
    juce::int64 samplePosition = 0;
    bool wasRunning = false;
    double linearSteps = 0.0, blockStartSteps = 0.0, stepsPerSampleNow = 0.0;

    std::atomic<int> currentStep { -1 };
    std::atomic<bool> wasRunningUi { false };
};

} // namespace torquise
