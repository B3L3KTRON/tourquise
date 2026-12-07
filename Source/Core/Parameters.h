#pragma once

#include <JuceHeader.h>

namespace torquise
{
/** Parameter IDs follow the names of the original cyan/n preset format
    (e.g. "lop1_volume", "rcy1_tune") so that old .pgm presets and
    MIDI maps can be imported 1:1 later on.

    Continuous controls use the original 0–127 display range but are stored
    as floats, so they move smoothly and can be driven by 14-bit MIDI. */
namespace ids
{
    inline juce::String lop (int index, const char* suffix) { return "lop" + juce::String (index) + "_" + suffix; }
    inline juce::String efx (int index, const char* suffix) { return "efx" + juce::String (index) + "_" + suffix; }
}

/** The 13 send effects of the original, in menu order. */
inline const juce::StringArray& effectNames()
{
    static const juce::StringArray names { "Off", "Echo", "Echo-LoFi", "Echo-LR", "Echo-Grain", "Chorus", "Flange",
                                           "Cycring", "Overtone", "Reverb", "Reflector", "Gravitor", "Limiter-Insert" };
    return names;
}

/** Labels of the four effect knobs per effect type ("----" = unused), taken
    from the original fx_*.pat patches. */
juce::StringArray effectParamLabels (int effectType);

/** Labels of the three LOP knobs per mode (Normal, Grain, Drill, Ext In). */
juce::StringArray lopKnobLabels (int mode);

/** The parameter IDs the three LOP knobs drive in the given mode. */
juce::StringArray lopKnobIds (int lopIndex, int mode);

inline const juce::StringArray& blockNames()   { static const juce::StringArray n { "All", "1/2", "1/4", "1/8", "1/16", "Random" }; return n; }
inline const juce::StringArray& barChoices()   { static const juce::StringArray n { "1", "2", "4", "8", "16", "32", "64" }; return n; }

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace torquise
