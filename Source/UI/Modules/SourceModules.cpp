#include "ModuleHelpers.h"

namespace torquise
{
using namespace theme;

using namespace helpers;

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
ChannelStrip::ChannelStrip (TorquiseProcessor& p, const juce::String& prefix, LevelFn inLevel, LevelFn outLevel, LevelFn fadeLevel)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;

    place<LabelBar> (*this, parts, 0, 0, 40, 15, "Run");
    toggle (*this, parts, s, prefix + "_sw", I::play, 0, 14, 40).setSize (40, 30);
    place<FadeBar> (*this, parts, 0, 44, 40, 14, fadeLevel);
    knob (*this, parts, s, prefix + "_distort", "Distort", 39, 0);
    knob (*this, parts, s, prefix + "_volume", "Volume", 78, 0);

    auto showInput = std::make_shared<bool> (false);
    place<LevelMeter> (*this, parts, 117, 0, 15, 58, [showInput, inLevel, outLevel]
    {
        const auto& f = *showInput ? inLevel : outLevel;
        return f ? f() : 0.0f;
    });

    caption (*this, parts, "In",   132, 1, 23, juce::Justification::centredRight);
    caption (*this, parts, "Out",  132, 15, 23, juce::Justification::centredRight);
    caption (*this, parts, "Hpf",  132, 29, 23, juce::Justification::centredRight);
    caption (*this, parts, "Solo", 132, 43, 23, juce::Justification::centredRight);
    auto& inBtn  = place<IconToggle> (*this, parts, 155, 0, 15, 15, I::up, "Meter zeigt Eingang (vor dem Kanalzug)");
    auto& outBtn = place<IconToggle> (*this, parts, 155, 14, 15, 15, I::down, "Meter zeigt Ausgang");
    inBtn.setRadioGroupId (77);
    outBtn.setRadioGroupId (77);
    outBtn.setToggleState (true, juce::dontSendNotification);
    inBtn.onClick  = [showInput] { *showInput = true; };
    outBtn.onClick = [showInput] { *showInput = false; };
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
LopModule::LopModule (TorquiseProcessor& p, int i) : proc (p), index (i)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;
    const auto prefix = "lop" + juce::String (i);
    auto& track = p.getLop (i - 1);
    auto* procPtr = &p;
    const int slot = i - 1;

    // ---- mode radio --------------------------------------------------------------
    const juce::StringArray modes { "Normal", "Grain", "Drill", "Ext In" };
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

    // ---- folder menus + file name ------------------------------------------------
    const int x0 = 173;
    for (int k = 0; k < 2; ++k)
    {
        auto& box = place<juce::ComboBox> (*this, parts, x0 + k * 63, 2, 62, 14);
        folders[(size_t) k] = &box;
        box.onChange = [this, k, procPtr, slot]
        {
            auto* b = folders[(size_t) k];
            const int id = b->getSelectedId();
            if (id == 0) return;
            const auto folder = k == 0 ? SampleLibrary::audio1 : SampleLibrary::audio2;
            auto& lib = procPtr->getLibrary();
            if (id == 10000)
            {
                chooser = std::make_unique<juce::FileChooser> (TQ ("Sample-Ordner wählen"), lib.getFolder (folder));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [this, folder, procPtr] (const juce::FileChooser& fc)
                                      {
                                          if (fc.getResult().isDirectory())
                                              procPtr->getLibrary().setFolder (folder, fc.getResult());
                                          refreshMenus();
                                      });
            }
            else if (id == 10001)
                lib.getFolder (folder).revealToUser();
            else
            {
                auto files = k == 0 ? lib.listFiles (SampleLibrary::audio1)
                                    : lib.listFiles (SampleLibrary::audio2);
                if (k == 1) files.addArray (lib.listFiles (SampleLibrary::liveRec));
                if (juce::isPositiveAndBelow (id - 1, files.size()))
                    procPtr->loadLopFile (slot, files[id - 1]);
            }
            b->setSelectedId (0, juce::dontSendNotification);
        };
    }
    refreshMenus();

    fileName = &place<Caption> (*this, parts, x0 + 128, 1, 100, 15, "> Empty", juce::Justification::centredLeft, true);

    // ---- live recording -------------------------------------------------------------
    auto& rec = toggle (*this, parts, s, prefix + "_rec", I::rec, x0 + 231, 1);
    rec.setTooltip (TQ ("Live-Aufnahme: startet auf der nächsten Eins, Länge = Bars. Rechtsklick: Quelle, Overdub-Feedback"));
    rec.addMouseListener (this, false);
    recButton = &rec;
    auto& dub = toggle (*this, parts, s, prefix + "_dub", I::letter, x0 + 247, 1);
    dub.setGlyph ("D");
    dub.setTooltip (TQ ("Overdub: Rec schichtet über den laufenden Loop"));
    auto& sync = place<ParamCombo> (*this, parts, x0 + 264, 2, 56, 14);
    sync.attach (s, prefix + "_sync");
    sync.setTooltip (TQ ("Pitch: Tempo folgt per Tonhöhe (Original) · Stretch: Tonhöhe bleibt (WSOLA)"));

    caption (*this, parts, "Bars", x0 + 321, 3, 26);
    place<ParamCombo> (*this, parts, x0 + 347, 2, 40, 14).attach (s, prefix + "_bars");

    // ---- waveform -------------------------------------------------------------------
    auto& wave = place<WaveformView> (*this, parts, x0, 16, 386, 43);
    WaveformView::Source src;
    src.sample      = [&track] { return track.getSlot().peek(); };
    src.playhead    = [&track] { return track.getPlayhead(); };
    src.recState    = [&track] { return track.getRecState(); };
    src.recProgress = [&track] { return track.getRecordProgress(); };
    src.region      = [&track, &s, prefix]
    {
        const int block = juce::roundToInt (s.getRawParameterValue (prefix + "_block")->load());
        if (block >= 5) return juce::Range<float> (0.0f, 1.0f);
        const float frac = 1.0f / (float) (1 << block);
        float start = track.getRegionStart();
        if (s.getRawParameterValue (prefix + "_grid")->load() > 0.5f)
            start = std::round (start / frac) * frac;
        start = juce::jlimit (0.0f, 1.0f - frac, start);
        return juce::Range<float> (start, start + frac);
    };
    wave.setSource (src);
    wave.onFileDropped = [procPtr, slot] (const juce::File& f) { procPtr->loadLopFile (slot, f); };
    wave.onPositionClicked = [&track, &s, prefix] (float x)
    {
        const int block = juce::roundToInt (s.getRawParameterValue (prefix + "_block")->load());
        const float frac = block >= 5 ? 0.25f : 1.0f / (float) (1 << block);
        float start = x - frac * 0.5f;                       // click centres the region
        if (s.getRawParameterValue (prefix + "_grid")->load() > 0.5f)
            start = std::floor (x / frac) * frac;            // grid: the cell under the mouse
        track.setRegionStart (juce::jlimit (0.0f, 1.0f - frac, start));
    };

    place<SegmentButtons> (*this, parts, x0, 59, 6 * 39, 15, blockNames()).attach (s, prefix + "_block");
    toggle (*this, parts, s, prefix + "_grid", I::zeroOne, x0 + 234, 59);
    caption (*this, parts, "Grid", x0 + 250, 60, 26);

    auto& freeze = toggle (*this, parts, s, prefix + "_freeze", I::letter, x0 + 276, 59);
    freeze.setGlyph ("F");
    freeze.setTooltip (TQ ("Freeze: hält den aktuellen Klang spektral fest"));
    auto& follow = place<ParamCombo> (*this, parts, x0 + 292, 59, 54, 14);
    follow.attach (s, prefix + "_follow");
    follow.setTooltip (TQ ("Follow Action: nach n Zyklen nächster Loop (Rechtsklick: Anzahl)"));
    follow.addMouseListener (this, false);
    followBox = &follow;

    auto& empty = place<SegmentButtons> (*this, parts, x0 + 347, 59, 39, 15, juce::StringArray { "Empty" });
    empty.onClick = [procPtr, slot] (int) { procPtr->clearLop (slot); };

    place<ChannelStrip> (*this, parts, 559, 16, ChannelStrip::width, ChannelStrip::height, p, prefix,
                         [&track] { return track.getInputLevel(); },
                         [&track] { return track.getOutputLevel(); },
                         [&track] { return track.getFadeLevel(); });

    s.addParameterListener (prefix + "_mode", this);
    applyMode (juce::roundToInt (s.getRawParameterValue (prefix + "_mode")->load()));
    startTimerHz (10);
}

LopModule::~LopModule() { proc.getState().removeParameterListener (ids::lop (index, "mode"), this); }

void LopModule::refreshMenus()
{
    auto& lib = proc.getLibrary();
    fillFolderMenu (*folders[0], lib.listFiles (SampleLibrary::audio1), "Folder1");
    auto f2 = lib.listFiles (SampleLibrary::audio2);
    f2.addArray (lib.listFiles (SampleLibrary::liveRec));   // LiveREC recordings appear in Folder2
    fillFolderMenu (*folders[1], f2, "Folder2");
}

void LopModule::timerCallback()
{
    const auto* sample = proc.getLop (index - 1).getSlot().peek();
    const auto name = sample != nullptr ? proc.getLopName (index - 1) : juce::String();
    const auto shown = sample == nullptr ? juce::String ("> Empty")
                                         : "> " + (name.isNotEmpty() ? name : sample->name);
    if (shown != lastName)
    {
        lastName = shown;
        fileName->setText (shown);
        refreshMenus();   // new recordings show up in Folder2
    }
}

void LopModule::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    auto& s = proc.getState();
    const auto prefix = "lop" + juce::String (index);
    auto setChoice = [&s] (const juce::String& id, int v)
    {
        if (auto* prm = s.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
    };

    if (e.eventComponent == recButton)
    {
        juce::PopupMenu m;
        const int src = juce::roundToInt (s.getRawParameterValue (prefix + "_recsrc")->load());
        const float fb = s.getRawParameterValue (prefix + "_dubfb")->load();
        m.addSectionHeader ("Aufnahmequelle");
        m.addItem (1, "Eingang", true, src == 0);
        m.addItem (2, "Mix (Resampling)", true, src == 1);
        m.addItem (3, "Bus2", true, src == 2);
        m.addSectionHeader ("Overdub-Feedback");
        const int fbValues[] = { 127, 115, 95, 64 };
        const char* fbNames[] = { "100 % (nichts geht verloren)", "90 %", "75 %", "50 %" };
        for (int k = 0; k < 4; ++k)
            m.addItem (10 + k, fbNames[k], true, std::abs (fb - (float) fbValues[k]) < 1.0f);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (recButton),
                         [this, prefix, setChoice] (int r)
                         {
                             auto& st = proc.getState();
                             const int fbValues2[] = { 127, 115, 95, 64 };
                             if (r >= 1 && r <= 3) setChoice (prefix + "_recsrc", r - 1);
                             if (r >= 10 && r <= 13)
                                 if (auto* prm = st.getParameter (prefix + "_dubfb"))
                                     prm->setValueNotifyingHost (prm->convertTo0to1 ((float) fbValues2[r - 10]));
                         });
    }
    else if (e.eventComponent == followBox)
    {
        juce::PopupMenu m;
        const int cur = juce::roundToInt (s.getRawParameterValue (prefix + "_follow_count")->load());
        m.addSectionHeader (TQ ("Follow nach … Zyklen"));
        const char* counts[] = { "1", "2", "4", "8", "16" };
        for (int k = 0; k < 5; ++k)
            m.addItem (k + 1, counts[k], true, k == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (followBox),
                         [prefix, setChoice] (int r) { if (r > 0) setChoice (prefix + "_follow_count", r - 1); });
    }
}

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

    int seen = 0;
    for (auto* c : parts)
        if (auto* t = dynamic_cast<IconToggle*> (c))
            if (t->getRadioGroupId() == 1000 + index)
                t->setToggleState (seen++ == mode, juce::dontSendNotification);
}

} // namespace torquise
