#pragma once

#include "Modules/Modules.h"

namespace torquise
{
/** The complete TORQUISE surface on the original 1014 × 700 grid.
    Draws the panels, section strips and module titles (the original
    background picture, rebuilt as vector art) and places all modules. */
class MainView final : public juce::Component
{
public:
    explicit MainView (TorquiseProcessor&);
    void paint (juce::Graphics&) override;
    void showEtrEditor() { etrEditor->setVisible (true); etrEditor->toFront (false); }

    static constexpr int gridWidth = 1014, gridHeight = 700;

private:
    std::vector<std::unique_ptr<juce::Component>> modules;
    std::unique_ptr<EtrEditor> etrEditor;
    juce::Image texture;   // cached scanline texture
};

} // namespace torquise
