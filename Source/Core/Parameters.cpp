#include "Parameters.h"

namespace torquise
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    constexpr int version = 1;

    juce::String pretty (const juce::String& id)
    {
        return id.replaceCharacter ('_', ' ').toUpperCase();
    }

    /** Continuous control in the original 0–127 range. */
    void knob (Layout& l, const juce::String& id, float def, const juce::String& name = {})
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, version }, name.isEmpty() ? pretty (id) : name,
            juce::NormalisableRange<float> (0.0f, 127.0f, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return juce::String (juce::roundToInt (v)); })));
    }

    void range (Layout& l, const juce::String& id, float lo, float hi, float def, const juce::String& name, float step = 0.0f)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, version }, name, juce::NormalisableRange<float> (lo, hi, step), def));
    }

    void toggle (Layout& l, const juce::String& id, bool def, const juce::String& name = {})
    {
        l.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { id, version }, name.isEmpty() ? pretty (id) : name, def));
    }

    void choice (Layout& l, const juce::String& id, const juce::StringArray& items, int def, const juce::String& name = {})
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { id, version }, name.isEmpty() ? pretty (id) : name, items, def));
    }

    /** The channel strip every sound source shares (RCY, LOP1–4, ETR). */
    void channelStrip (Layout& l, const juce::String& p, float volume)
    {
        toggle (l, p + "_sw",      false, p.toUpperCase() + " Run");
        knob   (l, p + "_volume",  volume);
        knob   (l, p + "_distort", 0.0f);
        toggle (l, p + "_dry",     true,  p.toUpperCase() + " Mix");
        toggle (l, p + "_bus2",    false);
        toggle (l, p + "_fx1",     false, p.toUpperCase() + " Efx1");
        toggle (l, p + "_fx2",     false, p.toUpperCase() + " Efx2");
        toggle (l, p + "_lowcut",  false, p.toUpperCase() + " Hpf");
        toggle (l, p + "_solo",    false);
    }
}

juce::StringArray effectParamLabels (int t)
{
    switch (t)
    {
        case 1:  return { "Time", "Fb", "----", "----" };          // Echo
        case 2:  return { "Time", "Fb", "Tone", "S/N" };           // Echo-LoFi
        case 3:  return { "Time", "Fb", "----", "----" };          // Echo-LR
        case 4:  return { "Time", "Fb", "Tune", "Random" };        // Echo-Grain (+ Window)
        case 5:  return { "Depth", "Tone", "----", "----" };       // Chorus
        case 6:  return { "Delay", "Speed", "Depth", "Fb" };       // Flange
        case 7:  return { "f", "Wide", "----", "----" };           // Cycring
        case 8:  return { "f", "q", "Tone", "Gain" };              // Overtone
        case 9:  return { "Size", "Decay", "Hpf", "Lpf" };         // Reverb
        case 10: return { "Time", "Fb", "Tone", "----" };          // Reflector
        case 11: return { "Time", "Gravity", "Random", "----" };   // Gravitor
        case 12: return { "Thresh", "Attack", "Release", "Gain" }; // Limiter-Insert
        default: return { "----", "----", "----", "----" };       // Off
    }
}

juce::StringArray lopKnobLabels (int mode)
{
    switch (mode)
    {
        case 1:  return { "Tune", "Size", "Random" };
        case 2:  return { "Tune", "Density", "Bleepy" };
        case 3:  return { "Tune", "Size", "Random" };
        default: return { "----", "----", "----" };
    }
}

juce::StringArray lopKnobIds (int i, int mode)
{
    if (mode == 2)
        return { ids::lop (i, "tune"), ids::lop (i, "p0"), ids::lop (i, "p1") };
    return { ids::lop (i, "tune"), ids::lop (i, "window"), ids::lop (i, "random") };
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout l;

    // --- Master sequence / transport ---------------------------------------
    range  (l, "master_tempo", 40.0f, 240.0f, 120.0f, "Bpm", 0.01f);
    range  (l, "master_bar_length", 1.0f, 32.0f, 16.0f, "Steps", 1.0f);
    knob   (l, "master_shuffle", 0.0f, "Shuffle");
    toggle (l, "master_run", false, "Run");
    toggle (l, "master_click", false, "Click");
    range  (l, "autofade_time", 0.0f, 30.0f, 3.0f, "Autofade Time", 1.0f);

    // --- Outputs ------------------------------------------------------------
    knob   (l, "master_volume", 100.0f, "Mix Volume");
    toggle (l, "master_softsat", false, "Warm");
    knob   (l, "out_bus2_volume", 127.0f, "Bus2 Volume");

    // --- RCY slice sequencer -------------------------------------------------
    channelStrip (l, "rcy1", 91.0f);
    knob   (l, "rcy1_tune", 64.0f);
    knob   (l, "rcy1_glide", 0.0f);
    knob   (l, "rcy1_attack", 0.0f);
    knob   (l, "rcy1_decay", 127.0f);
    toggle (l, "rcy1_declick", true);
    toggle (l, "rcy1_filter_sw", false, "RCY Filter");
    knob   (l, "rcy1_filter_f", 64.0f, "RCY Filter f");
    knob   (l, "rcy1_filter_q", 32.0f, "RCY Filter q");
    choice (l, "rcy1_block", blockNames(), 0, "RCY Region");
    toggle (l, "rcy1_grid", false, "RCY Grid");
    choice (l, "rcy1_bars", barChoices(), 1, "RCY Bars");
    toggle (l, "rcy1_random_halfrange", false, "RCY Half range");
    toggle (l, "rcy1_random_octave", false, "RCY Only octaves");
    choice (l, "rcy1_slicemode", { "Grid 16", "Auto" }, 1, "RCY Slice Mode");
    knob   (l, "rcy1_sens", 64.0f, "RCY Slice Sensitivity");

    // --- LOP1–4 loop tracks -------------------------------------------------
    for (int i = 1; i <= 4; ++i)
    {
        const auto p = "lop" + juce::String (i);
        channelStrip (l, p, 100.0f);
        choice (l, p + "_mode", { "Normal", "Grain", "Drill", "Ext In" }, 0, p.toUpperCase() + " Mode");
        toggle (l, p + "_reverse", false);
        knob   (l, p + "_tune", 64.0f);
        knob   (l, p + "_window", 64.0f, p.toUpperCase() + " Size");
        knob   (l, p + "_random", 0.0f);
        knob   (l, p + "_p0", 64.0f, p.toUpperCase() + " Density");
        knob   (l, p + "_p1", 0.0f, p.toUpperCase() + " Bleepy");
        choice (l, p + "_block", blockNames(), 0, p.toUpperCase() + " Region");
        toggle (l, p + "_grid", false, p.toUpperCase() + " Grid");
        choice (l, p + "_bars", barChoices(), 2, p.toUpperCase() + " Bars");
        toggle (l, p + "_mono", false);

        // TORQUISE extensions (milestone 2)
        choice (l, p + "_sync", { "Pitch", "Stretch" }, 0, p.toUpperCase() + " Sync");
        toggle (l, p + "_rec", false, p.toUpperCase() + " Record");
        toggle (l, p + "_dub", false, p.toUpperCase() + " Overdub");
        choice (l, p + "_recsrc", { "Input", "Mix", "Bus2" }, 0, p.toUpperCase() + " Rec Source");
        knob   (l, p + "_dubfb", 115.0f, p.toUpperCase() + " Overdub Feedback");
        toggle (l, p + "_freeze", false, p.toUpperCase() + " Freeze");
        choice (l, p + "_follow", followNames(), 0, p.toUpperCase() + " Follow Action");
        choice (l, p + "_follow_count", { "1", "2", "4", "8", "16" }, 2, p.toUpperCase() + " Follow After");
    }
    range (l, "rec_offset_ms", -50.0f, 50.0f, 0.0f, "Rec Latency Offset ms", 0.1f);

    // --- ETR drum machine ----------------------------------------------------
    channelStrip (l, "etr", 127.0f);
    toggle (l, "etr_soft", false, "ETR Soft Attack");
    knob   (l, "etr_downsample", 0.0f, "ETR S Rate");
    knob   (l, "etr_eq_h", 64.0f, "ETR Tone");
    for (auto v : { "bd", "sd", "tt", "hh" })
    {
        const juce::String p = juce::String ("etr_") + v;
        knob (l, p + "_volume", 127.0f);
        for (int k = 1; k <= 4; ++k)
            if (! (juce::String (v) == "sd" && k == 4))
                knob (l, p + "_p" + juce::String (k), 64.0f);
    }
    knob (l, "etr_pc_volume", 127.0f);
    for (int k = 1; k <= 6; ++k)
        knob (l, "etr_pc_p" + juce::String (k), 64.0f);

    // TORQUISE extensions (milestone 3): sample mode + MIDI note per row
    const int gmNotes[] = { 39, 46, 42, 50, 45, 38, 36 };   // PC=clap, OH, CH, HT, LT, SD, BD (GM)
    for (int r = 0; r < 7; ++r)
    {
        const auto row = etrRowName (r).toLowerCase();
        toggle (l, "etr_" + row + "_smp", false, "ETR " + etrRowName (r) + " Sample");
        range  (l, "etr_" + row + "_note", 0.0f, 127.0f, (float) gmNotes[r], "ETR " + etrRowName (r) + " MIDI Note", 1.0f);
    }
    toggle (l, "etr_midi_on", false, "ETR MIDI Out");
    range  (l, "etr_midi_ch", 1.0f, 16.0f, 10.0f, "ETR MIDI Channel", 1.0f);
    toggle (l, "master_fill", false, "Fill");

    // --- Send effects --------------------------------------------------------
    for (int i = 1; i <= 2; ++i)
    {
        choice (l, ids::efx (i, "type"), effectNames(), i == 1 ? 1 : 9, "EFX" + juce::String (i) + " Type");
        knob   (l, ids::efx (i, "send"), 64.0f, "EFX" + juce::String (i) + " Input");
        for (int k = 1; k <= 4; ++k)
            knob (l, ids::efx (i, ("p" + juce::String (k)).toRawUTF8()), 64.0f);
    }

    // --- Crossfader + master effects -------------------------------------------
    knob   (l, "xfd_pos", 64.0f, "XFD");
    toggle (l, "bpf_sw", false, "BPF");     knob (l, "bpf_f", 64.0f, "BPF f");
    toggle (l, "rtg_sw", false, "RTG");     knob (l, "rtg_pan", 36.0f, "RTG Pan");
    knob   (l, "rtg_volume", 16.0f, "RTG Volume");  toggle (l, "rtg_rw", false, "RTG Random Walk");
    toggle (l, "wid_sw", false, "WID");     knob (l, "wid_enhance", 100.0f, "WID Enhance");
    toggle (l, "eqs_sw", false, "EQS");     knob (l, "eqs_low", 64.0f, "EQS 100Hz");
    knob   (l, "eqs_high", 64.0f, "EQS 10kHz");
    toggle (l, "lmt_sw", false, "LMT");
    knob   (l, "lmt_thresh", 32.0f, "LMT Thresh");   knob (l, "lmt_ratio", 96.0f, "LMT Ratio");
    knob   (l, "lmt_attack", 8.0f, "LMT Attack");    knob (l, "lmt_release", 32.0f, "LMT Release");
    knob   (l, "lmt_gain", 64.0f, "LMT Gain");

    return l;
}

} // namespace torquise
