#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "Sample.h"
#include "Dsp.h"
#include "StripDsp.h"
#include "RcySlicer.h"            // StepEvent, BlockContext
#include "../Core/PatternStore.h"

namespace torquise
{
/** ETR: 7 drum voices (PC, OH, CH, HT, LT, SD, BD) + accent row.
    Each row plays either its synth voice or a user sample. Synth models:
    BD sine with pitch envelope and click; SD two tones + band-passed noise;
    toms sine with pitch drop; hats six detuned square oscillators (808
    ratios) through band/high-pass with CH→OH choke; PC two-operator FM.
    Global: soft attack, sample-rate reduction ("S Rate"), tone tilt, then
    the shared channel strip. Optional MIDI out per row. */
class DrumMachine
{
public:
    static constexpr int numRows = 7;   // sound rows; row 7 = accent

    struct Params
    {
        // [row][0..6] = volume, p1..p6 of the row's voice (after locks)
        std::array<std::array<float, 7>, numRows> voice {};
        std::array<bool, numRows> sampleMode {};
        std::array<int, numRows> midiNote {};
        bool midiOn = false;
        int midiChannel = 10;
        bool softAttack = false;
        float sRate = 0, tone = 64;
        StripDsp::Params strip;
    };

    void prepare (double sampleRate, int maxBlockSize);

    /** `baseVoice(row)` returns the un-locked parameter values of a row;
        locks from the pattern are applied per trigger. */
    void process (const BlockContext&, const Params&, const StepEvent* events, int numEvents,
                  PatternStore&, bool fill, juce::MidiBuffer& midiOut);

    const juce::AudioBuffer<float>& getOutput() const noexcept { return out; }
    SampleSlot& getSlot (int row) noexcept { return slots[(size_t) juce::jlimit (0, numRows - 1, row)]; }
    int getCurrentStep() const noexcept { return currentStep.load(); }
    float getRowLevel (int row) const noexcept { return rowLevel[(size_t) row].load(); }
    StripDsp strip;

private:
    struct Trig { juce::int64 at = 0; int row = 0; float vel = 1.0f; std::array<float, 7> p {}; };

    struct Voice
    {
        bool active = false;
        int row = 0, age = 0;
        float vel = 1.0f;
        std::array<float, 7> p {};
        // synth state
        double ph1 = 0.0, ph2 = 0.0;
        std::array<double, 6> hhPh {};
        float amp = 0.0f, ampMul = 0.0f, amp2 = 0.0f, amp2Mul = 0.0f, pitchEnv = 0.0f, pitchMul = 0.0f;
        float attackInc = 1.0f, attackEnv = 1.0f, kill = 1.0f, killStep = 0.0f;
        audio::Svf f1, f2;
        // sample state
        double pos = 0.0, rate = 1.0;
        bool sample = false;
        float panL = 1.0f, panR = 1.0f;
    };

    void start (const Trig&, const Params&);
    void render (Voice&, float& l, float& r);

    double sampleRate = 44100.0;
    juce::int64 clock = 0;
    juce::AudioBuffer<float> out;
    std::array<SampleSlot, numRows> slots;
    std::array<Voice, numRows> voices;     // one voice per row (mono per row, like hardware)
    std::array<Trig, 64> pending {};
    int numPending = 0;
    std::array<bool, numRows> lastCondition {};
    struct NoteOff { juce::int64 at; int note; };
    std::array<NoteOff, 64> noteOffs {};
    int numNoteOffs = 0;
    juce::Random rng;
    float holdL = 0.0f, holdR = 0.0f, holdCounter = 0.0f;
    audio::Svf toneL, toneR;
    float lastTone = -1.0f;
    std::atomic<int> currentStep { -1 };
    std::array<std::atomic<float>, numRows> rowLevel {};
};

} // namespace torquise
