#include "Widgets.h"

namespace torquise
{
using namespace theme;

// ---------------------------------------------------------------------------
void Caption::paint (juce::Graphics& g)
{
    g.setColour (isBright ? accent : accent.withAlpha (0.78f));
    g.setFont (font (10.5f, isBright));
    g.drawFittedText (text, getLocalBounds(), just, 1, 0.9f);
}

void LabelBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f, 0.5f);
    const bool unused = text.startsWith ("--");
    g.setColour (unused ? accent.withAlpha (0.35f) : accent);
    g.fillRoundedRectangle (r, 1.5f);
    g.setColour (ink);
    g.setFont (font (10.0f, true));
    g.drawFittedText (text, getLocalBounds().reduced (3, 0), juce::Justification::centredLeft, 1, 0.85f);
}

void ValueBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f, 0.5f);
    g.setColour (mid);
    g.fillRoundedRectangle (r, 1.5f);
    g.setColour (ink);
    g.setFont (font (10.0f));
    g.drawFittedText (text, getLocalBounds().reduced (3, 0), juce::Justification::centredLeft, 1);
}

// ---------------------------------------------------------------------------
ParamKnob::ParamKnob (APVTS& s, const juce::String& paramId, const juce::String& labelText, bool bipolar)
    : state (s)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    knob.setMouseDragSensitivity (180);
    knob.setVelocityBasedMode (false);
    knob.getProperties().set ("bipolar", bipolar);
    knob.onValueChange = [this] { updateValue(); };
    addAndMakeVisible (label);
    addAndMakeVisible (knob);
    addAndMakeVisible (value);
    bind (paramId, labelText);
}

void ParamKnob::bind (const juce::String& paramId, const juce::String& labelText)
{
    attachment.reset();
    label.setText (labelText);
    if (auto* p = state.getParameter (paramId))
    {
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, knob);
        knob.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        knob.setTooltip (p->getName (64));
        knob.setEnabled (! labelText.startsWith ("--"));
    }
    updateValue();
}

void ParamKnob::updateValue()
{
    const double v = knob.getValue();
    value.setText (std::abs (v - std::round (v)) < 0.005 || knob.getMaximum() > 100.0
                       ? juce::String (juce::roundToInt (v))
                       : juce::String (v, 1));
}

void ParamKnob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (15));
    value.setBounds (r.removeFromBottom (14));
    knob.setBounds (r);
}

// ---------------------------------------------------------------------------
IconToggle::IconToggle (Icon i, juce::String tip) : juce::Button (tip), icon (i)
{
    setTooltip (tip);
    setClickingTogglesState (icon != Icon::left && icon != Icon::right);
}

void IconToggle::attach (APVTS& s, const juce::String& paramId)
{
    if (s.getParameter (paramId) != nullptr)
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
}

void IconToggle::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const bool on = getToggleState() || down;
    auto r = getLocalBounds().toFloat().reduced (0.5f);

    if (icon == Icon::led)
    {
        const auto c = r.withSizeKeepingCentre (9.0f, 9.0f);
        if (on)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.fillEllipse (c.expanded (3.0f));
        }
        g.setColour (on ? accent : teal);
        g.fillEllipse (c);
        return;
    }

    if (icon == Icon::rec && getHeight() < 20)
    {
        g.setColour (on ? record.withAlpha (0.25f) : well);
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (on ? record : (highlighted ? mid : teal));
        g.drawRoundedRectangle (r, 1.5f, 1.0f);
        const auto c = r.getCentre();
        g.setColour (on ? record : record.withAlpha (0.55f));
        g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
        return;
    }

    if (icon == Icon::play || icon == Icon::rec)
    {
        g.setColour (on ? accent.withAlpha (0.18f) : well);
        g.fillRoundedRectangle (r.reduced (1.0f), r.getHeight() * 0.5f - 1.0f);
        g.setColour (on ? accent : (highlighted ? mid : teal));
        g.drawRoundedRectangle (r.reduced (1.0f), r.getHeight() * 0.5f - 1.0f, on ? 1.6f : 1.0f);
        const auto c = r.getCentre();
        juce::Path p;
        if (icon == Icon::play)
            p.addTriangle (c.x - 4.5f, c.y - 6.0f, c.x - 4.5f, c.y + 6.0f, c.x + 6.5f, c.y);
        else
            p.addEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
        if (on)
        {
            g.setColour ((icon == Icon::rec ? record : accent).withAlpha (0.3f));
            g.fillPath (p, juce::AffineTransform::scale (1.5f, 1.5f, c.x, c.y));
        }
        g.setColour (on ? (icon == Icon::rec ? record : hot) : mid);
        g.fillPath (p);
        return;
    }

    g.setColour (on ? accent : well);
    g.fillRoundedRectangle (r, 1.5f);
    g.setColour (on ? accent : (highlighted ? mid : teal));
    g.drawRoundedRectangle (r, 1.5f, 1.0f);

    const auto fg = on ? ink : mid;
    g.setColour (fg);
    const auto c = r.getCentre();
    juce::Path p;
    switch (icon)
    {
        case Icon::zeroOne:
            g.setFont (font (10.0f, true));
            g.drawText (on ? "1" : "0", getLocalBounds(), juce::Justification::centred);
            break;
        case Icon::solo:
            g.setFont (font (10.0f, true));
            g.drawText ("S", getLocalBounds(), juce::Justification::centred);
            break;
        case Icon::letter:
            g.setFont (font (10.0f, true));
            g.drawText (glyph, getLocalBounds(), juce::Justification::centred);
            break;
        case Icon::up:    p.addTriangle (c.x - 3.5f, c.y + 2.0f, c.x + 3.5f, c.y + 2.0f, c.x, c.y - 3.0f); g.fillPath (p); break;
        case Icon::down:  p.addTriangle (c.x - 3.5f, c.y - 2.0f, c.x + 3.5f, c.y - 2.0f, c.x, c.y + 3.0f); g.fillPath (p); break;
        case Icon::left:  p.addTriangle (c.x + 2.0f, c.y - 3.5f, c.x + 2.0f, c.y + 3.5f, c.x - 3.0f, c.y); g.fillPath (p); break;
        case Icon::right: p.addTriangle (c.x - 2.0f, c.y - 3.5f, c.x - 2.0f, c.y + 3.5f, c.x + 3.0f, c.y); g.fillPath (p); break;
        case Icon::hpf:
            p.startNewSubPath (c.x - 4.5f, c.y + 3.5f);
            p.cubicTo (c.x - 1.0f, c.y + 3.5f, c.x - 1.0f, c.y - 3.5f, c.x + 4.5f, c.y - 3.5f);
            g.strokePath (p, juce::PathStrokeType (1.2f));
            break;
        case Icon::led: case Icon::play: case Icon::rec: break;
    }
}

// ---------------------------------------------------------------------------
SegmentButtons::SegmentButtons (juce::StringArray l, int w) : labels (std::move (l)), segW (w) {}

SegmentButtons::~SegmentButtons()
{
    if (state != nullptr)
        state->removeParameterListener (paramId, this);
}

void SegmentButtons::attach (APVTS& s, const juce::String& id)
{
    state = &s;
    paramId = id;
    s.addParameterListener (id, this);
    selected = juce::roundToInt (s.getRawParameterValue (id)->load());
    repaint();
}

void SegmentButtons::parameterChanged (const juce::String&, float v)
{
    juce::Component::SafePointer<SegmentButtons> safe (this);
    juce::MessageManager::callAsync ([safe, v]
    {
        if (safe != nullptr) { safe->selected = juce::roundToInt (v); safe->repaint(); }
    });
}

int SegmentButtons::hitIndex (juce::Point<int> p) const
{
    const int i = p.x / segW;
    return juce::isPositiveAndBelow (i, labels.size()) && getLocalBounds().contains (p) ? i : -1;
}

void SegmentButtons::mouseDown (const juce::MouseEvent& e)
{
    const int i = hitIndex (e.getPosition());
    if (i < 0)
        return;

    if (state != nullptr)
        if (auto* p = state->getParameter (paramId))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
            p->endChangeGesture();
        }

    if (onClick)
        onClick (i);
}

void SegmentButtons::paint (juce::Graphics& g)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        const auto r = juce::Rectangle<int> (i * segW, 0, segW - 1, getHeight()).toFloat();
        const bool sel = i == selected;
        g.setColour (sel ? accent : (i == hover ? mid.brighter (0.25f) : mid));
        g.fillRoundedRectangle (r.reduced (0.5f), 1.5f);
        g.setColour (ink);
        g.setFont (font (10.0f, sel));
        g.drawFittedText (labels[i], r.toNearestInt().reduced (3, 0), juce::Justification::centredLeft, 1);
    }
}

// ---------------------------------------------------------------------------
void ParamCombo::attach (APVTS& s, const juce::String& id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
    {
        clear (juce::dontSendNotification);
        addItemList (p->choices, 1);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (s, id, *this);
    }
}

// ---------------------------------------------------------------------------
LevelMeter::LevelMeter (std::function<float()> s) : source (std::move (s))
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void LevelMeter::timerCallback()
{
    const float target = source ? juce::jlimit (0.0f, 1.2f, source()) : 0.0f;
    level = target > level ? target : level * 0.82f + target * 0.18f;
    if (level >= peakHold) { peakHold = level; holdFrames = 30; }
    else if (--holdFrames < 0) peakHold *= 0.95f;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (well);
    g.fillRoundedRectangle (r, 1.5f);

    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    const float norm = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);
    const int segs = juce::jmax (4, (int) (r.getHeight() / 3.0f));
    const float segH = (r.getHeight() - 2.0f) / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        const float f = (float) (i + 1) / (float) segs;
        if (f > norm)
            break;
        const auto c = f > 0.97f ? record : (f > 0.85f ? hot : accent);
        g.setColour (c.withAlpha (0.9f));
        g.fillRect (r.getX() + 2.0f, r.getBottom() - 1.0f - (float) (i + 1) * segH, r.getWidth() - 4.0f, segH - 1.0f);
    }
    const float pk = juce::jmap (juce::Decibels::gainToDecibels (peakHold, -60.0f), -60.0f, 0.0f, 0.0f, 1.0f);
    if (pk > 0.02f)
    {
        g.setColour (hot);
        g.fillRect (r.getX() + 2.0f, r.getBottom() - 1.0f - pk * (r.getHeight() - 2.0f), r.getWidth() - 4.0f, 1.0f);
    }
}

// ---------------------------------------------------------------------------
WaveformView::WaveformView() { startTimerHz (30); }

void WaveformView::timerCallback()
{
    const auto* s = source.sample ? source.sample() : nullptr;
    const float ph = source.playhead ? source.playhead() : -1.0f;
    const int rec = source.recState ? source.recState() : 0;
    ++frame;
    // Repaint while something moves; otherwise only on change.
    if (s != lastSample || std::abs (ph - lastPlayhead) > 0.0005f || rec != lastRec || rec != 0 || frame % 15 == 0)
    {
        lastSample = s;
        lastPlayhead = ph;
        lastRec = rec;
        repaint();
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient bg (panelHi.brighter (0.05f), 0, 0, well, 0, r.getHeight(), false);
    g.setGradientFill (bg);
    g.fillRect (r);

    // beat grid (16 divisions)
    g.setColour (teal.withAlpha (0.3f));
    for (int i = 1; i < 16; ++i)
    {
        const float x = r.getWidth() * (float) i / 16.0f;
        g.fillRect (x, 0.0f, 1.0f, i % 4 == 0 ? r.getHeight() : 4.0f);
    }

    const auto* s = source.sample ? source.sample() : nullptr;
    const auto region = source.region ? source.region() : juce::Range<float> (0.0f, 1.0f);
    const int rec = source.recState ? source.recState() : 0;

    if (s != nullptr && ! s->overviewMax.empty())
    {
        const int pts = (int) s->overviewMax.size();
        const float mid = r.getCentreY(), half = r.getHeight() * 0.48f;
        juce::Path wave;
        for (int x = 0; x < (int) r.getWidth(); ++x)
        {
            const int k = juce::jlimit (0, pts - 1, x * pts / juce::jmax (1, (int) r.getWidth()));
            const float hi = mid - juce::jlimit (-1.0f, 1.0f, s->overviewMax[(size_t) k]) * half;
            const float lo = mid - juce::jlimit (-1.0f, 1.0f, s->overviewMin[(size_t) k]) * half;
            wave.addRectangle ((float) x, hi, 1.0f, juce::jmax (1.0f, lo - hi));
        }
        // outside the play region dimmed, inside bright
        g.setColour (accent.withAlpha (0.35f));
        g.fillPath (wave);
        g.saveState();
        g.reduceClipRegion (juce::Rectangle<float> (region.getStart() * r.getWidth(), 0.0f,
                                                    region.getLength() * r.getWidth(), r.getHeight()).toNearestInt());
        g.setColour (accent);
        g.fillPath (wave);
        g.restoreState();
        if (region.getLength() < 0.999f)
        {
            g.setColour (hot.withAlpha (0.10f));
            g.fillRect (region.getStart() * r.getWidth(), 0.0f, region.getLength() * r.getWidth(), r.getHeight());
        }
    }
    else
    {
        g.setColour (accent.withAlpha (0.35f));
        g.fillRect (0.0f, r.getCentreY(), r.getWidth(), 1.0f);
        if (rec == 0)
        {
            g.setColour (accent.withAlpha (dragOver ? 0.9f : 0.45f));
            g.setFont (font (11.0f));
            g.drawText (dragOver ? "Loslassen zum Laden" : "Audiodatei hierher ziehen oder Rec",
                        getLocalBounds(), juce::Justification::centred);
        }
    }

    // slice markers (RCY)
    if (s != nullptr && source.markers)
    {
        const auto marks = source.markers();
        g.setColour (hot.withAlpha (0.55f));
        for (int k = 0; k < marks.size(); ++k)
        {
            const float x = marks[k] * r.getWidth();
            g.fillRect (x, 0.0f, 1.0f, r.getHeight());
            g.setFont (font (8.5f));
            g.drawText (juce::String (k + 1), (int) x + 2, 0, 16, 9, juce::Justification::centredLeft);
        }
    }

    // recording state
    if (rec != 0)
    {
        const bool armed = rec == 1 || rec == 3;
        const float pulse = 0.5f + 0.5f * std::sin ((float) frame * 0.4f);
        g.setColour (record.withAlpha (armed ? 0.10f + 0.12f * pulse : 0.16f));
        g.fillRect (r);
        if (rec == 2 && source.recProgress)
        {
            g.setColour (record.withAlpha (0.55f));
            g.fillRect (0.0f, r.getBottom() - 3.0f, r.getWidth() * source.recProgress(), 3.0f);
        }
        g.setColour (record);
        g.setFont (font (10.0f, true));
        const juce::String label = rec == 1 ? TQ ("REC ARMED – startet auf der Eins") : rec == 2 ? "RECORDING" : rec == 3 ? "OVERDUB ARMED" : "OVERDUB";
        g.drawText (label, getLocalBounds().reduced (4, 2), juce::Justification::topRight);
    }

    const float ph = source.playhead ? source.playhead() : -1.0f;
    if (ph >= 0.0f)
    {
        juce::Path p;
        p.startNewSubPath (r.getWidth() * ph, 0.0f);
        p.lineTo (r.getWidth() * ph, r.getHeight());
        strokeWithGlow (g, p, hot, 1.0f, 0.8f);
    }

    if (dragOver)
    {
        g.setColour (accent);
        g.drawRect (r, 1.5f);
    }
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (onPositionClicked)
        onPositionClicked (juce::jlimit (0.0f, 1.0f, (float) e.x / (float) juce::jmax (1, getWidth())));
}

void WaveformView::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    repaint();
    if (! files.isEmpty() && onFileDropped)
        onFileDropped (juce::File (files[0]));
}

} // namespace torquise
