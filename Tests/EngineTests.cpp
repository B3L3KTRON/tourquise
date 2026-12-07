// Offline engine tests: renders the processor without a GUI and checks
// for NaN/Inf, clicks, levels, tempo lock and live-recording timing.
// Run: ./TorquiseTests [output-dir]   (writes WAV files for listening)

#include <JuceHeader.h>
#include "PluginProcessor.h"

using namespace torquise;

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    void setParam (TorquiseProcessor& p, const juce::String& id, float value)
    {
        auto* prm = p.getState().getParameter (id);
        jassert (prm != nullptr);
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    }

    /** A 1-bar test loop at 120 bpm: decaying 220 Hz/330 Hz tones on every beat. */
    std::unique_ptr<Sample> makeLoop (double sr, double seconds)
    {
        auto s = std::make_unique<Sample>();
        const int n = (int) (sr * seconds);
        s->audio.setSize (2, n);
        s->name = "testloop";
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double beat = std::fmod (t, 0.5);
            const float env = (float) std::exp (-beat * 8.0);
            const float v = 0.5f * env * (float) std::sin (juce::MathConstants<double>::twoPi * (i % (n / 2) < n / 4 ? 220.0 : 330.0) * t);
            s->audio.setSample (0, i, v);
            s->audio.setSample (1, i, v);
        }
        s->buildOverview();
        return s;
    }

    struct Stats { float peak = 0, rms = 0, maxJump = 0; bool finite = true; };

    Stats analyse (const juce::AudioBuffer<float>& b, int start = 0)
    {
        Stats st;
        double sum = 0;
        int count = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const float* d = b.getReadPointer (ch);
            for (int i = start; i < b.getNumSamples(); ++i)
            {
                if (! std::isfinite (d[i])) st.finite = false;
                st.peak = juce::jmax (st.peak, std::abs (d[i]));
                sum += d[i] * d[i];
                ++count;
                if (i > start) st.maxJump = juce::jmax (st.maxJump, std::abs (d[i] - d[i - 1]));
            }
        }
        st.rms = (float) std::sqrt (sum / juce::jmax (1, count));
        return st;
    }

    /** Renders `seconds` of audio. `input` (optional) is fed as live input. */
    juce::AudioBuffer<float> render (TorquiseProcessor& p, double sr, double seconds, int block,
                                     std::function<float (int)> input = {}, std::function<void (int)> perBlock = {})
    {
        const int total = (int) (sr * seconds);
        juce::AudioBuffer<float> out (2, total);
        juce::AudioBuffer<float> io (2, block);
        juce::MidiBuffer midi;
        int blockIndex = 0;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = juce::jmin (block, total - pos);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = input ? input (pos + i) : 0.0f;
                view.setSample (0, i, v);
                view.setSample (1, i, v);
            }
            p.processBlock (view, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, pos, view, ch, 0, n);
            if (perBlock) perBlock (blockIndex);
            ++blockIndex;
            if (blockIndex % 40 == 0)
                p.runMaintenance();   // the 20 Hz message-thread timer
        }
        return out;
    }

    void writeWav (const juce::File& dir, const juce::String& name, const juce::AudioBuffer<float>& b, double sr)
    {
        if (dir == juce::File())
            return;
        auto f = dir.getChildFile (name + ".wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = f.createOutputStream())
        {
            std::unique_ptr<juce::OutputStream> stream (os.release());
            if (auto* w = wav.createWriterFor (stream.get(), sr, 2, 24, {}, 0))
            {
                stream.release();
                std::unique_ptr<juce::AudioFormatWriter> writer (w);
                writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        }
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir = argc > 1 ? juce::File (argv[1]) : juce::File();
    if (outDir != juce::File()) outDir.createDirectory();

    const double sr = 48000.0;
    const int block = 256;

    TorquiseProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    setParam (proc, "master_tempo", 120.0f);
    setParam (proc, "master_run", 1.0f);
    setParam (proc, "lop1_sw", 1.0f);
    setParam (proc, "lop1_bars", 0.0f);              // 1 bar
    setParam (proc, "lop1_volume", 127.0f);
    setParam (proc, "autofade_time", 0.0f);

    // ---------------------------------------------------------------------
    std::cout << "Normal (pitch sync)" << std::endl;
    proc.getLop (0).getSlot().offer (makeLoop (sr, 2.0), false);   // exactly 1 bar at 120 bpm
    auto a = render (proc, sr, 6.0, block);
    auto s = analyse (a, (int) sr / 2);
    writeWav (outDir, "01_normal", a, sr);
    check (s.finite, "no NaN/Inf");
    check (s.peak > 0.3f && s.peak < 1.0f, "level plausible (peak " + juce::String (s.peak, 3) + ")");
    check (s.maxJump < 0.2f, "no clicks (max step " + juce::String (s.maxJump, 3) + ")");

    // Tempo lock: at 120 bpm the 2 s loop must play at rate 1 → beat onsets every 0.5 s.
    {
        int onsets = 0;
        float prev = 0.0f;
        for (int i = (int) sr; i < (int) (sr * 3.0); ++i)
        {
            const float v = std::abs (a.getSample (0, i));
            if (v > 0.3f && prev <= 0.3f) { ++onsets; i += (int) (sr * 0.2); }
            prev = v;
        }
        check (onsets == 4, "tempo lock: 4 beats in 2 s (" + juce::String (onsets) + ")");
    }

    std::cout << "Normal at 90 bpm (re-pitch) and Stretch" << std::endl;
    setParam (proc, "master_tempo", 90.0f);
    a = render (proc, sr, 4.0, block);
    s = analyse (a, (int) sr / 2);
    writeWav (outDir, "02_repitch_90bpm", a, sr);
    check (s.finite && s.peak > 0.2f, "re-pitch plays");
    setParam (proc, "lop1_sync", 1.0f);
    a = render (proc, sr, 4.0, block);
    s = analyse (a, (int) sr / 2);
    writeWav (outDir, "03_stretch_90bpm", a, sr);
    check (s.finite && s.peak > 0.2f && s.maxJump < 0.2f, "stretch plays without clicks (max step " + juce::String (s.maxJump, 3) + ")");
    {
        // Every beat (each 2/3 s at 90 bpm) must come through: no comb-filter
        // cancellation between grains. Compare per-beat peaks.
        const int beatLen = (int) (sr * 60.0 / 90.0);
        float lo = 1.0e9f, hi = 0.0f;
        for (int b = 2; b < 5; ++b)
        {
            const float pk = a.getMagnitude (0, b * beatLen, beatLen);
            lo = juce::jmin (lo, pk);
            hi = juce::jmax (hi, pk);
        }
        const float spreadDb = juce::Decibels::gainToDecibels (hi / juce::jmax (1.0e-6f, lo));
        check (spreadDb < 4.0f, "stretch keeps every beat (beat level spread " + juce::String (spreadDb, 1) + " dB)");
    }
    setParam (proc, "lop1_sync", 0.0f);
    setParam (proc, "master_tempo", 120.0f);

    std::cout << "Region 1/4, reverse, random" << std::endl;
    setParam (proc, "lop1_block", 2.0f);
    setParam (proc, "lop1_reverse", 1.0f);
    a = render (proc, sr, 3.0, block);
    s = analyse (a, (int) sr / 4);
    check (s.finite && s.maxJump < 0.25f, "region + reverse, no clicks (max step " + juce::String (s.maxJump, 3) + ")");
    setParam (proc, "lop1_block", 5.0f);
    a = render (proc, sr, 3.0, block);
    s = analyse (a, (int) sr / 4);
    writeWav (outDir, "04_random_reverse", a, sr);
    check (s.finite && s.maxJump < 0.25f, "random regions, no clicks (max step " + juce::String (s.maxJump, 3) + ")");
    setParam (proc, "lop1_block", 0.0f);
    setParam (proc, "lop1_reverse", 0.0f);

    std::cout << "Grain" << std::endl;
    setParam (proc, "lop1_mode", 1.0f);
    setParam (proc, "lop1_random", 90.0f);
    a = render (proc, sr, 3.0, block);
    s = analyse (a, (int) sr / 4);
    writeWav (outDir, "05_grain", a, sr);
    check (s.finite && s.peak > 0.05f && s.peak < 1.5f, "grain output (peak " + juce::String (s.peak, 3) + ")");

    std::cout << "Drill" << std::endl;
    setParam (proc, "lop1_mode", 2.0f);
    setParam (proc, "lop1_p0", 100.0f);
    setParam (proc, "lop1_p1", 80.0f);
    a = render (proc, sr, 3.0, block);
    s = analyse (a, (int) sr / 4);
    writeWav (outDir, "06_drill", a, sr);
    check (s.finite && s.peak > 0.05f && s.maxJump < 0.3f, "drill output, declicked (max step " + juce::String (s.maxJump, 3) + ")");

    std::cout << "Ext In" << std::endl;
    setParam (proc, "lop1_mode", 3.0f);
    a = render (proc, sr, 3.0, block, [sr] (int i) { return 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sr); });
    s = analyse (a, (int) sr);
    writeWav (outDir, "07_extin", a, sr);
    check (s.finite && s.peak > 0.05f && s.peak < 1.0f, "ext-in granular (peak " + juce::String (s.peak, 3) + ")");

    std::cout << "Freeze" << std::endl;
    {
        // Sustained source (Ext In on a sine), then freeze: the frozen
        // spectrum must hold roughly the level of the source.
        auto sine = [sr] (int i) { return 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * i / sr); };
        setParam (proc, "lop1_mode", 3.0f);
        auto before = render (proc, sr, 1.5, block, sine);
        const auto pre = analyse (before, (int) sr);
        setParam (proc, "lop1_freeze", 1.0f);
        a = render (proc, sr, 3.0, block);   // input gone: only the freeze may sound
        s = analyse (a, (int) (sr * 0.5));
        writeWav (outDir, "08_freeze", a, sr);
        const float ratioDb = juce::Decibels::gainToDecibels (s.rms / juce::jmax (1.0e-6f, pre.rms));
        check (s.finite && s.rms > 0.01f, "freeze sustains after the input stops (rms " + juce::String (s.rms, 3) + ")");
        check (std::abs (ratioDb) < 6.0f, "freeze level within 6 dB of source (" + juce::String (ratioDb, 1) + " dB)");
        setParam (proc, "lop1_freeze", 0.0f);
        setParam (proc, "lop1_mode", 0.0f);
        render (proc, sr, 0.5, block);
    }

    std::cout << "Distortion, HPF, mono, volume" << std::endl;
    setParam (proc, "lop1_distort", 127.0f);
    setParam (proc, "lop1_lowcut", 1.0f);
    setParam (proc, "lop1_mono", 1.0f);
    a = render (proc, sr, 2.0, block);
    s = analyse (a, (int) sr / 2);
    writeWav (outDir, "09_strip", a, sr);
    check (s.finite && s.peak < 1.2f, "strip stays bounded (peak " + juce::String (s.peak, 3) + ")");
    setParam (proc, "lop1_distort", 0.0f);
    setParam (proc, "lop1_lowcut", 0.0f);
    setParam (proc, "lop1_mono", 0.0f);

    // ---------------------------------------------------------------------
    std::cout << "Live recording into LOP2 (1 bar, quantised)" << std::endl;
    setParam (proc, "lop1_sw", 0.0f);
    setParam (proc, "lop2_sw", 1.0f);
    setParam (proc, "lop2_bars", 0.0f);
    setParam (proc, "lop2_volume", 127.0f);
    setParam (proc, "lop2_rec", 1.0f);
    proc.runMaintenance();   // allocates the buffer (message thread)
    // A click at the start of every beat: the recording must start on a bar line.
    auto clickInput = [sr] (int i) { const int beat = (int) (sr * 0.5); return (i % beat) < 48 ? 0.8f : 0.0f; };
    int recStartedBlock = -1;
    a = render (proc, sr, 6.0, block, clickInput, [&] (int b)
    {
        if (recStartedBlock < 0 && proc.getLop (1).getRecState() == LoopTrack::recRecording)
            recStartedBlock = b;
    });
    check (recStartedBlock >= 0, "recording started");
    check (proc.getLop (1).getRecState() == LoopTrack::recIdle, "recording finished after one cycle");
    const auto* rec = proc.getLop (1).getSlot().peek();
    check (rec != nullptr && std::abs (rec->length() - (int) (sr * 2.0)) <= 1,
           "recorded length = 1 bar (" + juce::String (rec != nullptr ? rec->length() : 0) + " samples)");
    const bool recParamCleared = proc.getState().getRawParameterValue ("lop2_rec")->load() < 0.5f;
    check (recParamCleared, "Rec button released automatically");

    // Playback of the recording, without input, must reproduce the clicks on the beat.
    a = render (proc, sr, 4.0, block);
    s = analyse (a);
    writeWav (outDir, "10_liverec_playback", a, sr);
    check (s.finite && s.peak > 0.3f, "recorded loop plays back (peak " + juce::String (s.peak, 3) + ")");

    std::cout << "Overdub" << std::endl;
    setParam (proc, "lop2_dub", 1.0f);
    setParam (proc, "lop2_rec", 1.0f);
    proc.runMaintenance();
    a = render (proc, sr, 5.0, block, [sr] (int i) { return 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 660.0 * i / sr); });
    setParam (proc, "lop2_rec", 0.0f);
    a = render (proc, sr, 3.0, block);
    s = analyse (a, (int) sr / 2);
    writeWav (outDir, "11_overdub", a, sr);
    check (s.finite && s.rms > 0.05f, "overdub layered into loop (rms " + juce::String (s.rms, 3) + ")");

    // =====================================================================
    // Milestone 3: RCY slicer
    // =====================================================================
    setParam (proc, "lop2_sw", 0.0f);
    setParam (proc, "rcy1_sw", 1.0f);
    setParam (proc, "rcy1_volume", 127.0f);
    setParam (proc, "rcy1_slicemode", 0.0f);   // grid
    auto countOnsets = [] (const juce::AudioBuffer<float>& b, float thr, int holdOff)
    {
        int count = 0; float prev = 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = std::abs (b.getSample (0, i));
            if (v > thr && prev <= thr) { ++count; i += holdOff; prev = 0.0f; continue; }
            prev = v;
        }
        return count;
    };

    std::cout << "RCY: 32 steps from 16 grid slices" << std::endl;
    {
        // 16 decaying clicks, one per 1/16 at 120 bpm → every slice starts with an attack
        auto smp = std::make_unique<Sample>();
        const int stepLen = (int) (sr * 0.125);
        smp->audio.setSize (2, stepLen * 16);
        for (int i = 0; i < smp->length(); ++i)
        {
            const int k = i % stepLen;
            const float v = 0.6f * (float) std::exp (-k / (sr * 0.02)) * (float) std::sin (juce::MathConstants<double>::twoPi * 500.0 * k / sr);
            smp->audio.setSample (0, i, v); smp->audio.setSample (1, i, v);
        }
        proc.getRcy().setSlices (SliceDetector::grid (smp->length()));
        proc.getRcy().getSlot().offer (std::move (smp), false);
        proc.getPatterns().resetRcy();
        setParam (proc, "master_run", 0.0f);
        render (proc, sr, 0.1, block);
        setParam (proc, "master_run", 1.0f);
        a = render (proc, sr, 8.0, block);          // 2 cycles of 32 steps (4 s each at 120 bpm)
        s = analyse (a);
        writeWav (outDir, "20_rcy_grid", a, sr);
        const int onsets = countOnsets (a, 0.15f, (int) (sr * 0.06));
        check (s.finite && s.peak < 1.2f, "RCY output bounded (peak " + juce::String (s.peak, 3) + ")");
        check (onsets >= 62 && onsets <= 64, "RCY plays every step: " + juce::String (onsets) + " of 64 hits");
    }

    std::cout << "RCY: probability, condition, ratchet, lock" << std::endl;
    {
        auto& pat = proc.getPatterns();
        for (int st = 0; st < PatternStore::rcySteps; ++st) pat.rcyAttr (st).probability = 0.0f;
        a = render (proc, sr, 2.0, block);
        check (analyse (a, (int) (sr * 0.1)).peak < 0.02f, "probability 0 % → silence");
        for (int st = 0; st < PatternStore::rcySteps; ++st) { pat.rcyAttr (st).probability = 1.0f; pat.setRcy (PatternStore::step, st, st == 0 ? 1.0f : 0.0f); }
        pat.rcyAttr (0).ratchet = 4;
        a = render (proc, sr, 8.0, block);
        check (countOnsets (a, 0.15f, (int) (sr * 0.02)) == 8, "ratchet 4 on one step → 8 hits in 2 cycles (" + juce::String (countOnsets (a, 0.15f, (int) (sr * 0.02))) + ")");
        pat.rcyAttr (0).ratchet = 1;
        pat.rcyAttr (0).condition = 1;   // 1:2
        a = render (proc, sr, 16.0, block);
        check (countOnsets (a, 0.15f, (int) (sr * 0.06)) == 2, "condition 1:2 → plays in 2 of 4 cycles (" + juce::String (countOnsets (a, 0.15f, (int) (sr * 0.06))) + ")");
        pat.rcyAttr (0).condition = 0;
        // lock: very short decay on step 0 must reduce its energy
        a = render (proc, sr, 4.0, block);
        const float rmsBefore = analyse (a).rms;
        pat.setRcyLock (0, 3, 0.0f);
        a = render (proc, sr, 4.0, block);
        const float rmsAfter = analyse (a).rms;
        check (rmsAfter < rmsBefore * 0.8f, "p-lock decay=0 shortens the hit (rms " + juce::String (rmsBefore, 3) + " → " + juce::String (rmsAfter, 3) + ")");
        pat.resetRcy();
    }

    std::cout << "RCY: automatic slicing" << std::endl;
    {
        // 8 attacks at irregular positions; detection must find each within 10 ms
        auto smp = std::make_unique<Sample>();
        const int n = (int) (sr * 2.0);
        smp->audio.setSize (2, n);
        smp->audio.clear();
        const double onsetsSec[] = { 0.0, 0.21, 0.37, 0.62, 0.91, 1.13, 1.40, 1.77 };
        for (double t0 : onsetsSec)
            for (int k = 0; k < (int) (sr * 0.15) && (int) (t0 * sr) + k < n; ++k)
            {
                const int i = (int) (t0 * sr) + k;
                const float v = 0.7f * (float) std::exp (-k / (sr * 0.03)) * (float) std::sin (juce::MathConstants<double>::twoPi * 300.0 * k / sr);
                smp->audio.setSample (0, i, smp->audio.getSample (0, i) + v);
                smp->audio.setSample (1, i, smp->audio.getSample (1, i) + v);
            }
        const auto pts = SliceDetector::detect (*smp, sr, 0.5f);
        int found = 0;
        for (double t0 : onsetsSec)
            for (int k = 0; k < SliceDetector::numSlices; ++k)
                if (std::abs (pts[(size_t) k] - t0 * sr) < sr * 0.003) { ++found; break; }
        juce::String detected;
        for (int k = 0; k < SliceDetector::numSlices; ++k) detected << juce::String (pts[(size_t) k] / sr, 3) << " ";
        check (found == 8, "auto-slicing finds all 8 attacks within 3 ms (" + juce::String (found) + "/8): " + detected);
        bool sorted = true;
        for (int k = 1; k <= SliceDetector::numSlices; ++k) sorted = sorted && pts[(size_t) k] > pts[(size_t) k - 1];
        check (sorted && pts[16] == n, "16 ordered slices covering the loop");
    }
    setParam (proc, "rcy1_sw", 0.0f);

    // =====================================================================
    // ETR drum machine
    // =====================================================================
    std::cout << "ETR: synth voices" << std::endl;
    setParam (proc, "etr_sw", 1.0f);
    setParam (proc, "etr_volume", 127.0f);
    setParam (proc, "etr_midi_on", 1.0f);
    {
        auto& pat = proc.getPatterns();
        const char* rows[] = { "PC", "OH", "CH", "HT", "LT", "SD", "BD" };
        for (int row = 0; row < 7; ++row)
        {
            for (int v = 0; v < PatternStore::numEtrVoices; ++v) pat.resetEtrVoice (v);
            pat.setEtr (row, 0, true);
            pat.setEtr (row, 8, true);
            a = render (proc, sr, 2.0, block);
            s = analyse (a);
            writeWav (outDir, juce::String ("21_etr_") + rows[row], a, sr);
            check (s.finite && s.peak > 0.05f && s.peak < 1.5f, juce::String (rows[row]) + " sounds (peak " + juce::String (s.peak, 3) + ")");
        }

        // full groove + MIDI out
        for (int v = 0; v < PatternStore::numEtrVoices; ++v) pat.resetEtrVoice (v);
        pat.euclidEtrVoice (PatternStore::bd, 4, 0);
        pat.euclidEtrVoice (PatternStore::ch, 8, 0);
        pat.euclidEtrVoice (PatternStore::sd, 2, 4);
        int bdHits = 0, chHits = 0;
        for (int st = 0; st < 16; ++st) { bdHits += pat.getEtr (PatternStore::bd, st); chHits += pat.getEtr (PatternStore::ch, st); }
        check (bdHits == 4 && pat.getEtr (PatternStore::bd, 0) && pat.getEtr (PatternStore::bd, 4) && pat.getEtr (PatternStore::bd, 12), "euclid 4/16 = four on the floor");
        check (chHits == 8, "euclid 8/16 = eighths");
        pat.euclidEtrVoice (PatternStore::pc, 5, 0);
        int pcHits = 0;
        for (int st = 0; st < 16; ++st) pcHits += pat.getEtr (PatternStore::pc, st);
        check (pcHits == 5, "euclid 5/16 has 5 hits");

        juce::MidiBuffer midiAll;
        int noteOnsBd = 0, noteOnsTotal = 0;
        const int total = (int) (sr * 2.0);
        juce::AudioBuffer<float> io (2, block);
        juce::AudioBuffer<float> groove (2, total);
        for (int pos = 0; pos < total; pos += block)
        {
            juce::MidiBuffer m;
            io.clear();
            proc.processBlock (io, m);
            for (const auto meta : m)
            {
                const auto msg = meta.getMessage();
                if (msg.isNoteOn()) { ++noteOnsTotal; if (msg.getNoteNumber() == 36 && msg.getChannel() == 10) ++noteOnsBd; }
            }
            for (int ch = 0; ch < 2; ++ch) groove.copyFrom (ch, pos, io, ch, 0, juce::jmin (block, total - pos));
        }
        writeWav (outDir, "22_etr_groove", groove, sr);
        check (noteOnsBd == 4, "MIDI out: 4 kick notes (note 36, ch 10) per bar (" + juce::String (noteOnsBd) + ")");
        check (noteOnsTotal == 4 + 8 + 2 + 5, "MIDI out: one note per hit (" + juce::String (noteOnsTotal) + "/19)");
        s = analyse (groove);
        check (s.finite && s.peak < 0.95f, "groove leaves headroom (peak " + juce::String (s.peak, 3) + ")");
    }

    std::cout << "ETR: lock editing, memories, kits" << std::endl;
    {
        auto& pat = proc.getPatterns();
        const float base = proc.getState().getRawParameterValue ("etr_bd_p1")->load();
        proc.beginLockEdit (2, PatternStore::bd, 4);
        setParam (proc, "etr_bd_p1", 10.0f);
        proc.endLockEdit();
        check (std::abs (pat.getEtrLock (PatternStore::bd, 4, 1) - 10.0f) < 0.01f, "turning a knob while a step is selected stores a lock");
        check (std::abs (proc.getState().getRawParameterValue ("etr_bd_p1")->load() - base) < 0.01f, "knob returns to its base value afterwards");

        pat.storeMemory (PatternStore::Part::etr, 3);
        pat.resetEtrVoice (PatternStore::bd);
        check (! pat.getEtr (PatternStore::bd, 0), "pattern cleared");
        pat.recallMemory (PatternStore::Part::etr, 3);
        check (pat.getEtr (PatternStore::bd, 0) && ! std::isnan (pat.getEtrLock (PatternStore::bd, 4, 1)), "memory recall restores hits and locks");
        pat.undo (PatternStore::Part::etr);
        check (! pat.getEtr (PatternStore::bd, 0), "undo returns to the state before recall");

        // state round trip incl. memories
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        TorquiseProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        check (other.getPatterns().hasMemory (PatternStore::Part::etr, 3), "memories survive save/load of the project");

        const auto kitName = "TestKit_" + juce::String (juce::Time::currentTimeMillis());
        setParam (proc, "etr_sd_p1", 99.0f);
        check (proc.saveKit (kitName), "kit saved");
        setParam (proc, "etr_sd_p1", 10.0f);
        const auto kitFile = proc.getLibrary().getFolder (SampleLibrary::audio1).getParentDirectory().getChildFile ("Kits").getChildFile (kitName + ".torqkit");
        proc.loadKit (kitFile);
        check (std::abs (proc.getState().getRawParameterValue ("etr_sd_p1")->load() - 99.0f) < 0.5f, "kit restores voice parameters");
        kitFile.deleteFile();
    }

    std::cout << std::endl << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
