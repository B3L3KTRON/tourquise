#include "MainView.h"

namespace torquise
{
using namespace theme;

namespace
{
    // Panels and titles of the original background (decoded from GUI patch).
    struct Panel { int x, y, w, h; };
    constexpr Panel panels[] = {
        { 0, 26, 779, 274 },                                   // RCY
        { 0, 301, 779, 79 }, { 0, 381, 779, 79 }, { 0, 461, 779, 79 }, { 0, 541, 779, 79 },   // LOP1–4
        { 0, 621, 274, 79 }, { 275, 621, 199, 79 }, { 475, 621, 304, 79 },                     // EFX1, XFD, EFX2
        { 780, 26, 234, 222 },                                 // ETR
        { 780, 263, 77, 79 }, { 858, 263, 156, 79 },           // BPF, RTG
        { 780, 343, 77, 79 }, { 858, 343, 156, 79 },           // WID, EQS
        { 780, 423, 234, 89 },                                 // LMT
        { 780, 527, 234, 79 },                                 // MIX / BUS2
        { 780, 621, 234, 79 },                                 // SEQ
    };

    struct Title { const char* text; int x, y; bool rightAligned; };
    constexpr Title titles[] = {
        { "RCY", 686, 30, true },  { "LOP1", 686, 305, true }, { "LOP2", 686, 385, true },
        { "LOP3", 686, 465, true }, { "LOP4", 686, 545, true }, { "EFX2", 686, 625, true },
        { "EFX1", 63, 625, false }, { "XFD", 311, 625, false },
        { "ETR", 802, 30, false }, { "BPF", 802, 266, false }, { "RTG", 880, 266, false },
        { "WID", 802, 346, false }, { "EQS", 880, 346, false }, { "LMT", 802, 426, false },
        { "MIX", 802, 530, false }, { "BUS2", 919, 530, false }, { "SEQ", 802, 625, false },
    };

    struct Strip { const char* text; int y; };
    constexpr Strip strips[] = { { "Master Effects", 249 }, { "Master Outputs", 513 }, { "Master Sequence", 607 } };
}

MainView::MainView (TorquiseProcessor& p)
{
    auto put = [this] (std::unique_ptr<juce::Component> c, int x, int y, int w, int h)
    {
        addAndMakeVisible (*c);
        c->setBounds (x, y, w, h);
        modules.push_back (std::move (c));
    };

    put (makeHeader (p), 0, 0, gridWidth, 26);
    put (std::make_unique<RcyModule> (p), 7, 28, 774, 269);
    for (int i = 0; i < 4; ++i)
        put (std::make_unique<LopModule> (p, i + 1), 7, 303 + i * 80, 774, 79);
    auto etrModule = std::make_unique<EtrModule> (p);
    auto* etrPtr = etrModule.get();
    put (std::move (etrModule), 784, 30, 229, 219);
    put (makeBpf (p), 785, 281, 64, 59);
    put (makeRtg (p), 863, 265, 145, 79);
    put (makeWid (p), 785, 361, 64, 59);
    put (makeEqs (p), 863, 361, 139, 59);
    put (makeLmt (p), 785, 427, 219, 89);
    put (makeOut (p), 802, 545, 199, 59);
    put (makeSeq (p), 802, 639, 205, 59);
    put (makeEfx (p, 1), 35, 625, 229, 79);
    put (makeXfd (p), 289, 639, 174, 49);
    put (makeEfx (p, 2), 488, 625, 229, 79);

    // ETR voice editor overlay (the original's separate ETR window)
    etrEditor = std::make_unique<EtrEditor> (p);
    addChildComponent (*etrEditor);
    etrEditor->setBounds (0, 381, 779, 319);
    etrEditor->onClose = [this] { etrEditor->setVisible (false); };
    etrPtr->onEditVoices = [this] { etrEditor->setVisible (! etrEditor->isVisible()); etrEditor->toFront (false); };

    // fine scanline texture, as in the original background, but subtle
    texture = juce::Image (juce::Image::ARGB, 4, 4, true);
    for (int x = 0; x < 4; ++x)
    {
        texture.setPixelAt (x, 0, accent.withAlpha (0.035f));
        texture.setPixelAt (x, 1, accent.withAlpha (0.035f));
    }
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (black);

    // header
    {
        juce::ColourGradient hg (panelHi, 0, 0, deep, 0, 26, false);
        g.setGradientFill (hg);
        g.fillRect (0, 0, gridWidth, 25);
    }

    for (auto& pnl : panels)
    {
        const auto r = juce::Rectangle<int> (pnl.x, pnl.y, pnl.w, pnl.h).toFloat();
        juce::ColourGradient grad (panelHi, 0, r.getY(), panel.darker (0.35f), 0, r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRect (r);
        g.setTiledImageFill (texture, 0, 0, 1.0f);
        g.fillRect (r);
        g.setColour (accent.withAlpha (0.06f));
        g.fillRect (r.withHeight (1.0f));
    }

    for (auto& s : strips)
    {
        const auto r = juce::Rectangle<float> (780.0f, (float) s.y, 234.0f, 13.0f);
        juce::ColourGradient sg (mid.withAlpha (0.85f), r.getX(), 0, teal.withAlpha (0.5f), r.getRight(), 0, false);
        g.setGradientFill (sg);
        g.fillRect (r);
        g.setColour (ink);
        g.setFont (font (10.0f, true));
        g.drawText (juce::String (":::: ") + s.text, r.toNearestInt().withTrimmedLeft (4), juce::Justification::centredLeft);
    }

    g.setFont (font (13.0f, true));
    for (auto& t : titles)
    {
        const juce::String text = t.rightAligned ? juce::String (t.text) + "  |" : juce::String ("|  ") + t.text;
        const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 2;
        const auto area = t.rightAligned ? juce::Rectangle<int> (t.x - w, t.y, w, 15) : juce::Rectangle<int> (t.x, t.y, w, 15);
        g.setColour (accent.withAlpha (0.16f));
        g.drawText (text, area.translated (0, 1).expanded (1, 0), juce::Justification::centredLeft);
        g.setColour (accent);
        g.drawText (text, area, juce::Justification::centredLeft);
    }
}

} // namespace torquise
