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

using LevelFn = std::function<float()>;

/** Auto-fade progress bar under the Run button. */
class FadeBar final : public juce::Component, private juce::Timer
{
public:
    explicit FadeBar (LevelFn f) : fn (std::move (f)) { setInterceptsMouseClicks (false, false); startTimerHz (30); }
    void timerCallback() override { const float v = fn ? fn() : 0.0f; if (std::abs (v - level) > 0.002f) { level = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme::well);
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (theme::accent.withAlpha (0.85f));
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, level)).reduced (1.0f), 1.0f);
    }
private:
    LevelFn fn;
    float level = -1.0f;
};

/** Shared channel strip (Run · Distort · Volume · meter · routing). */
class ChannelStrip final : public juce::Component
{
public:
    ChannelStrip (TorquiseProcessor&, const juce::String& prefix, LevelFn inLevel, LevelFn outLevel, LevelFn fadeLevel);
    static constexpr int width = 215, height = 58;
private:
    juce::OwnedArray<juce::Component> parts;
};

/** 11 pattern memories (0–10) + Function menu (Store, Undo, Copy, Paste).
    Click = recall, Shift-click = store into the slot. */
class MemorySlots final : public juce::Component, private juce::Timer
{
public:
    MemorySlots (PatternStore&, PatternStore::Part);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void resized() override;
    std::function<void()> onPatternChanged;
private:
    void timerCallback() override { repaint(); }
    PatternStore& store;
    PatternStore::Part part;
    int selected = 0;
    juce::ComboBox function;
};

/** Per-step menu (probability, condition, ratchet, velocity, locks). */
void showStepMenu (juce::Component* target, StepAttributes&, bool hasLocks,
                   std::function<void()> editLocks, std::function<void()> clearLocks, std::function<void()> changed);

class RcyModule final : public juce::Component, private juce::Timer
{
public:
    explicit RcyModule (TorquiseProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    void refreshMenus();
    TorquiseProcessor& proc;
    juce::OwnedArray<juce::Component> parts;
    class Lanes;
    Lanes* lanes = nullptr;
    std::array<juce::ComboBox*, 2> folders {};
    Caption* fileName = nullptr;
    juce::String lastName;
    std::unique_ptr<juce::FileChooser> chooser;
};

class LopModule final : public juce::Component, private APVTS::Listener, private juce::Timer
{
public:
    LopModule (TorquiseProcessor&, int index);
    ~LopModule() override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void applyMode (int mode);
    void refreshMenus();
    TorquiseProcessor& proc;
    int index;
    juce::OwnedArray<juce::Component> parts;
    std::array<ParamKnob*, 3> knobs {};
    std::array<juce::ComboBox*, 2> folders {};
    Caption* fileName = nullptr;
    juce::Component* recButton = nullptr;
    juce::Component* followBox = nullptr;
    juce::String lastName;
    std::unique_ptr<juce::FileChooser> chooser;
};

class EtrModule final : public juce::Component, private juce::Timer
{
public:
    explicit EtrModule (TorquiseProcessor&);
    std::function<void()> onEditVoices;
private:
    void timerCallback() override;
    TorquiseProcessor& proc;
    juce::OwnedArray<juce::Component> parts;
    class Grid;
    Grid* grid = nullptr;
};

/** ETR voice editor (the original "ETR" window): synth parameters per voice,
    sample per row, Euclid generator, MIDI note per row, kits, global tone. */
class EtrEditor final : public juce::Component, private juce::Timer
{
public:
    explicit EtrEditor (TorquiseProcessor&);
    void paint (juce::Graphics&) override;
    std::function<void()> onClose;
private:
    void timerCallback() override;
    TorquiseProcessor& proc;
    juce::OwnedArray<juce::Component> parts;
    std::array<Caption*, 7> sampleNames {};
    std::unique_ptr<juce::FileChooser> chooser;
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
