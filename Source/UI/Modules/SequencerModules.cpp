#include "ModuleHelpers.h"

namespace torquise
{
using namespace theme;
using namespace helpers;

// ===========================================================================
// step menu

void showStepMenu (juce::Component* target, StepAttributes& a, bool hasLocks,
                   std::function<void()> editLocks, std::function<void()> clearLocks, std::function<void()> changed)
{
    juce::PopupMenu prob, cond, ratchet, vel, m;
    const float probs[] = { 1.0f, 0.87f, 0.75f, 0.5f, 0.33f, 0.25f, 0.12f };
    for (int k = 0; k < 7; ++k)
        prob.addItem (100 + k, juce::String (juce::roundToInt (probs[k] * 100)) + " %", true, std::abs (a.probability.load() - probs[k]) < 0.01f);
    for (int k = 0; k < conditionNames().size(); ++k)
        cond.addItem (200 + k, conditionNames()[k], true, a.condition.load() == k);
    for (int k = 1; k <= 8; ++k)
        ratchet.addItem (300 + k, k == 1 ? juce::String ("aus") : juce::String (k) + TQ ("×"), true, a.ratchet.load() == k);
    const int vels[] = { 127, 110, 100, 80, 60, 40 };
    for (int k = 0; k < 6; ++k)
        vel.addItem (400 + k, juce::String (vels[k]), true, a.velocity.load() == vels[k]);

    m.addSubMenu ("Wahrscheinlichkeit", prob);
    m.addSubMenu ("Bedingung", cond);
    m.addSubMenu ("Ratchet", ratchet);
    m.addSubMenu ("Velocity", vel);
    m.addSeparator();
    m.addItem (1, "Parameter-Locks bearbeiten (Alt-Klick)");
    m.addItem (2, TQ ("Parameter-Locks löschen"), hasLocks);
    m.addItem (3, TQ ("Step-Eigenschaften zurücksetzen"), ! a.isDefault());

    auto* attrs = &a;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withMousePosition(),
                     [attrs, probs, vels, editLocks, clearLocks, changed] (int r)
                     {
                         if (r >= 100 && r < 107)      attrs->probability = probs[r - 100];
                         else if (r >= 200 && r < 300) attrs->condition = r - 200;
                         else if (r >= 301 && r <= 308) attrs->ratchet = r - 300;
                         else if (r >= 400 && r < 406) attrs->velocity = vels[r - 400];
                         else if (r == 1 && editLocks)  editLocks();
                         else if (r == 2 && clearLocks) clearLocks();
                         else if (r == 3)               attrs->reset();
                         if (r != 0 && changed) changed();
                     });
}

namespace
{
    /** Draws the per-step attribute marks used by RCY and ETR cells. */
    void paintStepMarks (juce::Graphics& g, juce::Rectangle<float> cell, const StepAttributes& a, bool locked)
    {
        if (a.condition.load() != 0)
        {
            juce::Path tri;
            tri.addTriangle (cell.getRight() - 4.0f, cell.getY(), cell.getRight(), cell.getY(), cell.getRight(), cell.getY() + 4.0f);
            g.setColour (warn);
            g.fillPath (tri);
        }
        if (a.ratchet.load() > 1)
        {
            g.setColour (ink.withAlpha (0.8f));
            const int n = a.ratchet.load();
            for (int k = 0; k < n; ++k)
                g.fillRect (cell.getX() + 1.0f + (float) k * (cell.getWidth() - 2.0f) / (float) n, cell.getBottom() - 2.5f, 1.0f, 2.0f);
        }
        if (locked)
        {
            g.setColour (record);
            g.fillEllipse (cell.getX() + 1.0f, cell.getY() + 1.0f, 3.5f, 3.5f);
        }
    }

    /** Small integer field (Euclid pulses / rotation). */
    struct IntDrag final : juce::Component, juce::SettableTooltipClient
    {
        IntDrag (int v, int lo, int hi, juce::String tip) : value (v), minV (lo), maxV (hi)
        {
            setTooltip (tip);
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (well);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 1.5f);
            g.setColour (teal);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 1.5f, 1.0f);
            g.setColour (accent);
            g.setFont (font (10.0f, true));
            g.drawText (juce::String (value), getLocalBounds(), juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent&) override { start = value; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            value = juce::jlimit (minV, maxV, start - e.getDistanceFromDragStartY() / 6);
            repaint();
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            value = juce::jlimit (minV, maxV, value + (w.deltaY > 0 ? 1 : -1));
            repaint();
        }
        int value, minV, maxV, start = 0;
    };
}

// ===========================================================================
// memory slots

MemorySlots::MemorySlots (PatternStore& s, PatternStore::Part p) : store (s), part (p)
{
    function.addItemList ({ "Store", "Undo", "Copy", "Paste" }, 1);
    function.setTextWhenNothingSelected ("Function");
    function.setTooltip (TQ ("Store: Pattern in den gewählten Speicher · Undo · Copy/Paste. Shift-Klick auf einen Speicher = Store"));
    function.onChange = [this]
    {
        const int id = function.getSelectedId();
        function.setSelectedId (0, juce::dontSendNotification);
        bool changed = false;
        switch (id)
        {
            case 1: store.storeMemory (part, selected); break;
            case 2: changed = store.undo (part); break;
            case 3: store.copyToClipboard (part); break;
            case 4: changed = store.pasteFromClipboard (part); break;
            default: break;
        }
        if (changed && onPatternChanged) onPatternChanged();
        repaint();
    };
    addAndMakeVisible (function);
    startTimerHz (4);
}

void MemorySlots::resized() { function.setBounds (getWidth() - 79, 0, 79, 14); }

void MemorySlots::paint (juce::Graphics& g)
{
    const int cw = 12;
    for (int i = 0; i < PatternStore::numMemories; ++i)
    {
        const auto r = juce::Rectangle<float> ((float) (i * cw), 0.0f, (float) cw - 1.0f, 13.0f);
        const bool filled = store.hasMemory (part, i);
        g.setColour (filled ? mid : well);
        g.fillRect (r);
        g.setColour (i == selected ? hot : teal);
        g.drawRect (r, i == selected ? 1.5f : 1.0f);
        g.setColour (i == selected ? accent : accent.withAlpha (0.7f));
        g.setFont (font (9.5f, i == selected));
        g.drawText (juce::String (i), (int) r.getX(), 15, cw, 12, juce::Justification::centred);
    }
}

void MemorySlots::mouseDown (const juce::MouseEvent& e)
{
    const int i = e.x / 12;
    if (! juce::isPositiveAndBelow (i, PatternStore::numMemories) || e.y > 14)
        return;
    selected = i;
    if (e.mods.isShiftDown())
        store.storeMemory (part, i);
    else if (store.recallMemory (part, i) && onPatternChanged)
        onPatternChanged();
    repaint();
}

// ===========================================================================
// RCY

class RcyModule::Lanes final : public juce::Component
{
public:
    explicit Lanes (TorquiseProcessor& p) : proc (p), patterns (p.getPatterns()) {}
    void setStep (int s) { if (s != current) { current = s; repaint(); } }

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
        const auto lock = proc.getLockTarget();
        const int lockStep = lock.part == 1 ? lock.step : -1;

        for (int s = 0; s < PatternStore::rcySteps; ++s)
        {
            const auto r = juce::Rectangle<float> ((float) s * sw + 1.0f, 3.0f, sw - 2.0f, 5.0f);
            g.setColour (s == current ? hot : (s % 4 == 0 ? teal.brighter (0.2f) : teal.withAlpha (0.6f)));
            g.fillRoundedRectangle (r, 1.0f);
        }
        if (lockStep >= 0)
        {
            g.setColour (record.withAlpha (0.18f));
            g.fillRect ((float) lockStep * sw, 10.0f, sw, (float) getHeight() - 10.0f);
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
                auto& attr = patterns.rcyAttr (s);
                const float alpha = 0.35f + 0.65f * attr.probability.load();
                if (l.isToggle)
                {
                    g.setColour ((v > 0.5f ? (now ? hot : accent) : teal.withAlpha (0.35f)).withMultipliedAlpha (v > 0.5f ? alpha : 1.0f));
                    g.fillRect (cell.reduced (1.0f, 1.5f));
                    if (l.lane == PatternStore::step)
                        paintStepMarks (g, cell.reduced (1.0f, 1.5f), attr, patterns.rcyHasLocks (s));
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
        const int s = stepAt (e.x);
        if (e.mods.isPopupMenu())
        {
            auto* pr = &proc;
            juce::Component::SafePointer<Lanes> safe (this);
            showStepMenu (this, patterns.rcyAttr (s), patterns.rcyHasLocks (s),
                          [pr, s] { pr->beginLockEdit (1, 0, s); },
                          [this, s] { patterns.clearRcyLocks (s); },
                          [safe] { if (safe != nullptr) safe->repaint(); });
            return;
        }
        if (e.mods.isAltDown())
        {
            const auto t = proc.getLockTarget();
            if (t.part == 1 && t.step == s) proc.endLockEdit();
            else                            proc.beginLockEdit (1, 0, s);
            repaint();
            return;
        }
        activeLane = -1;
        for (int i = 0; i < (int) lanes.size(); ++i)
            if (e.y >= lanes[(size_t) i].y && e.y < lanes[(size_t) i].y + lanes[(size_t) i].h)
                activeLane = i;
        if (activeLane >= 0 && lanes[(size_t) activeLane].isToggle)
            paintValue = patterns.getRcy (lanes[(size_t) activeLane].lane, s) > 0.5f ? 0.0f : 1.0f;
        edit (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && ! e.mods.isAltDown()) edit (e); }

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
            if (l.lane == PatternStore::slice)
                v = std::round (v * (PatternStore::rcySlices - 1)) / (float) (PatternStore::rcySlices - 1);
            if (l.lane == PatternStore::pitch && ! e.mods.isShiftDown())
                v = std::round (v * 24.0f) / 24.0f;   // semitone grid (Shift = free)
            if (l.lane == PatternStore::roll)
                v = std::round (v * 7.0f) / 7.0f;     // 0..7 extra hits
        }
        patterns.setRcy (l.lane, s, v);
        repaint();
    }

    TorquiseProcessor& proc;
    PatternStore& patterns;
    int current = -1, activeLane = -1;
    float paintValue = 1.0f;
};

RcyModule::RcyModule (TorquiseProcessor& p) : proc (p)
{
    auto& s = p.getState();
    auto* procPtr = &p;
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

    // ---- sample block --------------------------------------------------------------
    const int x0 = 174;
    for (int k = 0; k < 2; ++k)
    {
        auto& box = place<juce::ComboBox> (*this, parts, x0 + k * 63, 2, 62, 14);
        folders[(size_t) k] = &box;
        box.onChange = [this, k, procPtr]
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
                                          if (fc.getResult().isDirectory()) procPtr->getLibrary().setFolder (folder, fc.getResult());
                                          refreshMenus();
                                      });
            }
            else if (id == 10001)
                lib.getFolder (folder).revealToUser();
            else
            {
                auto files = lib.listFiles (folder);
                if (k == 1) files.addArray (lib.listFiles (SampleLibrary::liveRec));
                if (juce::isPositiveAndBelow (id - 1, files.size()))
                    procPtr->loadRcyFile (files[id - 1]);
            }
            b->setSelectedId (0, juce::dontSendNotification);
        };
    }
    refreshMenus();
    fileName = &place<Caption> (*this, parts, x0 + 128, 1, 190, 15, "> Empty", juce::Justification::centredLeft, true);
    caption (*this, parts, "Bars", x0 + 321, 3, 26);
    place<ParamCombo> (*this, parts, x0 + 347, 2, 40, 14).attach (s, "rcy1_bars");

    auto& wave = place<WaveformView> (*this, parts, x0, 16, 386, 43);
    auto& rcy = p.getRcy();
    WaveformView::Source src;
    src.sample   = [&rcy] { return rcy.getSlot().peek(); };
    src.playhead = [&rcy] { return rcy.getPlayhead(); };
    src.region   = [procPtr, &s]
    {
        const int block = juce::roundToInt (s.getRawParameterValue ("rcy1_block")->load());
        const float frac = block >= 5 ? 0.25f : 1.0f / (float) (1 << block);
        const float start = juce::jlimit (0.0f, 1.0f - frac, procPtr->getRcyRegionStart());
        return juce::Range<float> (start, start + frac);
    };
    src.markers  = [&rcy]
    {
        juce::Array<float> m;
        const auto* smp = rcy.getSlot().peek();
        if (smp == nullptr || smp->length() == 0) return m;
        const auto pts = rcy.getSlices();
        for (int k = 0; k < SliceDetector::numSlices; ++k)
            m.add ((float) pts[(size_t) k] / (float) smp->length());
        return m;
    };
    wave.setSource (src);
    wave.onFileDropped = [procPtr] (const juce::File& f) { procPtr->loadRcyFile (f); };
    wave.onPositionClicked = [procPtr, &s] (float x)
    {
        const int block = juce::roundToInt (s.getRawParameterValue ("rcy1_block")->load());
        const float frac = block >= 5 ? 0.25f : 1.0f / (float) (1 << block);
        procPtr->setRcyRegionStart (juce::jlimit (0.0f, 1.0f - frac, std::floor (x / frac) * frac));
    };

    place<SegmentButtons> (*this, parts, x0, 59, 6 * 39, 15, blockNames()).attach (s, "rcy1_block");
    toggle (*this, parts, s, "rcy1_grid", I::zeroOne, x0 + 234, 59);
    caption (*this, parts, "Grid", x0 + 250, 60, 30);
    auto& empty = place<SegmentButtons> (*this, parts, x0 + 347, 59, 39, 15, juce::StringArray { "Empty" });
    empty.onClick = [procPtr] (int) { procPtr->clearRcy(); };

    place<ChannelStrip> (*this, parts, 560, 16, ChannelStrip::width, ChannelStrip::height, p, "rcy1",
                         [&rcy] { return rcy.strip.inLevel.load(); },
                         [&rcy] { return rcy.strip.outLevel.load(); },
                         [&rcy] { return rcy.strip.fadeLevel.load(); });

    // ---- step lanes -----------------------------------------------------------------
    lanes = &place<Lanes> (*this, parts, 174, 77, 387, 192, p);
    const char* laneNames[] = { "Step -", "Slice -", "Pitch -", "Filter -", "Roll -", "Reverse -" };
    const int laneCaptionY[] = { 89, 115, 172, 218, 238, 255 };
    for (int i = 0; i < 6; ++i)
        caption (*this, parts, laneNames[i], 110, laneCaptionY[i], 62, juce::Justification::centredRight);

    const char* sideNames[] = { "- Step", "- Slice", "- Pitch", "- Filter", "- Roll", "- Reverse" };
    for (int i = 0; i < 6; ++i)
    {
        auto& rr = place<SegmentButtons> (*this, parts, 599, 103 + i * 13, 78, 13, juce::StringArray { "Random", "Reset" });
        rr.onClick = [this, i, &s] (int which)
        {
            auto& pat = proc.getPatterns();
            pat.pushUndo (PatternStore::Part::rcy);
            juce::Random rnd;
            if (which == 0)
                pat.randomiseRcyLane (i, rnd, s.getRawParameterValue ("rcy1_random_halfrange")->load() > 0.5f,
                                      s.getRawParameterValue ("rcy1_random_octave")->load() > 0.5f);
            else
                pat.resetRcyLane (i);
            lanes->repaint();
        };
        caption (*this, parts, sideNames[i], 679, 103 + i * 13, 70);
    }

    caption (*this, parts, "Random pitch option", 597, 187, 120);
    toggle (*this, parts, s, "rcy1_random_halfrange", I::zeroOne, 599, 203);
    caption (*this, parts, "Half range", 616, 204, 70);
    toggle (*this, parts, s, "rcy1_random_octave", I::zeroOne, 599, 219);
    caption (*this, parts, "Only octaves", 616, 220, 70);

    caption (*this, parts, "Slices", 690, 187, 60);
    auto& mode = place<ParamCombo> (*this, parts, 690, 203, 66, 14);
    mode.attach (s, "rcy1_slicemode");
    mode.setTooltip (TQ ("Grid 16: gleiche Teile · Auto: Transienten-Erkennung, Schnitte auf Nulldurchgängen"));
    place<DragNumber> (*this, parts, 690, 219, 40, 14, s, "rcy1_sens", 0, true);
    caption (*this, parts, "Sens", 732, 220, 30);

    auto& mem = place<MemorySlots> (*this, parts, 562, 240, 212, 28, p.getPatterns(), PatternStore::Part::rcy);
    mem.onPatternChanged = [this] { lanes->repaint(); };
    startTimerHz (30);
}

void RcyModule::refreshMenus()
{
    auto& lib = proc.getLibrary();
    fillFolderMenu (*folders[0], lib.listFiles (SampleLibrary::audio1), "Folder1");
    auto f2 = lib.listFiles (SampleLibrary::audio2);
    f2.addArray (lib.listFiles (SampleLibrary::liveRec));
    fillFolderMenu (*folders[1], f2, "Folder2");
}

void RcyModule::paint (juce::Graphics& g)
{
    g.setColour (teal.withAlpha (0.35f));
    g.fillRect (174, 76, 387, 1);
}

void RcyModule::timerCallback()
{
    const int st = proc.getRcy().getCurrentStep();
    lanes->setStep (proc.getTransport().getCurrentStep() < 0 ? -1 : st);
    if (proc.getLockTarget().part == 1 || juce::Time::getApproximateMillisecondCounter() % 500 < 40)
        lanes->repaint();

    const auto f = proc.getRcyFile();
    const auto shown = proc.getRcy().getSlot().peek() == nullptr ? juce::String ("> Empty") : "> " + f.getFileNameWithoutExtension();
    if (shown != lastName)
    {
        lastName = shown;
        fileName->setText (shown);
    }
}

// ===========================================================================
// ETR

class EtrModule::Grid final : public juce::Component
{
public:
    explicit Grid (TorquiseProcessor& p) : proc (p), patterns (p.getPatterns()) {}
    void setStep (int s) { if (s != current) { current = s; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        const float cw = (float) getWidth() / PatternStore::etrSteps;
        const auto lock = proc.getLockTarget();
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
                auto& attr = patterns.etrAttr (v, s);
                auto c = on ? (s == current ? hot : (v == PatternStore::ac ? warn : accent))
                            : (s % 4 == 0 ? teal.withAlpha (0.55f) : teal.withAlpha (0.35f));
                if (on) c = c.withMultipliedAlpha (0.35f + 0.65f * attr.probability.load());
                g.setColour (c);
                g.fillRect (r);
                if (on) paintStepMarks (g, r, attr, patterns.etrHasLocks (v, s));
                if (lock.part == 2 && lock.row == v && lock.step == s)
                {
                    g.setColour (record);
                    g.drawRect (r.expanded (0.5f), 1.5f);
                }
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto cell = cellAt (e.getPosition());
        if (cell.x < 0) return;
        if (e.mods.isPopupMenu())
        {
            if (cell.y == PatternStore::ac) return;
            auto* pr = &proc;
            juce::Component::SafePointer<Grid> safe (this);
            const int row = cell.y, step = cell.x;
            showStepMenu (this, patterns.etrAttr (row, step), patterns.etrHasLocks (row, step),
                          [pr, row, step] { pr->beginLockEdit (2, row, step); },
                          [this, row, step] { patterns.clearEtrLocks (row, step); },
                          [safe] { if (safe != nullptr) safe->repaint(); });
            return;
        }
        if (e.mods.isAltDown() && cell.y != PatternStore::ac)
        {
            const auto t = proc.getLockTarget();
            if (t.part == 2 && t.row == cell.y && t.step == cell.x) proc.endLockEdit();
            else                                                    proc.beginLockEdit (2, cell.y, cell.x);
            repaint();
            return;
        }
        paintOn = ! patterns.getEtr (cell.y, cell.x);
        patterns.setEtr (cell.y, cell.x, paintOn);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.mods.isAltDown()) return;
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

    TorquiseProcessor& proc;
    PatternStore& patterns;
    int current = -1;
    bool paintOn = true;
};

EtrModule::EtrModule (TorquiseProcessor& p) : proc (p)
{
    auto& s = p.getState();
    auto& tools = place<SegmentButtons> (*this, parts, 93, 0, 60, 15, juce::StringArray { "Rnd", "Rst" }, 30);
    tools.onClick = [this] (int which)
    {
        auto& pat = proc.getPatterns();
        pat.pushUndo (PatternStore::Part::etr);
        juce::Random rnd;
        for (int v = 0; v < PatternStore::numEtrVoices; ++v)
        {
            if (which == 0) pat.randomiseEtrVoice (v, rnd);
            if (which == 1) pat.resetEtrVoice (v);
        }
        grid->repaint();
    };
    auto& fill = toggle (*this, parts, s, "master_fill", IconToggle::Icon::letter, 153, 0, 15);
    fill.setSize (30, 15);
    fill.setGlyph ("Fill");
    fill.setTooltip (TQ ("Fill: aktiviert Steps mit Bedingung „Fill“, deaktiviert „!Fill“"));
    auto& edit = place<SegmentButtons> (*this, parts, 183, 0, 30, 15, juce::StringArray { "Edit" }, 30);
    edit.onClick = [this] (int) { if (onEditVoices) onEditVoices(); };

    grid = &place<Grid> (*this, parts, 18, 14, 194, 111, p);
    for (int v = 0; v < 8; ++v)
        caption (*this, parts, etrRowName (v), 0, 27 + (int) ((float) v * 12.25f) - 1, 18);

    auto& mem = place<MemorySlots> (*this, parts, 18, 127, 194, 28, p.getPatterns(), PatternStore::Part::etr);
    mem.onPatternChanged = [this] { grid->repaint(); };
    auto& etr = p.getEtr();
    place<ChannelStrip> (*this, parts, 18, 157, 211, ChannelStrip::height, p, "etr",
                         [&etr] { return etr.strip.inLevel.load(); },
                         [&etr] { return etr.strip.outLevel.load(); },
                         [&etr] { return etr.strip.fadeLevel.load(); });
    startTimerHz (30);
}

void EtrModule::timerCallback()
{
    const int st = proc.getEtr().getCurrentStep();
    grid->setStep (proc.getTransport().getCurrentStep() < 0 ? -1 : st);
    if (proc.getLockTarget().part == 2)
        grid->repaint();
}

// ===========================================================================
// ETR voice editor

namespace
{
    /** Sample slot of one ETR row: name, drop target, click = load, right-click = clear. */
    struct SampleDrop final : juce::Component, juce::FileDragAndDropTarget, juce::SettableTooltipClient
    {
        SampleDrop (TorquiseProcessor& p, int r) : proc (p), row (r)
        {
            setTooltip (TQ ("Sample für ") + etrRowName (r) + TQ (": Datei hierher ziehen oder klicken · Rechtsklick = entfernen"));
        }
        void paint (juce::Graphics& g) override
        {
            const auto f = proc.getEtrSampleFile (row);
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (over ? accent.withAlpha (0.25f) : well);
            g.fillRoundedRectangle (r, 1.5f);
            g.setColour (teal);
            g.drawRoundedRectangle (r, 1.5f, 1.0f);
            g.setColour (f.existsAsFile() ? accent : accent.withAlpha (0.45f));
            g.setFont (font (9.5f));
            g.drawFittedText (f.existsAsFile() ? f.getFileNameWithoutExtension() : juce::String (TQ ("Synth – Sample ziehen")),
                              getLocalBounds().reduced (3, 0), juce::Justification::centredLeft, 1);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { proc.clearEtrSample (row); repaint(); return; }
            chooser = std::make_unique<juce::FileChooser> (TQ ("Sample für ") + etrRowName (row),
                                                           proc.getLibrary().getFolder (SampleLibrary::audio1),
                                                           "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.caf");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile()) proc.loadEtrSample (row, fc.getResult());
                                  });
        }
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            over = false;
            if (! files.isEmpty()) proc.loadEtrSample (row, juce::File (files[0]));
            repaint();
        }
        TorquiseProcessor& proc;
        int row;
        bool over = false;
        std::unique_ptr<juce::FileChooser> chooser;
    };
}

EtrEditor::EtrEditor (TorquiseProcessor& p) : proc (p)
{
    auto& s = p.getState();
    using I = IconToggle::Icon;

    // ---- header: kits, MIDI, close ------------------------------------------------------
    auto& kits = place<SegmentButtons> (*this, parts, 230, 3, 150, 14, juce::StringArray { "Kit laden", "Kit speichern" }, 75);
    kits.onClick = [this] (int which)
    {
        auto dir = proc.getLibrary().getFolder (SampleLibrary::audio1).getParentDirectory().getChildFile ("Kits");
        dir.createDirectory();
        if (which == 0)
        {
            chooser = std::make_unique<juce::FileChooser> ("Kit laden", dir, "*.torqkit");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadKit (fc.getResult()); });
        }
        else
        {
            chooser = std::make_unique<juce::FileChooser> ("Kit speichern", dir.getChildFile ("Mein Kit.torqkit"), "*.torqkit");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult() != juce::File()) proc.saveKit (fc.getResult().getFileNameWithoutExtension());
                                  });
        }
    };
    toggle (*this, parts, s, "etr_midi_on", I::zeroOne, 400, 3);
    caption (*this, parts, "MIDI Out  Kanal", 417, 3, 80);
    place<DragNumber> (*this, parts, 497, 3, 28, 14, s, "etr_midi_ch", 0, true);
    caption (*this, parts, TQ ("Euklid: Pulse · Rotation · ▸ anwenden    Note = MIDI-Note der Reihe"), 535, 3, 210);
    auto& close = place<SegmentButtons> (*this, parts, 755, 3, 20, 14, juce::StringArray { TQ ("×") }, 20);
    close.onClick = [this] (int) { if (onClose) onClose(); };

    // ---- voice sections ---------------------------------------------------------------------
    struct Section { const char* title; const char* prefix; std::vector<int> rows; int x, y; };
    const Section sections[] = {
        { "BD",    "etr_bd", { PatternStore::bd },                 8,   24 },
        { "SD",    "etr_sd", { PatternStore::sd },                 268, 24 },
        { "LT/HT", "etr_tt", { PatternStore::lt, PatternStore::ht }, 528, 24 },
        { "CH/OH", "etr_hh", { PatternStore::ch, PatternStore::oh }, 8,   170 },
        { "PC",    "etr_pc", { PatternStore::pc },                 268, 170 },
    };

    for (auto& sec : sections)
    {
        place<Caption> (*this, parts, sec.x, sec.y, 60, 14, sec.title, juce::Justification::centredLeft, true);
        auto& reset = place<SegmentButtons> (*this, parts, sec.x + 200, sec.y, 40, 13, juce::StringArray { "Reset" }, 40);
        const juce::String prefix (sec.prefix);
        auto* st = &s;
        reset.onClick = [prefix, st] (int)
        {
            for (auto& id : etrLockIds (prefix == "etr_tt" ? PatternStore::lt : prefix == "etr_hh" ? PatternStore::ch :
                                        prefix == "etr_bd" ? PatternStore::bd : prefix == "etr_sd" ? PatternStore::sd : PatternStore::pc))
                if (id.isNotEmpty())
                    if (auto* prm = st->getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
        };

        const auto labels = etrVoiceLabels (prefix);
        for (int k = 0; k < labels.size(); ++k)
        {
            const auto id = k == 0 ? prefix + "_volume" : prefix + "_p" + juce::String (k);
            const bool bipolar = labels[k] == "Pan" || labels[k] == "Tune";
            knob (*this, parts, s, id, labels[k], sec.x + k * 39, sec.y + 15, bipolar);
        }

        int line = 0;
        for (int row : sec.rows)
        {
            const int y = sec.y + 77 + line * 17;
            const auto r = etrRowName (row).toLowerCase();
            caption (*this, parts, etrRowName (row), sec.x, y, 20);
            auto& smp = toggle (*this, parts, s, "etr_" + r + "_smp", I::letter, sec.x + 20, y);
            smp.setGlyph ("S");
            smp.setTooltip (TQ ("S = Sample statt Synth für ") + etrRowName (row));
            place<SampleDrop> (*this, parts, sec.x + 37, y, 84, 15, p, row);

            auto& pulses = place<IntDrag> (*this, parts, sec.x + 125, y, 22, 15, 4, 0, 16, TQ ("Euklid: Anzahl Schläge"));
            auto& rot    = place<IntDrag> (*this, parts, sec.x + 149, y, 22, 15, 0, 0, 15, "Euklid: Rotation");
            auto& apply  = place<SegmentButtons> (*this, parts, sec.x + 173, y, 15, 15, juce::StringArray { ">" }, 15);
            auto* pPtr = &pulses;
            auto* rPtr = &rot;
            apply.setTooltip ("Euklidischen Rhythmus in die Reihe schreiben");
            apply.onClick = [this, row, pPtr, rPtr] (int)
            {
                proc.getPatterns().pushUndo (PatternStore::Part::etr);
                proc.getPatterns().euclidEtrVoice (row, pPtr->value, rPtr->value);
            };
            caption (*this, parts, "Note", sec.x + 192, y, 26);
            place<DragNumber> (*this, parts, sec.x + 218, y, 26, 15, s, "etr_" + r + "_note", 0, true);
            sampleNames[(size_t) row] = nullptr;
            ++line;
        }
    }

    // ---- global --------------------------------------------------------------------------------
    place<Caption> (*this, parts, 576, 170, 80, 14, "Global", juce::Justification::centredLeft, true);
    knob (*this, parts, s, "etr_downsample", "S Rate", 576, 185);
    knob (*this, parts, s, "etr_eq_h", "Tone", 615, 185, true);
    toggle (*this, parts, s, "etr_soft", I::zeroOne, 660, 200);
    caption (*this, parts, "Soft Attack", 677, 201, 70);
    caption (*this, parts, "AC = Accent: +3 dB", 576, 250, 140);
    caption (*this, parts, "Alt-Klick auf Step: P-Lock", 576, 266, 160);
    caption (*this, parts, "Rechtsklick: Wahrsch./Bed./Ratchet", 576, 282, 190);

    startTimerHz (4);
}

void EtrEditor::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (black.withAlpha (0.96f));
    g.fillRect (r);
    juce::ColourGradient grad (panelHi, 0, 0, panel.darker (0.4f), 0, r.getHeight(), false);
    g.setGradientFill (grad);
    g.fillRect (r.reduced (1.0f));
    g.setColour (accent.withAlpha (0.5f));
    g.drawRect (r, 1.0f);
    // header strip
    juce::ColourGradient sg (mid.withAlpha (0.85f), 0, 0, teal.withAlpha (0.5f), r.getWidth(), 0, false);
    g.setGradientFill (sg);
    g.fillRect (0.0f, 0.0f, r.getWidth(), 20.0f);
    g.setColour (ink);
    g.setFont (font (11.0f, true));
    g.drawText ("ETR :::: Voices, Samples, Kits", 8, 3, 220, 14, juce::Justification::centredLeft);
    g.setColour (teal.withAlpha (0.6f));
    for (int x : { 262, 522 }) g.fillRect (x, 24, 1, 136);
    for (int x : { 262, 570 }) g.fillRect (x, 170, 1, 140);
    g.fillRect (8, 164, (int) r.getWidth() - 16, 1);
}

void EtrEditor::timerCallback()
{
    repaint();   // sample names may change (kits, drag & drop)
}

} // namespace torquise
