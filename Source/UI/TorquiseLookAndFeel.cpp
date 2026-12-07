#include "TorquiseLookAndFeel.h"

namespace torquise
{
void theme::strokeWithGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float thickness, float glow)
{
    const juce::PathStrokeType::EndCapStyle cap = juce::PathStrokeType::rounded;
    if (glow > 0.0f)
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (c.withAlpha (0.07f * glow));
            g.strokePath (p, juce::PathStrokeType (thickness + (float) i * 2.2f, juce::PathStrokeType::curved, cap));
        }
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, cap));
}

TorquiseLookAndFeel::TorquiseLookAndFeel()
{
    using namespace theme;
    setColour (juce::ResizableWindow::backgroundColourId, deep);
    setColour (juce::DocumentWindow::textColourId, accent);
    setColour (juce::ComboBox::backgroundColourId, black);
    setColour (juce::ComboBox::textColourId, accent);
    setColour (juce::ComboBox::outlineColourId, teal);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, black);
    setColour (juce::PopupMenu::textColourId, accent);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::Label::textColourId, accent);
    setColour (juce::TextButton::buttonColourId, panel);
    setColour (juce::TextButton::textColourOffId, accent);
    setColour (juce::TooltipWindow::backgroundColourId, black);
    setColour (juce::TooltipWindow::textColourId, accent);
    setColour (juce::TooltipWindow::outlineColourId, teal);
}

void TorquiseLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                            float startAngle, float endAngle, juce::Slider& s)
{
    using namespace theme;
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float ringR = size * 0.5f - 2.5f;
    const float ringW = juce::jmax (2.0f, size * 0.085f);
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool hover = s.isMouseOverOrDragging();

    // Track
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour (teal.withAlpha (0.55f));
    g.strokePath (track, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Value arc (bipolar controls grow from the top)
    const bool bipolar = s.getProperties()["bipolar"];
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        strokeWithGlow (g, value, accent, ringW, hover ? 1.4f : 1.0f);
    }

    // Body
    const float bodyR = ringR - ringW - 1.5f;
    juce::ColourGradient body (mid.brighter (0.15f), centre.x - bodyR * 0.5f, centre.y - bodyR * 0.7f,
                               teal.darker (0.6f), centre.x + bodyR * 0.6f, centre.y + bodyR, true);
    g.setGradientFill (body);
    g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour (black.withAlpha (0.6f));
    g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 0.8f);

    // Pointer
    juce::Path pointer;
    const auto tip   = centre.getPointOnCircumference (bodyR - 1.0f, angle);
    const auto inner = centre.getPointOnCircumference (bodyR * 0.25f, angle);
    pointer.startNewSubPath (inner);
    pointer.lineTo (tip);
    strokeWithGlow (g, pointer, hot, juce::jmax (1.5f, size * 0.06f), 0.6f);
}

void TorquiseLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                            juce::Slider::SliderStyle style, juce::Slider& s)
{
    using namespace theme;
    if (style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
        return;
    }

    // Crossfader: recessed track + glowing cap.
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto trackArea = r.withSizeKeepingCentre (r.getWidth(), 6.0f);
    g.setColour (well);
    g.fillRoundedRectangle (trackArea, 3.0f);
    g.setColour (teal);
    g.drawRoundedRectangle (trackArea, 3.0f, 1.0f);

    const float centreX = r.getCentreX();
    juce::Path lit;
    lit.startNewSubPath (centreX, r.getCentreY());
    lit.lineTo (pos, r.getCentreY());
    strokeWithGlow (g, lit, accent.withAlpha (0.8f), 2.0f, 0.8f);

    const auto cap = juce::Rectangle<float> (10.0f, r.getHeight() - 2.0f).withCentre ({ pos, r.getCentreY() });
    g.setColour (accent);
    g.fillRoundedRectangle (cap, 2.5f);
    g.setColour (ink);
    g.drawLine (pos, cap.getY() + 3.0f, pos, cap.getBottom() - 3.0f, 1.2f);
}

void TorquiseLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace theme;
    const auto r = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
    g.setColour (black);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (box.isMouseOver() ? accent.withAlpha (0.7f) : teal);
    g.drawRoundedRectangle (r, 2.0f, 1.0f);

    // up/down chevrons like the original umenu
    const float cx = (float) width - 8.0f, cy = (float) height * 0.5f;
    juce::Path arrows;
    arrows.addTriangle (cx - 3.0f, cy - 1.5f, cx + 3.0f, cy - 1.5f, cx, cy - 5.0f);
    arrows.addTriangle (cx - 3.0f, cy + 1.5f, cx + 3.0f, cy + 1.5f, cx, cy + 5.0f);
    g.setColour (accent);
    g.fillPath (arrows);
}

void TorquiseLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (3, 0, box.getWidth() - 16, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void TorquiseLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (theme::black);
    g.setColour (theme::teal);
    g.drawRect (0, 0, width, height);
}

void TorquiseLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                             bool isHighlighted, bool isTicked, bool, const juce::String& text,
                                             const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    using namespace theme;
    if (isSeparator)
    {
        g.setColour (teal);
        g.fillRect (area.reduced (6, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour (accent);
        g.fillRect (area);
    }
    g.setColour (isHighlighted ? ink : (isActive ? accent : teal));
    g.setFont (getPopupMenuFont());
    auto r = area.reduced (8, 0);
    if (isTicked)
        g.fillEllipse (r.removeFromLeft (8).withSizeKeepingCentre (5, 5).toFloat());
    else
        r.removeFromLeft (8);
    g.drawFittedText (text, r.withTrimmedLeft (4), juce::Justification::centredLeft, 1);
}

void TorquiseLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll (theme::black);
    g.setColour (theme::teal);
    g.drawRect (0, 0, width, height);
    g.setColour (theme::accent);
    g.setFont (theme::font (12.0f));
    g.drawFittedText (text, 6, 2, width - 12, height - 4, juce::Justification::centredLeft, 3);
}

} // namespace torquise
