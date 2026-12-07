#include "PluginEditor.h"

using torquise::MainView;

TorquiseEditor::TorquiseEditor (TorquiseProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    view = std::make_unique<MainView> (p);
    addAndMakeVisible (*view);

    setResizable (true, true);
    setResizeLimits ((int) (MainView::gridWidth * 0.75), (int) (MainView::gridHeight * 0.75),
                     MainView::gridWidth * 2, MainView::gridHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) MainView::gridWidth / (double) MainView::gridHeight);

    setSize ((int) (MainView::gridWidth * 1.25), (int) (MainView::gridHeight * 1.25));
    setWantsKeyboardFocus (true);

    // Developer aid: TORQUISE_SNAPSHOT=/path.png renders the UI to a file and quits.
    if (juce::SystemStats::getEnvironmentVariable ("TORQUISE_SNAPSHOT", {}).isNotEmpty())
    {
        // Demo state for the snapshot: loops from Audio1 in LOP1-3, LOP4 armed for recording.
        const auto files = p.getLibrary().listFiles (torquise::SampleLibrary::audio1);
        for (int i = 0; i < juce::jmin (3, files.size()); ++i)
            p.loadLopFile (i, files[i]);
        auto set = [&p] (const char* id, float v)
        {
            if (auto* prm = p.getState().getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        };
        set ("master_run", 1.0f);
        set ("lop1_sw", 1.0f); set ("lop2_sw", 1.0f); set ("lop3_sw", 1.0f);
        set ("lop2_mode", 1.0f); set ("lop2_block", 2.0f);
        set ("lop3_mode", 2.0f);
        set ("lop4_rec", 1.0f);
        if (! files.isEmpty()) p.loadRcyFile (files[0]);
        set ("rcy1_sw", 1.0f); set ("etr_sw", 1.0f);
        auto& pat = p.getPatterns();
        pat.euclidEtrVoice (torquise::PatternStore::bd, 4, 0);
        pat.euclidEtrVoice (torquise::PatternStore::ch, 8, 2);
        pat.euclidEtrVoice (torquise::PatternStore::sd, 2, 4);
        pat.euclidEtrVoice (torquise::PatternStore::pc, 5, 1);
        pat.setEtr (torquise::PatternStore::ac, 0, true);
        pat.etrAttr (torquise::PatternStore::ch, 14).ratchet = 3;
        pat.etrAttr (torquise::PatternStore::pc, 6).probability = 0.5f;
        pat.etrAttr (torquise::PatternStore::sd, 12).condition = 1;
        pat.setEtrLock (torquise::PatternStore::bd, 12, 1, 30.0f);
        pat.storeMemory (torquise::PatternStore::Part::etr, 0);
        juce::Random rnd (7);
        pat.randomiseRcyLane (torquise::PatternStore::pitch, rnd, true, false);
        pat.randomiseRcyLane (torquise::PatternStore::roll, rnd);
        pat.rcyAttr (5).ratchet = 2;
        p.beginLockEdit (2, torquise::PatternStore::bd, 12);
        if (juce::SystemStats::getEnvironmentVariable ("TORQUISE_SNAPSHOT_EDITOR", {}).isNotEmpty())
            juce::MessageManager::callAsync ([this]
            {
                view->showEtrEditor();
            });
        startTimer (2500);
    }
}

TorquiseEditor::~TorquiseEditor()
{
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void TorquiseEditor::paint (juce::Graphics& g)
{
    g.fillAll (torquise::theme::black);
}

void TorquiseEditor::resized()
{
    const float scale = juce::jmin ((float) getWidth() / (float) MainView::gridWidth,
                                    (float) getHeight() / (float) MainView::gridHeight);
    view->setBounds (0, 0, MainView::gridWidth, MainView::gridHeight);
    view->setTransform (juce::AffineTransform::scale (scale));
}

bool TorquiseEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        proc.endLockEdit();
        return true;
    }
    if (key == juce::KeyPress::spaceKey)
    {
        if (auto* run = proc.getState().getParameter ("master_run"))
            run->setValueNotifyingHost (run->getValue() > 0.5f ? 0.0f : 1.0f);
        return true;
    }
    return false;
}

void TorquiseEditor::timerCallback()
{
    stopTimer();
    const juce::File out (juce::SystemStats::getEnvironmentVariable ("TORQUISE_SNAPSHOT", {}));
    const auto image = createComponentSnapshot (getLocalBounds(), true, 2.0f);
    juce::FileOutputStream stream (out);
    if (stream.openedOk())
    {
        stream.setPosition (0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
    stream.flush();
    juce::JUCEApplicationBase::quit();
}
