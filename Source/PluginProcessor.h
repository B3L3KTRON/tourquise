#pragma once

#include <JuceHeader.h>
#include "Core/Parameters.h"
#include "Core/PatternStore.h"
#include "Core/Transport.h"

/** TORQUISE audio processor.

    Milestone 1: parameter registry, master clock and a metronome click so
    tempo, steps and shuffle can be heard. The sound sources (RCY, LOP1–4,
    ETR), effects and master chain are added in milestones 2–4. */
class TorquiseProcessor final : public juce::AudioProcessor
{
public:
    TorquiseProcessor();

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

    /** DSP load 0..1 of the audio callback. */
    float getCpuLoad() const noexcept { return (float) loadMeasurer.getLoadAsProportion(); }

    /** Output peak levels for the meters (left, right). */
    float getOutputLevel (int channel) const noexcept { return outputLevel[(size_t) juce::jlimit (0, 1, channel)].load(); }

private:
    float param (const char* id) const { return state.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState state;
    torquise::PatternStore patterns;
    torquise::Transport transport;

    // Metronome click (sine burst with exponential decay).
    double sampleRate = 44100.0;
    double clickPhase = 0.0, clickFreq = 1000.0;
    float clickEnv = 0.0f, clickDecay = 0.999f;

    juce::SmoothedValue<float> masterGain;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::array<std::atomic<float>, 2> outputLevel {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TorquiseProcessor)
};
