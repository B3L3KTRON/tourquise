#pragma once

#include <JuceHeader.h>
#include "Core/Parameters.h"
#include "Core/PatternStore.h"
#include "Core/Transport.h"
#include "Engine/LoopTrack.h"
#include "Engine/SampleLibrary.h"
#include "Engine/RcySlicer.h"
#include "Engine/DrumMachine.h"

/** TORQUISE audio processor.

    Milestone 2: master clock, four LOP tracks (Normal/Stretch, Grain, Drill,
    Ext In, Freeze, live recording with overdub, Follow Actions), channel
    strips, solo, XFD, MIX and BUS2 outputs. RCY, ETR and the effects follow
    in milestones 3 and 4. */
class TorquiseProcessor final : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int numLops = 4;

    TorquiseProcessor();
    ~TorquiseProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TORQUISE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    torquise::PatternStore& getPatterns() noexcept { return patterns; }
    const torquise::Transport& getTransport() const noexcept { return transport; }
    torquise::SampleLibrary& getLibrary() noexcept { return library; }
    torquise::LoopTrack& getLop (int index) noexcept { return lops[(size_t) juce::jlimit (0, numLops - 1, index)]; }

    // --- message thread: sample management ---------------------------------------
    void loadLopFile (int index, const juce::File&, bool atBoundary = false);
    void clearLop (int index);
    juce::String getLopName (int index) const { return lopFiles[(size_t) index].getFileNameWithoutExtension(); }
    std::function<void (int)> onLopChanged;   // UI refresh hook (message thread)

    // --- RCY / ETR (milestone 3) ---------------------------------------------------
    torquise::RcySlicer& getRcy() noexcept { return rcy; }
    torquise::DrumMachine& getEtr() noexcept { return etr; }
    void loadRcyFile (const juce::File&);
    void clearRcy();
    juce::File getRcyFile() const { return rcyFile; }
    void setRcyRegionStart (float s) { rcyRegionStart.store (juce::jlimit (0.0f, 1.0f, s)); }
    float getRcyRegionStart() const noexcept { return rcyRegionStart.load(); }
    void loadEtrSample (int row, const juce::File&);
    void clearEtrSample (int row);
    juce::File getEtrSampleFile (int row) const { return etrFiles[(size_t) juce::jlimit (0, 6, row)]; }
    bool saveKit (const juce::String& name);
    void loadKit (const juce::File& kitFile);

    /** Parameter-lock editing: while a step is selected, every change of one
        of its lockable parameters is stored as a lock on that step. When the
        selection ends, the parameters return to their base values. */
    struct LockTarget { int part = 0; int row = 0; int step = 0; };   // part: 0 none, 1 RCY, 2 ETR
    void beginLockEdit (int part, int row, int step);
    void endLockEdit();
    LockTarget getLockTarget() const noexcept { return { lockPart.load(), lockRow.load(), lockStep.load() }; }

    float getCpuLoad() const noexcept { return (float) loadMeasurer.getLoadAsProportion(); }
    float getOutputLevel (int channel) const noexcept { return outputLevel[(size_t) juce::jlimit (0, 1, channel)].load(); }
    float getBus2Level (int channel) const noexcept   { return bus2Level[(size_t) juce::jlimit (0, 1, channel)].load(); }
    bool isAnyTrackRecording() const noexcept;

    /** Runs the message-thread housekeeping once (used by offline tests). */
    void runMaintenance() { timerCallback(); }

private:
    void timerCallback() override;
    void parameterChanged (const juce::String&, float) override;   // lock editing
    juce::StringArray lockIdsFor (int part, int row) const;
    float param (const char* id) const { return state.getRawParameterValue (id)->load(); }

    struct LopParamRefs
    {
        std::atomic<float> *sw, *reverse, *mono, *lowcut, *freeze, *mode, *sync, *block, *grid, *bars,
                           *tune, *window, *random, *p0, *p1, *volume, *distort, *dry, *bus2, *solo,
                           *rec, *dub, *recsrc, *dubfb, *follow, *followCount;
    };
    LopParamRefs refsFor (int index);
    torquise::TrackParams snapshot (const LopParamRefs&) const;

    juce::AudioProcessorValueTreeState state;
    torquise::PatternStore patterns;
    torquise::Transport transport;
    torquise::SampleLibrary library;
    std::array<torquise::LoopTrack, numLops> lops;
    std::array<LopParamRefs, numLops> lopRefs;
    std::array<juce::File, numLops> lopFiles;      // message thread
    std::array<bool, numLops> recRequested {};     // message thread
    juce::Random rng;

    torquise::RcySlicer rcy;
    torquise::DrumMachine etr;
    juce::File rcyFile;
    std::array<juce::File, 7> etrFiles;
    int lastSliceMode = -1, lastRcyBlock = -1;
    float lastSens = -1.0f, lastRcyStart = -1.0f;
    std::atomic<float> rcyRegionStart { 0.0f };
    torquise::SliceDetector::Points computeRcySlices (const torquise::Sample&) const;

    std::atomic<int> lockPart { 0 }, lockRow { 0 }, lockStep { 0 };
    juce::StringArray lockIds;
    std::vector<float> lockBase;
    bool applyingLocks = false;

    double sampleRate = 44100.0, loadedRate = 44100.0;
    juce::AudioBuffer<float> inputCopy, mixBus, bus2Bus, mixPrev, bus2Prev;

    // Metronome click
    double clickPhase = 0.0, clickFreq = 1000.0;
    float clickEnv = 0.0f, clickDecay = 0.999f;

    juce::SmoothedValue<float> masterGain, bus2Gain, warmMix;
    std::array<torquise::audio::AdaaTanh, 2> warm;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::array<std::atomic<float>, 2> outputLevel {}, bus2Level {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TorquiseProcessor)
};
