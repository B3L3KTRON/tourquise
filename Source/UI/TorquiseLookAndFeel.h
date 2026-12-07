#pragma once

#include <JuceHeader.h>

/** UTF-8 string literal → juce::String (needed for umlauts, “–”, “·”, “×” …). */
#define TQ(literal) juce::String (juce::CharPointer_UTF8 (literal))

namespace torquise
{
/** TORQUISE colour CI: cyan on black-petrol, derived from the original
    cyan/n bitmaps and screenshots, slightly softened for modern displays. */
namespace theme
{
    const juce::Colour black      { 0xff030a0b };
    const juce::Colour deep       { 0xff07181a };   // window background
    const juce::Colour panel      { 0xff0c2224 };   // module panels
    const juce::Colour panelHi    { 0xff123033 };   // top of panel gradient
    const juce::Colour well       { 0xff0a1c1e };   // fields, wells
    const juce::Colour teal       { 0xff2a5458 };   // inactive / tracks
    const juce::Colour mid        { 0xff4a9fa2 };   // value boxes, inactive bars
    const juce::Colour accent     { 0xff6ff6f3 };   // labels, active
    const juce::Colour hot        { 0xffc8ffff };   // playheads, highlights
    const juce::Colour ink        { 0xff051416 };   // text on light bars
    const juce::Colour record     { 0xffff3b30 };
    const juce::Colour warn       { 0xffffb020 };

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    /** Soft glow behind a path (stroked several times with falling alpha). */
    void strokeWithGlow (juce::Graphics&, const juce::Path&, juce::Colour, float thickness, float glow = 1.0f);
}

class TorquiseLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    TorquiseLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::font (10.5f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override { return theme::font (12.0f); }

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
};

} // namespace torquise
