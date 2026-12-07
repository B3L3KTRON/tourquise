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
        startTimer (1500);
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
