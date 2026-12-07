#pragma once

#include "../Widgets.h"
#include "../../PluginProcessor.h"

namespace torquise
{
/** All modules are laid out on the original cyan/n grid (1014 × 700 logical
    pixels, coordinates taken from the decoded patches) and scaled as a whole
    by the editor. */

/** Compact numeric field you drag up/down (Bpm, Autofade time …). */
class DragNumber final : public juce::Component, public juce::SettableTooltipClient, private APVTS::Listener
{
public:
    DragNumber (APVTS&, const juce::String& paramId, int decimals = 0, bool dark = false);
    ~DragNumber() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    void parameterChanged (const juce::String&, float) override;
    APVTS& state;
    juce::RangedAudioParameter* param = nullptr;
    juce::String paramId;
    int decimals;
    bool dark;
    float dragStart = 0.0f;
};

/** Shared channel strip (Run · Distort · Volume · meter · routing). */
class ChannelStrip final : public juce::Component
{
public:
    ChannelStrip (TorquiseProcessor&, const juce::String& prefix);
    static constexpr int width = 215, height = 58;
private:
    juce::OwnedArray<juce::Component> parts;
};

/** 10 memory slots + Store menu (RCY, ETR). Storage arrives in milestone 3. */
class MemorySlots final : public juce::Component
{
public:
    MemorySlots();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void resized() override;
private:
    int selected = 0;
    juce::ComboBox function;
};

class RcyModule final : public juce::Component, private juce::Timer
{
public:
    explicit RcyModule (TorquiseProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    TorquiseProcessor& proc;
    juce::OwnedArray<juce::Component> parts;
    class Lanes;
    Lanes* lanes = nullptr;
};

class LopModule final : public juce::Component, private APVTS::Listener
{
public:
    LopModule (TorquiseProcessor&, int index);
    ~LopModule() override;
private:
    void parameterChanged (const juce::String&, float) override;
    void applyMode (int mode);
    TorquiseProcessor& proc;
    int index;
    juce::OwnedArray<juce::Component> parts;
    std::array<ParamKnob*, 3> knobs {};
};

class EtrModule final : public juce::Component, private juce::Timer
{
public:
    explicit EtrModule (TorquiseProcessor&);
private:
    void timerCallback() override;
    TorquiseProcessor& proc;
    juce::OwnedArray<juce::Component> parts;
    class Grid;
    Grid* grid = nullptr;
};

// --- master section ---------------------------------------------------------
std::unique_ptr<juce::Component> makeBpf (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeRtg (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeWid (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeEqs (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeLmt (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeOut (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeSeq (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeEfx (TorquiseProcessor&, int index);
std::unique_ptr<juce::Component> makeXfd (TorquiseProcessor&);
std::unique_ptr<juce::Component> makeHeader (TorquiseProcessor&);

} // namespace torquise
