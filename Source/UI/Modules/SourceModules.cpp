#include "Modules.h"

namespace torquise
{
using namespace theme;

namespace
{
    template <typename C, typename... Args>
    C& place (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, int x, int y, int w, int h, Args&&... args)
    {
        auto* c = new C (std::forward<Args> (args)...);
        owner.add (c);
        parent.addAndMakeVisible (c);
        c->setBounds (x, y, w, h);
        return *c;
    }

    void caption (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, const juce::String& t,
                  int x, int y, int w, juce::Justification j = juce::Justification::centredLeft)
    {
        place<Caption> (parent, owner, x, y, w, 13, t, j);
    }

    IconToggle& toggle (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, APVTS& s,
                        const juce::String& paramId, IconToggle::Icon icon, int x, int y, int size = 15)
    {
        auto& t = place<IconToggle> (parent, owner, x, y, size, size, icon,
                                     s.getParameter (paramId) != nullptr ? s.getParameter (paramId)->getName (64) : juce::String());
        t.attach (s, paramId);
        return t;
    }

    ParamKnob& knob (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, APVTS& s,
                     const juce::String& paramId, const juce::String& label, int x, int y, bool bipolar = false)
    {
        return place<ParamKnob> (parent, owner, x, y, ParamKnob::width, ParamKnob::height, s, paramId, label, bipolar);
    }

    /** Folder menus, file name, Bars, wave, region buttons, Grid, Empty —
        the identical top/centre block of RCY and LOP (x0 = 173/174). */
    WaveformView& sampleBlock (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, APVTS& s,
                               const juce::String& prefix, int x0)
    {
        for (int k = 0; k < 2; ++k)
        {
            auto& folder = place<juce::ComboBox> (parent, owner, x0 + k * 63, 2, 62, 14);
            folder.addItem ("Folder" + juce::String (k + 1), 1);
            folder.setSelectedId (1, juce::dontSendNotification);
            folder.setTooltip ("Sample-Ordner " + juce::String (k + 1));
        }

        auto& name = place<Caption> (parent, owner, x0 + 128, 1, 190, 15, "> Empty", juce::Justification::centredLeft, true);
        caption (parent, owner, "Bars", x0 + 321, 3, 26);
        auto& bars = place<ParamCombo> (parent, owner, x0 + 347, 2, 40, 14);
        bars.attach (s, prefix + "_bars");

        auto& wave = place<WaveformView> (parent, owner, x0, 16, 386, 43);
        wave.onFileDropped = [&name] (const juce::File& f) { name.setText ("> " + f.getFileName()); };

        auto& seg = place<SegmentButtons> (parent, owner, x0, 59, 6 * 39, 15, blockNames());
        seg.attach (s, prefix + "_block");
        juce::Component::SafePointer<WaveformView> safeWave (&wave);
        seg.onClick = [safeWave] (int i)
        {
            if (safeWave == nullptr || i == 5) return;
            const float len = 1.0f / (float) (1 << i);
            safeWave->setRegion (0.0f, len);
        };

        toggle (parent, owner, s, prefix + "_grid", IconToggle::Icon::zeroOne, x0 + 234, 59);
        caption (parent, owner, "Grid", x0 + 250, 60, 30);

        auto& empty = place<SegmentButtons> (parent, owner, x0 + 347, 59, 39, 15, juce::StringArray { "Empty" });
        juce::Component::SafePointer<Caption> safeName (&name);
        empty.onClick = [safeName, safeWave] (int)
        {
            if (safeName != nullptr) safeName->setText ("> Empty");
            if (safeWave != nullptr) safeWave->setFileName ({});
        };
        return wave;
    }
}

// ===========================================================================
DragNumber::DragNumber (APVTS& s, const juce::String& id, int d, bool dk)
    : state (s), param (s.getParameter (id)), paramId (id), decimals (d), dark (dk)
{
    s.addParameterListener (id, this);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    if (param != nullptr)
        setTooltip (param->getName (64));
}

DragNumber::~DragNumber() { state.removeParameterListener (paramId, this); }

void DragNumber::parameterChanged (const juce::String&, float)
{
    juce::Component::SafePointer<DragNumber> safe (this);
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->repaint(); });
}

void DragNumber::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (dark ? well : mid);
    g.fillRoundedRectangle (r, 1.5f);
    if (dark) { g.setColour (teal); g.drawRoundedRectangle (r, 1.5f, 1.0f); }
    g.setColour (dark ? accent : ink);
    g.setFont (font (10.0f, dark));
    const float v = param != nullptr ? param->convertFrom0to1 (param->getValue()) : 0.0f;
    g.drawFittedText (juce::String (v, decimals), getLocalBounds().reduced (3, 0), juce::Justification::centredLeft, 1);
}

void DragNumber::mouseDown (const juce::MouseEvent&)
{
    if (param == nullptr) return;
    dragStart = param->getValue();
    param->beginChangeGesture();
}

void DragNumber::mouseDrag (const juce::MouseEvent& e)
{
    if (param == nullptr) return;
    const float speed = e.mods.isAltDown() ? 0.0005f : 0.004f;
    param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() * speed));
}

void DragNumber::mouseUp (const juce::MouseEvent&)            { if (param != nullptr) param->endChangeGesture(); }
void DragNumber::mouseDoubleClick (const juce::MouseEvent&)   { if (param != nullptr) param->setValueNotifyingHost (param->getDefaultValue()); }

// ===========================================================================
ChannelStrip::ChannelStrip (TorquiseProcessor& p, const juce::String& prefix)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;

    place<LabelBar> (*this, parts, 0, 0, 40, 15, "Run");
    toggle (*this, parts, s, prefix + "_sw", I::play, 0, 14, 40).setSize (40, 30);
    place<LevelMeter> (*this, parts, 0, 44, 40, 14, [] { return 0.0f; });   // auto-fade progress (milestone 2)
    knob (*this, parts, s, prefix + "_distort", "Distort", 39, 0);
    knob (*this, parts, s, prefix + "_volume", "Volume", 78, 0);
    place<LevelMeter> (*this, parts, 117, 0, 15, 58, [] { return 0.0f; });

    caption (*this, parts, "In",   132, 1, 23, juce::Justification::centredRight);
    caption (*this, parts, "Out",  132, 15, 23, juce::Justification::centredRight);
    caption (*this, parts, "Hpf",  132, 29, 23, juce::Justification::centredRight);
    caption (*this, parts, "Solo", 132, 43, 23, juce::Justification::centredRight);
    place<IconToggle> (*this, parts, 155, 0, 15, 15, I::up, "Meter: Eingang");
    place<IconToggle> (*this, parts, 155, 14, 15, 15, I::down, "Meter: Ausgang");
    toggle (*this, parts, s, prefix + "_lowcut", I::hpf, 155, 28);
    toggle (*this, parts, s, prefix + "_solo", I::solo, 155, 42);

    toggle (*this, parts, s, prefix + "_dry", I::zeroOne, 169, 0);
    toggle (*this, parts, s, prefix + "_bus2", I::zeroOne, 169, 14);
    toggle (*this, parts, s, prefix + "_fx1", I::zeroOne, 169, 28);
    toggle (*this, parts, s, prefix + "_fx2", I::zeroOne, 169, 42);
    caption (*this, parts, "Mix",  186, 1, 30);
    caption (*this, parts, "Bus2", 186, 15, 30);
    caption (*this, parts, "Efx1", 186, 29, 30);
    caption (*this, parts, "Efx2", 186, 43, 30);
}

// ===========================================================================
MemorySlots::MemorySlots()
{
    function.addItemList ({ "Store", "Undo", "Copy", "Paste" }, 1);
    function.setTextWhenNothingSelected ("Function");
    addAndMakeVisible (function);
}

void MemorySlots::resized() { function.setBounds (getWidth() - 79, 0, 79, 14); }

void MemorySlots::paint (juce::Graphics& g)
{
    const int cells = 11, cw = 12;
    for (int i = 0; i < cells; ++i)
    {
        const auto r = juce::Rectangle<float> ((float) (i * cw), 0.0f, (float) cw - 1.0f, 13.0f);
        g.setColour (i == selected ? accent : well);
        g.fillRect (r);
        g.setColour (teal);
        g.drawRect (r, 1.0f);
        g.setColour (i == selected ? accent : accent.withAlpha (0.7f));
        g.setFont (font (9.5f, i == selected));
        g.drawText (juce::String (i), (int) r.getX(), 15, cw, 12, juce::Justification::centred);
    }
}

void MemorySlots::mouseDown (const juce::MouseEvent& e)
{
    const int i = e.x / 12;
    if (juce::isPositiveAndBelow (i, 11)) { selected = i; repaint(); }
}

// ===========================================================================
/** RCY step editor: indicator, Step, Slice, Pitch, Filter, Roll, Reverse. */
class RcyModule::Lanes final : public juce::Component
{
public:
    explicit Lanes (PatternStore& p) : patterns (p) {}

    void setStep (int s) { if (s != current) { current = s; repaint(); } }

    // lane: y, height (local coordinates, original grid)
    struct Lane { int lane; int y; int h; bool isToggle; bool bipolar; };
    static constexpr std::array<Lane, 6> lanes {{
        { PatternStore::step,    12, 14, true,  false },
        { PatternStore::slice,   25, 40, false, false },
        { PatternStore::pitch,   65, 73, false, true  },
        { PatternStore::filter, 138, 20, false, false },
        { PatternStore::roll,   158, 20, false, false },
        { PatternStore::reverse,178, 14, true,  false },
    }};

    void paint (juce::Graphics& g) override
    {
        const float sw = (float) getWidth() / (float) PatternStore::rcySteps;

        // step indicator row
        for (int s = 0; s < PatternStore::rcySteps; ++s)
        {
            const auto r = juce::Rectangle<float> ((float) s * sw + 1.0f, 3.0f, sw - 2.0f, 5.0f);
            g.setColour (s == current ? hot : (s % 4 == 0 ? teal.brighter (0.2f) : teal.withAlpha (0.6f)));
            g.fillRoundedRectangle (r, 1.0f);
        }

        for (auto& l : lanes)
        {
            const auto area = juce::Rectangle<float> (0.0f, (float) l.y, (float) getWidth(), (float) l.h);
            g.setColour (well);
            g.fillRect (area.reduced (0.0f, 0.5f));
            if (l.bipolar)
            {
                g.setColour (teal.withAlpha (0.6f));
                g.fillRect (area.getX(), area.getCentreY(), area.getWidth(), 1.0f);
            }

            for (int s = 0; s < PatternStore::rcySteps; ++s)
            {
                const float v = patterns.getRcy (l.lane, s);
                auto cell = juce::Rectangle<float> ((float) s * sw + 0.5f, area.getY() + 1.0f, sw - 1.0f, area.getHeight() - 2.0f);
                const bool now = s == current;
                if (l.isToggle)
                {
                    g.setColour (v > 0.5f ? (now ? hot : accent) : teal.withAlpha (0.35f));
                    g.fillRect (cell.reduced (1.0f, 1.5f));
                }
                else if (l.bipolar)
                {
                    const float c = cell.getCentreY();
                    const float y = cell.getY() + (1.0f - v) * cell.getHeight();
                    g.setColour ((now ? hot : mid).withAlpha (0.95f));
                    g.fillRect (cell.getX(), juce::jmin (c, y), cell.getWidth(), juce::jmax (1.0f, std::abs (c - y)));
                }
                else
                {
                    const float hgt = juce::jmax (1.0f, v * cell.getHeight());
                    g.setColour (now ? hot : mid);
                    g.fillRect (cell.withTop (cell.getBottom() - hgt));
                }
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        activeLane = -1;
        for (int i = 0; i < (int) lanes.size(); ++i)
            if (e.y >= lanes[(size_t) i].y && e.y < lanes[(size_t) i].y + lanes[(size_t) i].h)
                activeLane = i;
        if (activeLane >= 0 && lanes[(size_t) activeLane].isToggle)
        {
            const int s = stepAt (e.x);
            paintValue = patterns.getRcy (lanes[(size_t) activeLane].lane, s) > 0.5f ? 0.0f : 1.0f;
        }
        edit (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override { edit (e); }

private:
    int stepAt (int x) const { return juce::jlimit (0, PatternStore::rcySteps - 1, x * PatternStore::rcySteps / juce::jmax (1, getWidth())); }

    void edit (const juce::MouseEvent& e)
    {
        if (activeLane < 0) return;
        const auto& l = lanes[(size_t) activeLane];
        const int s = stepAt (e.x);
        float v = paintValue;
        if (! l.isToggle)
        {
            v = 1.0f - (float) (e.y - l.y) / (float) l.h;
            if (l.lane == PatternStore::slice)   // snap to 16 slices
                v = std::round (v * (PatternStore::rcySlices - 1)) / (float) (PatternStore::rcySlices - 1);
        }
        patterns.setRcy (l.lane, s, v);
        repaint();
    }

    PatternStore& patterns;
    int current = -1, activeLane = -1;
    float paintValue = 1.0f;
};

RcyModule::RcyModule (TorquiseProcessor& p) : proc (p)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;

    toggle (*this, parts, s, "rcy1_declick", I::zeroOne, 18, 0);
    caption (*this, parts, "Declick", 34, 1, 50);
    knob (*this, parts, s, "rcy1_tune",   "Tune",   18, 16, true);
    knob (*this, parts, s, "rcy1_glide",  "Glide",  57, 16);
    knob (*this, parts, s, "rcy1_attack", "Attack", 96, 16);
    knob (*this, parts, s, "rcy1_decay",  "Decay",  135, 16);
    toggle (*this, parts, s, "rcy1_filter_sw", I::led, 0, 89, 17);
    knob (*this, parts, s, "rcy1_filter_f", "f", 18, 75);
    knob (*this, parts, s, "rcy1_filter_q", "q", 57, 75);

    sampleBlock (*this, parts, s, "rcy1", 174);
    place<ChannelStrip> (*this, parts, 560, 16, ChannelStrip::width, ChannelStrip::height, p, "rcy1");

    lanes = &place<Lanes> (*this, parts, 174, 77, 387, 192, p.getPatterns());
    const char* laneNames[] = { "Step -", "Slice -", "Pitch -", "Filter -", "Roll -", "Reverse -" };
    const int laneCaptionY[] = { 89, 115, 172, 218, 238, 255 };
    for (int i = 0; i < 6; ++i)
        caption (*this, parts, laneNames[i], 110, laneCaptionY[i], 62, juce::Justification::centredRight);

    const char* sideNames[] = { "- Step", "- Slice", "- Pitch", "- Filter", "- Roll", "- Reverse" };
    for (int i = 0; i < 6; ++i)
    {
        auto& rr = place<SegmentButtons> (*this, parts, 599, 103 + i * 13, 78, 13, juce::StringArray { "Random", "Reset" });
        rr.onClick = [this, i] (int which)
        {
            juce::Random rnd;
            if (which == 0) proc.getPatterns().randomiseRcyLane (i, rnd);
            else            proc.getPatterns().resetRcyLane (i);
            lanes->repaint();
        };
        caption (*this, parts, sideNames[i], 679, 103 + i * 13, 70);
    }

    caption (*this, parts, "Random pitch option", 597, 187, 120);
    toggle (*this, parts, s, "rcy1_random_halfrange", I::zeroOne, 599, 203);
    caption (*this, parts, "Half range", 616, 204, 80);
    toggle (*this, parts, s, "rcy1_random_octave", I::zeroOne, 599, 219);
    caption (*this, parts, "Only octaves", 616, 220, 80);

    place<MemorySlots> (*this, parts, 562, 240, 212, 28);
    startTimerHz (30);
}

void RcyModule::paint (juce::Graphics& g)
{
    // thin rules that group the knob blocks
    g.setColour (teal.withAlpha (0.35f));
    g.fillRect (174, 76, 387, 1);
}

void RcyModule::timerCallback()
{
    const int st = proc.getTransport().getCurrentStep();
    lanes->setStep (st < 0 ? -1 : st % PatternStore::rcySteps);
}

// ===========================================================================
LopModule::LopModule (TorquiseProcessor& p, int i) : proc (p), index (i)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;
    const auto prefix = "lop" + juce::String (i);

    // Mode radio (Normal, Grain, Drill, Ext In for LOP1)
    juce::StringArray modes { "Normal", "Grain", "Drill" };
    if (i == 1) modes.add ("Ext In");
    for (int m = 0; m < modes.size(); ++m)
    {
        caption (*this, parts, modes[m], 0, 2 + m * 18, 37, juce::Justification::centredRight);
        auto& b = place<IconToggle> (*this, parts, 39, 1 + m * 18, 16, 16, I::led, modes[m]);
        b.setRadioGroupId (1000 + i);
        b.onClick = [this, m]
        {
            if (auto* prm = proc.getState().getParameter (ids::lop (index, "mode")))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) m));
        };
    }

    toggle (*this, parts, s, prefix + "_reverse", I::zeroOne, 56, 0);
    caption (*this, parts, "Reverse", 72, 1, 60);

    for (int k = 0; k < 3; ++k)
        knobs[(size_t) k] = &knob (*this, parts, s, prefix + "_tune", "----", 56 + k * 39, 16, k == 0);

    sampleBlock (*this, parts, s, prefix, 173);
    place<ChannelStrip> (*this, parts, 559, 16, ChannelStrip::width, ChannelStrip::height, p, prefix);

    s.addParameterListener (prefix + "_mode", this);
    applyMode (juce::roundToInt (s.getRawParameterValue (prefix + "_mode")->load()));
}

LopModule::~LopModule() { proc.getState().removeParameterListener (ids::lop (index, "mode"), this); }

void LopModule::parameterChanged (const juce::String&, float v)
{
    juce::Component::SafePointer<LopModule> safe (this);
    juce::MessageManager::callAsync ([safe, v] { if (safe != nullptr) safe->applyMode (juce::roundToInt (v)); });
}

void LopModule::applyMode (int mode)
{
    const auto labels = lopKnobLabels (mode);
    const auto idsForMode = lopKnobIds (index, mode);
    for (int k = 0; k < 3; ++k)
        knobs[(size_t) k]->bind (idsForMode[k], labels[k]);

    // reflect in the radio LEDs
    int seen = 0;
    for (auto* c : parts)
        if (auto* t = dynamic_cast<IconToggle*> (c))
            if (t->getRadioGroupId() == 1000 + index)
                t->setToggleState (seen++ == mode, juce::dontSendNotification);
}

// ===========================================================================
class EtrModule::Grid final : public juce::Component
{
public:
    explicit Grid (PatternStore& p) : patterns (p) {}
    void setStep (int s) { if (s != current) { current = s; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        const float cw = (float) getWidth() / PatternStore::etrSteps;
        // indicator row (top 13 px)
        for (int s = 0; s < PatternStore::etrSteps; ++s)
        {
            g.setColour (s == current ? hot : (s % 4 == 0 ? teal.brighter (0.2f) : teal.withAlpha (0.6f)));
            g.fillRoundedRectangle ((float) s * cw + 1.5f, 4.0f, cw - 3.0f, 5.0f, 1.0f);
        }
        for (int v = 0; v < PatternStore::numEtrVoices; ++v)
            for (int s = 0; s < PatternStore::etrSteps; ++s)
            {
                const auto r = juce::Rectangle<float> ((float) s * cw + 0.5f, 13.0f + (float) v * 12.25f, cw - 1.0f, 11.25f);
                const bool on = patterns.getEtr (v, s);
                g.setColour (on ? (s == current ? hot : accent) : (s % 4 == 0 ? teal.withAlpha (0.55f) : teal.withAlpha (0.35f)));
                g.fillRect (r);
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto cell = cellAt (e.getPosition());
        if (cell.x < 0) return;
        paintOn = ! patterns.getEtr (cell.y, cell.x);
        patterns.setEtr (cell.y, cell.x, paintOn);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto cell = cellAt (e.getPosition());
        if (cell.x < 0) return;
        patterns.setEtr (cell.y, cell.x, paintOn);
        repaint();
    }

private:
    juce::Point<int> cellAt (juce::Point<int> p) const
    {
        const int s = p.x * PatternStore::etrSteps / juce::jmax (1, getWidth());
        const int v = (int) ((float) (p.y - 13) / 12.25f);
        if (p.y < 13 || ! juce::isPositiveAndBelow (s, PatternStore::etrSteps) || ! juce::isPositiveAndBelow (v, (int) PatternStore::numEtrVoices))
            return { -1, -1 };
        return { s, v };
    }

    PatternStore& patterns;
    int current = -1;
    bool paintOn = true;
};

EtrModule::EtrModule (TorquiseProcessor& p) : proc (p)
{
    auto& tools = place<SegmentButtons> (*this, parts, 93, 0, 120, 15, juce::StringArray { "Random", "Reset", "Voices" }, 40);
    tools.onClick = [this] (int which)
    {
        juce::Random rnd;
        for (int v = 0; v < PatternStore::numEtrVoices; ++v)
        {
            if (which == 0) proc.getPatterns().randomiseEtrVoice (v, rnd);
            if (which == 1) proc.getPatterns().resetEtrVoice (v);
        }
        grid->repaint();
    };

    grid = &place<Grid> (*this, parts, 18, 14, 194, 111, p.getPatterns());
    const char* voices[] = { "PC", "OH", "CH", "HT", "LT", "SD", "BD", "AC" };
    for (int v = 0; v < 8; ++v)
        caption (*this, parts, voices[v], 0, 27 + (int) ((float) v * 12.25f) - 1, 18);

    place<MemorySlots> (*this, parts, 18, 127, 194, 28);
    place<ChannelStrip> (*this, parts, 18, 157, ChannelStrip::width, ChannelStrip::height, p, "etr");
    startTimerHz (30);
}

void EtrModule::timerCallback()
{
    const int st = proc.getTransport().getCurrentStep();
    grid->setStep (st < 0 ? -1 : st % PatternStore::etrSteps);
}

} // namespace torquise
