#include "Modules.h"
#include <BinaryData.h>

namespace torquise
{
using namespace theme;

namespace
{
    /** Generic container that owns its parts. */
    struct Box : juce::Component
    {
        juce::OwnedArray<juce::Component> parts;

        template <typename C, typename... Args>
        C& add (int x, int y, int w, int h, Args&&... args)
        {
            auto* c = new C (std::forward<Args> (args)...);
            parts.add (c);
            addAndMakeVisible (c);
            c->setBounds (x, y, w, h);
            return *c;
        }

        void caption (const juce::String& t, int x, int y, int w, juce::Justification j = juce::Justification::centredLeft)
        {
            add<Caption> (x, y, w, 13, t, j);
        }

        ParamKnob& knob (APVTS& s, const juce::String& id, const juce::String& label, int x, int y, bool bipolar = false)
        {
            return add<ParamKnob> (x, y, ParamKnob::width, ParamKnob::height, s, id, label, bipolar);
        }

        IconToggle& toggle (APVTS& s, const juce::String& id, IconToggle::Icon icon, int x, int y, int size = 15)
        {
            auto* p = s.getParameter (id);
            auto& t = add<IconToggle> (x, y, size, size, icon, p != nullptr ? p->getName (64) : juce::String());
            t.attach (s, id);
            return t;
        }
    };
}

std::unique_ptr<juce::Component> makeBpf (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    b->toggle (p.getState(), "bpf_sw", IconToggle::Icon::led, 0, 14, 17);
    b->knob (p.getState(), "bpf_f", "f", 17, 0);
    return b;
}

std::unique_ptr<juce::Component> makeRtg (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    auto& s = p.getState();
    b->toggle (s, "rtg_rw", IconToggle::Icon::zeroOne, 56, 1);
    b->caption ("Random Walk", 72, 2, 70);
    b->toggle (s, "rtg_sw", IconToggle::Icon::led, 0, 31, 17);
    b->knob (s, "rtg_pan", "Pan", 17, 17, true);
    b->knob (s, "rtg_volume", "Volume", 56, 17);
    b->add<LevelMeter> (97, 17, 12, 58, [] { return 0.0f; });
    b->add<LevelMeter> (111, 17, 12, 58, [] { return 0.0f; });
    return b;
}

std::unique_ptr<juce::Component> makeWid (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    b->toggle (p.getState(), "wid_sw", IconToggle::Icon::led, 0, 14, 17);
    b->knob (p.getState(), "wid_enhance", "Enhance", 17, 0);
    return b;
}

std::unique_ptr<juce::Component> makeEqs (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    b->toggle (p.getState(), "eqs_sw", IconToggle::Icon::led, 0, 14, 17);
    b->knob (p.getState(), "eqs_low", "100Hz", 17, 0, true);
    b->knob (p.getState(), "eqs_high", "10kHz", 56, 0, true);
    return b;
}

std::unique_ptr<juce::Component> makeLmt (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    auto& s = p.getState();
    auto& presets = b->add<juce::ComboBox> (134, 0, 79, 14);
    presets.setTextWhenNothingSelected ("Presets");
    presets.addItemList ({ "Gentle", "Medium", "Hard", "Wall", "Peak limit" }, 1);
    b->toggle (s, "lmt_sw", IconToggle::Icon::led, 0, 28, 17);
    const char* idsArr[]  = { "lmt_thresh", "lmt_ratio", "lmt_attack", "lmt_release", "lmt_gain" };
    const char* labels[]  = { "Thresh", "Ratio", "Attack", "Release", "Gain" };
    for (int i = 0; i < 5; ++i)
        b->knob (s, idsArr[i], labels[i], 17 + i * 39, 14);
    return b;
}

std::unique_ptr<juce::Component> makeOut (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    auto& s = p.getState();
    b->knob (s, "master_volume", "Volume", 0, 0);
    auto* proc = &p;
    b->add<LevelMeter> (41, 0, 12, 58, [proc] { return proc->getOutputLevel (0); });
    b->add<LevelMeter> (55, 0, 12, 58, [proc] { return proc->getOutputLevel (1); });
    b->add<IconToggle> (70, 0, 15, 15, IconToggle::Icon::up, "Meter: Eingang");
    b->add<IconToggle> (70, 14, 15, 15, IconToggle::Icon::down, "Meter: Ausgang");
    b->caption ("In", 86, 1, 20);
    b->caption ("Out", 86, 15, 24);
    b->toggle (s, "master_softsat", IconToggle::Icon::zeroOne, 70, 43);
    b->caption ("Warm", 86, 44, 30);

    b->knob (s, "out_bus2_volume", "Volume", 117, 0);
    b->add<LevelMeter> (158, 0, 12, 58, [proc] { return proc->getBus2Level (0); });
    b->add<LevelMeter> (172, 0, 12, 58, [proc] { return proc->getBus2Level (1); });
    return b;
}

namespace
{
    /** Bar position read-out under the Run button: 4 beat cells. */
    struct BeatCells final : juce::Component, juce::Timer
    {
        explicit BeatCells (TorquiseProcessor& pr) : proc (pr) { startTimerHz (30); }
        void timerCallback() override
        {
            const int st = proc.getTransport().getCurrentStep();
            if (st != step) { step = st; repaint(); }
        }
        void paint (juce::Graphics& g) override
        {
            const float cw = (float) getWidth() / 4.0f;
            for (int i = 0; i < 4; ++i)
            {
                const bool on = step >= 0 && (step / 4) % 4 == i;
                g.setColour (on ? (i == 0 ? hot : accent) : well);
                g.fillRect ((float) i * cw + 0.5f, 0.5f, cw - 1.5f, (float) getHeight() - 1.0f);
            }
        }
        TorquiseProcessor& proc;
        int step = -2;
    };
}

std::unique_ptr<juce::Component> makeSeq (TorquiseProcessor& p)
{
    auto b = std::make_unique<Box>();
    auto& s = p.getState();

    // Bpm: knob for coarse moves, drag field for exact tempo.
    b->add<LabelBar> (0, 0, 40, 15, "Bpm");
    auto& bpm = b->add<juce::Slider> (0, 14, 40, 30);
    bpm.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    bpm.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    bpm.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    struct Keeper : juce::Component { std::unique_ptr<APVTS::SliderAttachment> a; };
    b->add<Keeper> (0, 0, 0, 0).a = std::make_unique<APVTS::SliderAttachment> (s, "master_tempo", bpm);
    b->add<DragNumber> (0, 44, 40, 14, s, "master_tempo", 1);

    b->knob (s, "master_bar_length", "Steps", 39, 0);
    b->knob (s, "master_shuffle", "Shuffle", 78, 0);
    b->add<LabelBar> (117, 0, 40, 15, "Run");
    b->toggle (s, "master_run", IconToggle::Icon::play, 117, 14, 40).setSize (40, 30);
    b->add<BeatCells> (117, 44, 40, 14, p);
    b->toggle (s, "master_click", IconToggle::Icon::led, 158, 14, 17).setTooltip ("Click (Metronom)");
    b->caption ("Click", 158, 31, 40);
    return b;
}

std::unique_ptr<juce::Component> makeEfx (TorquiseProcessor& p, int index)
{
    struct Efx final : Box, APVTS::Listener
    {
        Efx (TorquiseProcessor& pr, int i) : proc (pr), idx (i)
        {
            auto& s = proc.getState();
            auto& type = add<ParamCombo> (145, 0, 79, 14);
            type.attach (s, ids::efx (idx, "type"));
            add<LevelMeter> (1, 14, 12, 58, [] { return 0.0f; });
            add<LevelMeter> (15, 14, 12, 58, [] { return 0.0f; });
            knob (s, ids::efx (idx, "send"), "Input", 28, 14);
            for (int k = 0; k < 4; ++k)
                knobs[(size_t) k] = &knob (s, ids::efx (idx, ("p" + juce::String (k + 1)).toRawUTF8()), "----", 67 + k * 39, 14);
            s.addParameterListener (ids::efx (idx, "type"), this);
            relabel (juce::roundToInt (s.getRawParameterValue (ids::efx (idx, "type"))->load()));
        }
        ~Efx() override { proc.getState().removeParameterListener (ids::efx (idx, "type"), this); }

        void parameterChanged (const juce::String&, float v) override
        {
            juce::Component::SafePointer<Efx> safe (this);
            juce::MessageManager::callAsync ([safe, v] { if (safe != nullptr) safe->relabel (juce::roundToInt (v)); });
        }

        void relabel (int t)
        {
            const auto labels = effectParamLabels (t);
            for (int k = 0; k < 4; ++k)
                knobs[(size_t) k]->bind (ids::efx (idx, ("p" + juce::String (k + 1)).toRawUTF8()), labels[k]);
        }

        TorquiseProcessor& proc;
        int idx;
        std::array<ParamKnob*, 4> knobs {};
    };
    return std::make_unique<Efx> (p, index);
}

std::unique_ptr<juce::Component> makeXfd (TorquiseProcessor& p)
{
    struct Xfd final : Box
    {
        explicit Xfd (TorquiseProcessor& pr)
        {
            auto& s = pr.getState();
            auto& slider = add<juce::Slider> (16, 0, 140, 20);
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setDoubleClickReturnValue (true, 64.0);
            attachment = std::make_unique<APVTS::SliderAttachment> (s, "xfd_pos", slider);
            auto* sl = &slider;
            add<IconToggle> (0, 2, 15, 15, IconToggle::Icon::left, "Ganz auf LOP3").onClick  = [sl] { sl->setValue (0.0); };
            add<IconToggle> (157, 2, 15, 15, IconToggle::Icon::right, "Ganz auf LOP4").onClick = [sl] { sl->setValue (127.0); };
            caption ("| LOP3", 16, 22, 40);
            caption ("|", 84, 22, 8);
            caption ("LOP4 |", 116, 22, 40, juce::Justification::centredRight);
        }
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };
    return std::make_unique<Xfd> (p);
}

std::unique_ptr<juce::Component> makeHeader (TorquiseProcessor& p)
{
    struct Header final : Box, juce::Timer
    {
        explicit Header (TorquiseProcessor& pr) : proc (pr)
        {
            auto& s = pr.getState();
            logo = juce::Drawable::createFromImageData (BinaryData::torquise_wordmark_plain_svg,
                                                        BinaryData::torquise_wordmark_plain_svgSize);
            caption ("Autofade Time", 560, 7, 82, juce::Justification::centredRight);
            add<DragNumber> (644, 6, 28, 14, s, "autofade_time", 0, true);
            caption ("REC Status", 680, 7, 56, juce::Justification::centredRight);
            recLed = &add<IconToggle> (738, 5, 17, 17, IconToggle::Icon::led, "Eine Spur nimmt auf");
            recLed->setInterceptsMouseClicks (false, false);
            caption ("LiveREC Status", 760, 7, 78, juce::Justification::centredRight);
            add<IconToggle> (840, 5, 17, 17, IconToggle::Icon::led, "LiveREC");
            caption ("CPU Status", 862, 7, 60, juce::Justification::centredRight);
            startTimerHz (10);
        }

        void timerCallback() override
        {
            recLed->setToggleState (proc.isAnyTrackRecording(), juce::dontSendNotification);
            const auto t = proc.getLockTarget();
            juce::String lockText;
            if (t.part == 1) lockText = "P-LOCK  RCY  Step " + juce::String (t.step + 1) + TQ ("  –  Regler drehen · Esc beendet");
            if (t.part == 2) lockText = "P-LOCK  ETR " + etrRowName (t.row) + "  Step " + juce::String (t.step + 1) + TQ ("  –  Regler drehen · Esc beendet");
            if (lockText != lockBanner) { lockBanner = lockText; repaint (190, 0, 370, 26); }
            const float load = proc.getCpuLoad();
            if (std::abs (load - cpu) > 0.002f) { cpu = load; repaint (920, 0, 94, 26); }
        }

        void paint (juce::Graphics& g) override
        {
            if (logo != nullptr)
            {
                const auto area = juce::Rectangle<float> (8.0f, 6.5f, 92.0f, 12.0f);
                g.setColour (accent.withAlpha (0.15f));
                logo->drawWithin (g, area.translated (0.0f, 0.6f), juce::RectanglePlacement::xLeft, 1.0f);
                logo->drawWithin (g, area, juce::RectanglePlacement::xLeft, 1.0f);
            }
            g.setColour (accent.withAlpha (0.6f));
            g.setFont (font (10.0f));
            g.drawText ("version " JucePlugin_VersionString, 106, 6, 80, 14, juce::Justification::centredLeft);
            if (lockBanner.isNotEmpty())
            {
                const auto area = juce::Rectangle<float> (192.0f, 5.0f, 366.0f, 16.0f);
                g.setColour (record.withAlpha (0.25f));
                g.fillRoundedRectangle (area, 3.0f);
                g.setColour (record);
                g.drawRoundedRectangle (area, 3.0f, 1.0f);
                g.setColour (hot);
                g.setFont (font (10.0f, true));
                g.drawText (lockBanner, area.toNearestInt(), juce::Justification::centred);
            }

            // CPU bar + number
            const auto bar = juce::Rectangle<float> (925.0f, 6.0f, 60.0f, 14.0f);
            g.setColour (well);
            g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (cpu > 0.8f ? record : accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, cpu)).reduced (1.0f), 1.0f);
            g.setColour (accent);
            g.setFont (font (10.0f, true));
            g.drawText (juce::String (juce::roundToInt (cpu * 100.0f)), 988, 6, 24, 14, juce::Justification::centredLeft);
        }

        TorquiseProcessor& proc;
        std::unique_ptr<juce::Drawable> logo;
        IconToggle* recLed = nullptr;
        juce::String lockBanner;
        float cpu = -1.0f;
    };
    return std::make_unique<Header> (p);
}

} // namespace torquise
