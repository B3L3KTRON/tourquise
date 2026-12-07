#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "Sample.h"
#include "Dsp.h"
#include "StripDsp.h"
#include "LoopTrack.h"            // BlockContext
#include "SliceDetector.h"
#include "../Core/PatternStore.h"

namespace torquise
{
/** One 1/16 step of the master clock that starts inside the current block. */
struct StepEvent
{
    int offset = 0;              // sample offset in the block
    juce::int64 step = 0;        // running step counter (swung clock)
};

/** RCY: 16-slice sample slicer driven by a 32-step sequencer with lanes
    Step, Slice, Pitch, Filter, Roll, Reverse, per-step probability,
    conditions, ratchets, velocity and parameter locks. Two-voice playback
    with crossfade, glide, attack/decay envelope and a per-trigger low-pass. */
class RcySlicer
{
public:
    struct Params
    {
        float tune = 64, glide = 0, attack = 0, decay = 127, filterF = 64, filterQ = 32;
        bool declick = true, filterOn = false;
        StripDsp::Params strip;
    };

    void prepare (double sampleRate, int maxBlockSize);
    void process (const BlockContext&, const Params&, const StepEvent* events, int numEvents, PatternStore&, bool fill);
    const juce::AudioBuffer<float>& getOutput() const noexcept { return out; }

    // message thread
    SampleSlot& getSlot() noexcept { return slot; }
    void setSlices (const SliceDetector::Points& p) noexcept { for (size_t k = 0; k < p.size(); ++k) slices[k].store (p[k]); }
    SliceDetector::Points getSlices() const noexcept { SliceDetector::Points p {}; for (size_t k = 0; k < p.size(); ++k) p[k] = slices[k].load(); return p; }

    // UI read-outs
    int   getCurrentStep() const noexcept   { return currentStep.load(); }
    float getPlayhead() const noexcept      { return playhead.load(); }
    StripDsp strip;

private:
    struct Trigger
    {
        juce::int64 at = 0;          // absolute sample time
        int slice = 0;
        double rate = 1.0;
        bool reverse = false;
        float gain = 1.0f, cutoff = 20000.0f, q = 0.7f, attack = 0, decay = 127, glide = 0;
        bool filter = false;
    };

    struct Voice
    {
        bool active = false, reverse = false, filter = false;
        double pos = 0.0, rate = 1.0, targetRate = 1.0, start = 0.0, end = 0.0;
        float gain = 1.0f, env = 0.0f, attackInc = 1.0f, decayMul = 1.0f, glideCoeff = 0.0f;
        float killGain = 1.0f, killStep = 0.0f;
        bool attacking = true;
        std::array<audio::Svf, 2> lp;
    };

    void schedule (const Trigger&);
    void start (const Trigger&);
    void renderVoice (Voice&, const Sample&, float& l, float& r);

    double sampleRate = 44100.0;
    juce::int64 clock = 0;
    juce::AudioBuffer<float> out;
    SampleSlot slot;
    std::array<std::atomic<int>, SliceDetector::numSlices + 1> slices {};
    std::array<Voice, 2> voices;
    int nextVoice = 0;
    double lastRate = 1.0;
    std::array<Trigger, 32> pending {};
    int numPending = 0;
    bool lastCondition = true;
    juce::Random rng;
    std::atomic<int> currentStep { -1 };
    std::atomic<float> playhead { -1.0f };
};

} // namespace torquise
