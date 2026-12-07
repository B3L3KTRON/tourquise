#pragma once

#include "PluginProcessor.h"
#include "UI/MainView.h"
#include "UI/TorquiseLookAndFeel.h"

/** Hosts the TORQUISE surface. The original 1014 × 700 grid is scaled as a
    whole (75–200 %), so the layout stays exact at every window size and
    stays sharp on Retina displays because everything is drawn as vectors. */
class TorquiseEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TorquiseEditor (TorquiseProcessor&);
    ~TorquiseEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;

    TorquiseProcessor& proc;
    torquise::TorquiseLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<torquise::MainView> view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TorquiseEditor)
};
