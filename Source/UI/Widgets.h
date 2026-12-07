#pragma once

#include <JuceHeader.h>
#include "TorquiseLookAndFeel.h"

namespace torquise
{
using APVTS = juce::AudioProcessorValueTreeState;

/** Small caption text (the original "comments"). */
class Caption final : public juce::Component
{
public:
    Caption (juce::String t, juce::Justification j = juce::Justification::centredLeft, bool bright = false)
        : text (std::move (t)), just (j), isBright (bright) { setInterceptsMouseClicks (false, false); }
    void setText (const juce::String& t) { text = t; repaint(); }
    void paint (juce::Graphics&) override;
private:
    juce::String text;
    juce::Justification just;
    bool isBright;
};

/** Cyan header bar above a control, dark text — the cyan/n signature. */
class LabelBar final : public juce::Component
{
public:
    explicit LabelBar (juce::String t = {}) : text (std::move (t)) { setInterceptsMouseClicks (false, false); }
    void setText (const juce::String& t) { text = t; repaint(); }
    void paint (juce::Graphics&) override;
private:
    juce::String text;
};

/** Value read-out under a control. */
class ValueBox final : public juce::Component
{
public:
    ValueBox() { setInterceptsMouseClicks (false, false); }
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    juce::String text;
};

/** Label bar + ring knob + value box, bound to one parameter.
    Can be re-bound at runtime (LOP modes, effect types). */
class ParamKnob final : public juce::Component
{
public:
    ParamKnob (APVTS&, const juce::String& paramId, const juce::String& label, bool bipolar = false);
    void bind (const juce::String& paramId, const juce::String& label);
    void resized() override;

    static constexpr int width = 40, height = 58;   // original grid: 40 × (15 + 30 + 15)

private:
    void updateValue();

    APVTS& state;
    LabelBar label;
    juce::Slider knob;
    ValueBox value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

/** Small square switches and the large play button. */
class IconToggle final : public juce::Button
{
public:
    enum class Icon { zeroOne, up, down, hpf, solo, led, play, left, right, rec };

    IconToggle (Icon, juce::String tooltip = {});
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    /** Bind to a bool parameter (toggle) — leave unbound for momentary use. */
    void attach (APVTS&, const juce::String& paramId);

private:
    Icon icon;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

/** Row of text buttons acting as radio group for a choice parameter
    (All, 1/2 … Random), or as plain momentary buttons. */
class SegmentButtons final : public juce::Component, private APVTS::Listener
{
public:
    SegmentButtons (juce::StringArray labels, int segmentWidth = 39);
    ~SegmentButtons() override;
    void attach (APVTS&, const juce::String& choiceParamId);
    std::function<void (int)> onClick;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { setHover (hitIndex (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override  { setHover (-1); }

private:
    void parameterChanged (const juce::String&, float) override;
    int hitIndex (juce::Point<int>) const;
    void setHover (int h) { if (h != hover) { hover = h; repaint(); } }

    juce::StringArray labels;
    int segW;
    int selected = -1, hover = -1;
    APVTS* state = nullptr;
    juce::String paramId;
};

/** Original-style pop-up menu bound to a choice parameter. */
class ParamCombo final : public juce::ComboBox
{
public:
    ParamCombo() = default;
    void attach (APVTS&, const juce::String& choiceParamId);
private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

/** Vertical peak meter with segmented cyan → white → red scale. */
class LevelMeter final : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter (std::function<float()> source);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    std::function<float()> source;
    float level = 0.0f, peakHold = 0.0f;
    int holdFrames = 0;
};

/** Wave display. In milestone 1 it shows the empty state and drop hint;
    milestone 2 connects it to the sample engine. */
class WaveformView final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    WaveformView() = default;
    void setFileName (const juce::String& n) { fileName = n; repaint(); }
    void setPlayhead (float normalised) { playhead = normalised; repaint(); }
    void setRegion (float start, float end) { regionStart = start; regionEnd = end; repaint(); }
    void paint (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    std::function<void (const juce::File&)> onFileDropped;

private:
    juce::String fileName;
    float playhead = -1.0f, regionStart = 0.0f, regionEnd = 1.0f;
    bool dragOver = false;
};

} // namespace torquise
