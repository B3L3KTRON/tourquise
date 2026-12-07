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
inline const juce::StringArray& followNames()  { static const juce::StringArray n { "Off", "Next", "Prev", "First", "Random", "Other" }; return n; }
inline const juce::StringArray& barChoices()   { static const juce::StringArray n { "1", "2", "4", "8", "16", "32", "64" }; return n; }

/** ETR sequencer rows in display order (PC, OH, CH, HT, LT, SD, BD, AC). */
inline juce::String etrRowName (int row)
{
    static const char* n[] = { "PC", "OH", "CH", "HT", "LT", "SD", "BD", "AC" };
    return n[juce::jlimit (0, 7, row)];
}

/** Parameter prefix of the synth voice a row plays (LT/HT share "tt",
    CH/OH share "hh"). */
inline juce::String etrVoicePrefix (int row)
{
    static const char* p[] = { "etr_pc", "etr_hh", "etr_hh", "etr_tt", "etr_tt", "etr_sd", "etr_bd", "" };
    return p[juce::jlimit (0, 7, row)];
}

/** Lockable parameter IDs of a row: [0] volume, [1..6] p1..p6 ("" = none). */
inline juce::StringArray etrLockIds (int row)
{
    const auto pre = etrVoicePrefix (row);
    if (pre.isEmpty()) return {};
    const int n = pre == "etr_pc" ? 6 : (pre == "etr_sd" ? 3 : 4);
    juce::StringArray ids { pre + "_volume" };
    for (int k = 1; k <= 6; ++k)
        ids.add (k <= n ? pre + "_p" + juce::String (k) : juce::String());
    return ids;
}

/** Knob labels of a synth voice (volume first), matching the original ETR window. */
inline juce::StringArray etrVoiceLabels (const juce::String& prefix)
{
    if (prefix == "etr_bd") return { "Volume", "Tune", "Color", "Env", "Decay" };
    if (prefix == "etr_sd") return { "Volume", "Tune", "Color", "Decay" };
    if (prefix == "etr_tt") return { "Volume", "L Tune", "H Tune", "Decay", "Pan" };
    if (prefix == "etr_hh") return { "Volume", "Tune", "C Dcy", "O Dcy", "Pan" };
    return { "Volume", "Tune", "Color", "Env", "Attack", "Decay", "Pan" };
}

/** RCY parameters that can be locked per step (order = PatternStore lock index). */
inline const juce::StringArray& rcyLockIds()
{
    static const juce::StringArray n { "rcy1_tune", "rcy1_glide", "rcy1_attack", "rcy1_decay", "rcy1_filter_f", "rcy1_filter_q" };
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace torquise
