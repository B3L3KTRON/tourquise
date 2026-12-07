#pragma once

#include <JuceHeader.h>
#include "TorquiseLookAndFeel.h"
#include "../Engine/Sample.h"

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
    enum class Icon { zeroOne, up, down, hpf, solo, led, play, left, right, rec, letter };

    IconToggle (Icon, juce::String tooltip = {});
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    /** Bind to a bool parameter (toggle) — leave unbound for momentary use. */
    void attach (APVTS&, const juce::String& paramId);
    void setGlyph (const juce::String& g) { glyph = g; repaint(); }

private:
    Icon icon;
    juce::String glyph;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

/** Row of text buttons acting as radio group for a choice parameter
    (All, 1/2 … Random), or as plain momentary buttons. */
class SegmentButtons final : public juce::Component, public juce::SettableTooltipClient, private APVTS::Listener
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

/** Wave display: sample overview, play region, playhead, record state.
    All data comes through callbacks, polled at 30 Hz. */
class WaveformView final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    struct Source
    {
        std::function<const Sample*()> sample;
        std::function<float()> playhead;                  // 0..1, < 0 = none
        std::function<int()> recState;                    // LoopTrack::RecState
        std::function<float()> recProgress;               // 0..1
        std::function<juce::Range<float>()> region;       // normalised play region
        std::function<juce::Array<float>()> markers;      // normalised slice markers
    };

    WaveformView();
    void setSource (Source s) { source = std::move (s); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

    std::function<void (const juce::File&)> onFileDropped;
    std::function<void (float)> onPositionClicked;      // normalised x

private:
    void timerCallback() override;
    Source source;
    bool dragOver = false;
    const Sample* lastSample = nullptr;
    float lastPlayhead = -2.0f;
    int lastRec = -1;
    int frame = 0;
};

} // namespace torquise
