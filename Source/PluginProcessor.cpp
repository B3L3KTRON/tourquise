#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace torquise;

namespace
{
    int barsFromChoice (float index) noexcept { return 1 << juce::jlimit (0, 6, juce::roundToInt (index)); }
}

TorquiseProcessor::TorquiseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Mix",   juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Bus2",  juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "TORQUISE", createParameterLayout())
{
    state.state.appendChild (patterns.toValueTree(), nullptr);
    for (int i = 0; i < numLops; ++i)
        lopRefs[(size_t) i] = refsFor (i + 1);
    startTimerHz (20);
}

TorquiseProcessor::~TorquiseProcessor()
{
    stopTimer();
    endLockEdit();
}

TorquiseProcessor::LopParamRefs TorquiseProcessor::refsFor (int i)
{
    auto p = [this, i] (const char* suffix) { return state.getRawParameterValue (ids::lop (i, suffix)); };
    return { p ("sw"), p ("reverse"), p ("mono"), p ("lowcut"), p ("freeze"), p ("mode"), p ("sync"), p ("block"),
             p ("grid"), p ("bars"), p ("tune"), p ("window"), p ("random"), p ("p0"), p ("p1"), p ("volume"),
             p ("distort"), p ("dry"), p ("bus2"), p ("solo"), p ("rec"), p ("dub"), p ("recsrc"), p ("dubfb"),
             p ("follow"), p ("follow_count") };
}

TrackParams TorquiseProcessor::snapshot (const LopParamRefs& r) const
{
    TrackParams t;
    t.run = r.sw->load() > 0.5f;
    t.reverse = r.reverse->load() > 0.5f;
    t.mono = r.mono->load() > 0.5f;
    t.lowcut = r.lowcut->load() > 0.5f;
    t.freeze = r.freeze->load() > 0.5f;
    t.mode = juce::roundToInt (r.mode->load());
    t.sync = juce::roundToInt (r.sync->load());
    t.block = juce::roundToInt (r.block->load());
    t.grid = r.grid->load() > 0.5f;
    t.bars = barsFromChoice (r.bars->load());
    t.tune = r.tune->load();
    t.window = r.window->load();
    t.random = r.random->load();
    t.density = r.p0->load();
    t.bleepy = r.p1->load();
    t.volume = r.volume->load();
    t.distort = r.distort->load();
    t.rec = r.rec->load() > 0.5f;
    t.dub = r.dub->load() > 0.5f;
    t.recSource = juce::roundToInt (r.recsrc->load());
    t.dubFeedback = r.dubfb->load();
    return t;
}

bool TorquiseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    if (! (in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono()))
        return false;
    const auto bus2 = layouts.getChannelSet (false, 1);
    return bus2.isDisabled() || bus2 == juce::AudioChannelSet::stereo();
}

void TorquiseProcessor::prepareToPlay (double sr, int maxBlockSize)
{
    sampleRate = sr;
    loadMeasurer.reset (sr, maxBlockSize);
    transport.prepare (sr);
    for (auto& l : lops)
        l.prepare (sr, maxBlockSize);
    rcy.prepare (sr, maxBlockSize);
    etr.prepare (sr, maxBlockSize);

    for (auto* b : { &inputCopy, &mixBus, &bus2Bus, &mixPrev, &bus2Prev })
    {
        b->setSize (2, maxBlockSize);
        b->clear();
    }

    clickDecay = (float) std::exp (-1.0 / (0.012 * sr));
    masterGain.reset (sr, 0.02);
    bus2Gain.reset (sr, 0.02);
    warmMix.reset (sr, 0.02);
    masterGain.setCurrentAndTargetValue (audio::knobToGain (param ("master_volume")));
    bus2Gain.setCurrentAndTargetValue (audio::knobToGain (param ("out_bus2_volume")));
    for (auto& w : warm) w.reset();
}

void TorquiseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer loadTimer (loadMeasurer, buffer.getNumSamples());
    midi.clear();

    const int n = buffer.getNumSamples();
    if (n > inputCopy.getNumSamples())
        return;   // host violated maxBlockSize; never allocate here

    // ---- capture input before the buffer is reused for output -----------------
    const int inChannels = getTotalNumInputChannels();
    for (int ch = 0; ch < 2; ++ch)
    {
        if (inChannels > 0)
            inputCopy.copyFrom (ch, 0, buffer, juce::jmin (ch, inChannels - 1), 0, n);
        else
            inputCopy.clear (ch, 0, n);
    }
    buffer.clear();
    mixBus.clear (0, n);
    bus2Bus.clear (0, n);

    // ---- transport ---------------------------------------------------------------
    Transport::Settings ts;
    ts.bpm         = param ("master_tempo");
    ts.stepsPerBar = (int) param ("master_bar_length");
    ts.shuffle     = param ("master_shuffle") / 127.0;
    ts.running     = param ("master_run") > 0.5f;
    transport.publishRunState (ts.running);

    std::array<StepEvent, 32> events {};
    int numEvents = 0;
    transport.process (ts, n, [&] (int offset, juce::int64 step)
    {
        if (numEvents < (int) events.size())
            events[(size_t) numEvents++] = { offset, step };
    });

    // ---- LOP tracks ---------------------------------------------------------------
    BlockContext ctx;
    ctx.sampleRate = sampleRate;
    ctx.numSamples = n;
    ctx.running = ts.running;
    ctx.blockStartSteps = transport.getBlockStartSteps();
    ctx.stepsPerSample = transport.getStepsPerSample();
    ctx.samplesPerStep = transport.samplesPerStep (ts.bpm);
    ctx.input = &inputCopy;
    ctx.mixPrev = &mixPrev;
    ctx.bus2Prev = &bus2Prev;
    ctx.autofadeSeconds = param ("autofade_time");
    ctx.recOffsetMs = param ("rec_offset_ms");

    bool anySolo = param ("rcy1_solo") > 0.5f || param ("etr_solo") > 0.5f;
    for (auto& r : lopRefs)
        anySolo = anySolo || r.solo->load() > 0.5f;

    const float xfd = param ("xfd_pos") / 127.0f;
    const float xfdGain[] = { 1.0f, 1.0f,
                              std::cos (xfd * juce::MathConstants<float>::halfPi),
                              std::sin (xfd * juce::MathConstants<float>::halfPi) };

    for (int i = 0; i < numLops; ++i)
    {
        auto& r = lopRefs[(size_t) i];
        auto tp = snapshot (r);
        const bool muted = anySolo && r.solo->load() < 0.5f;
        tp.externalGain = muted ? 0.0f : xfdGain[i];   // equal-power crossfade LOP3 <-> LOP4
        lops[(size_t) i].process (ctx, tp);

        const auto& o = lops[(size_t) i].getOutput();
        if (r.dry->load() > 0.5f)
            for (int ch = 0; ch < 2; ++ch) mixBus.addFrom (ch, 0, o, ch, 0, n);
        if (r.bus2->load() > 0.5f)
            for (int ch = 0; ch < 2; ++ch) bus2Bus.addFrom (ch, 0, o, ch, 0, n);
        // Efx1/Efx2 sends are summed into the effect buses in milestone 4.
    }

    // ---- RCY + ETR (step sequencers on the swung clock) ------------------------------
    const auto& stepEvents = events;
    const bool fill = param ("master_fill") > 0.5f;

    auto stripParams = [this, anySolo] (const juce::String& pre)
    {
        StripDsp::Params sp;
        sp.run = state.getRawParameterValue (pre + "_sw")->load() > 0.5f;
        sp.lowcut = state.getRawParameterValue (pre + "_lowcut")->load() > 0.5f;
        sp.volume = state.getRawParameterValue (pre + "_volume")->load();
        sp.distort = state.getRawParameterValue (pre + "_distort")->load();
        sp.autofadeSeconds = param ("autofade_time");
        sp.externalGain = anySolo && state.getRawParameterValue (pre + "_solo")->load() < 0.5f ? 0.0f : 1.0f;
        return sp;
    };
    auto route = [this, n] (const juce::String& pre, const juce::AudioBuffer<float>& o)
    {
        if (state.getRawParameterValue (pre + "_dry")->load() > 0.5f)
            for (int ch = 0; ch < 2; ++ch) mixBus.addFrom (ch, 0, o, ch, 0, n);
        if (state.getRawParameterValue (pre + "_bus2")->load() > 0.5f)
            for (int ch = 0; ch < 2; ++ch) bus2Bus.addFrom (ch, 0, o, ch, 0, n);
    };

    {
        RcySlicer::Params rp;
        rp.tune = param ("rcy1_tune");       rp.glide = param ("rcy1_glide");
        rp.attack = param ("rcy1_attack");   rp.decay = param ("rcy1_decay");
        rp.filterF = param ("rcy1_filter_f"); rp.filterQ = param ("rcy1_filter_q");
        rp.declick = param ("rcy1_declick") > 0.5f;
        rp.filterOn = param ("rcy1_filter_sw") > 0.5f;
        rp.strip = stripParams ("rcy1");
        rcy.process (ctx, rp, stepEvents.data(), numEvents, patterns, fill);
        route ("rcy1", rcy.getOutput());
    }
    {
        DrumMachine::Params dp;
        for (int row = 0; row < DrumMachine::numRows; ++row)
        {
            const auto lockIdsRow = etrLockIds (row);
            for (int k = 0; k < 7; ++k)
                dp.voice[(size_t) row][(size_t) k] = lockIdsRow[k].isNotEmpty() ? state.getRawParameterValue (lockIdsRow[k])->load() : 64.0f;
            const auto r = etrRowName (row).toLowerCase();
            dp.sampleMode[(size_t) row] = state.getRawParameterValue ("etr_" + r + "_smp")->load() > 0.5f;
            dp.midiNote[(size_t) row] = juce::roundToInt (state.getRawParameterValue ("etr_" + r + "_note")->load());
        }
        dp.midiOn = param ("etr_midi_on") > 0.5f;
        dp.midiChannel = juce::roundToInt (param ("etr_midi_ch"));
        dp.softAttack = param ("etr_soft") > 0.5f;
        dp.sRate = param ("etr_downsample");
        dp.tone = param ("etr_eq_h");
        dp.strip = stripParams ("etr");
        etr.process (ctx, dp, stepEvents.data(), numEvents, patterns, fill, midi);
        route ("etr", etr.getOutput());
    }

    // ---- metronome click (into the mix) ---------------------------------------------
    const bool clickOn = param ("master_click") > 0.5f;
    int nextEvent = 0;
    auto* mL = mixBus.getWritePointer (0);
    auto* mR = mixBus.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        while (nextEvent < numEvents && events[(size_t) nextEvent].offset == i)
        {
            const auto step = events[(size_t) nextEvent].step;
            const int inBar = (int) (step % juce::jmax (1, ts.stepsPerBar));
            if (clickOn && step % 4 == 0)
            {
                clickFreq = inBar == 0 ? 1600.0 : 1000.0;
                clickEnv = inBar == 0 ? 0.5f : 0.3f;
                clickPhase = 0.0;
            }
            ++nextEvent;
        }
        if (clickEnv > 1.0e-4f)
        {
            const float s = clickEnv * (float) std::sin (clickPhase);
            clickPhase += juce::MathConstants<double>::twoPi * clickFreq / sampleRate;
            clickEnv *= clickDecay;
            mL[i] += s;
            mR[i] += s;
        }
    }

    // ---- master: volume, "Warm" saturation ----------------------------------------------
    masterGain.setTargetValue (audio::knobToGain (param ("master_volume")));
    bus2Gain.setTargetValue (audio::knobToGain (param ("out_bus2_volume")));
    warmMix.setTargetValue (param ("master_softsat") > 0.5f ? 1.0f : 0.0f);

    auto* oL = buffer.getWritePointer (0);
    auto* oR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        const float g = masterGain.getNextValue();
        const float w = warmMix.getNextValue();
        float l = mL[i] * g, r = mR[i] * g;
        // gentle tape-like saturation: drive 1.6, level-compensated
        const float wl = warm[0].process (l * 1.6f) / 1.6f * 1.15f;
        const float wr = warm[1].process (r * 1.6f) / 1.6f * 1.15f;
        l += (wl - l) * w;
        r += (wr - r) * w;
        oL[i] = l;
        if (oR != nullptr) oR[i] = r;
    }

    // ---- BUS2 output (second stereo bus, if the host/device enabled it) ---------------
    auto bus2Out = getBusBuffer (buffer, false, 1);
    for (int i = 0; i < n; ++i)
    {
        const float g = bus2Gain.getNextValue();
        bus2Bus.setSample (0, i, bus2Bus.getSample (0, i) * g);
        bus2Bus.setSample (1, i, bus2Bus.getSample (1, i) * g);
    }
    for (int ch = 0; ch < bus2Out.getNumChannels(); ++ch)
        bus2Out.copyFrom (ch, 0, bus2Bus, juce::jmin (ch, 1), 0, n);

    // ---- keep this block for "Mix"/"Bus2" record sources ---------------------------------
    for (int ch = 0; ch < 2; ++ch)
    {
        mixPrev.copyFrom (ch, 0, buffer, juce::jmin (ch, buffer.getNumChannels() - 1), 0, n);
        bus2Prev.copyFrom (ch, 0, bus2Bus, ch, 0, n);
    }

    // ---- meters ------------------------------------------------------------------------
    for (int ch = 0; ch < 2; ++ch)
    {
        const float peak = buffer.getMagnitude (juce::jmin (ch, buffer.getNumChannels() - 1), 0, n);
        outputLevel[(size_t) ch].store (juce::jmax (peak, outputLevel[(size_t) ch].load() * 0.85f));
        const float p2 = bus2Bus.getMagnitude (ch, 0, n);
        bus2Level[(size_t) ch].store (juce::jmax (p2, bus2Level[(size_t) ch].load() * 0.85f));
    }
}

// ============================================================================
// message thread

bool TorquiseProcessor::isAnyTrackRecording() const noexcept
{
    for (auto& l : lops)
        if (l.getRecState() != LoopTrack::recIdle)
            return true;
    return false;
}

void TorquiseProcessor::loadLopFile (int index, const juce::File& file, bool atBoundary)
{
    const int i = juce::jlimit (0, numLops - 1, index);
    library.loadAsync (file, sampleRate, [this, i, file, atBoundary] (std::unique_ptr<Sample> s)
    {
        if (s == nullptr)
            return;

        // Like the original's "nearest block": pick the power-of-two bar
        // count that matches the file length at the current tempo.
        const double spStep = transport.samplesPerStep (param ("master_tempo"));
        const double barsExact = (double) s->length() / (16.0 * spStep);
        const int barsIndex = juce::jlimit (0, 6, (int) std::round (std::log2 (juce::jmax (0.5, barsExact))));
        if (auto* p = state.getParameter (ids::lop (i + 1, "bars")))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) barsIndex));

        lopFiles[(size_t) i] = file;
        lops[(size_t) i].setRegionStart (0.0f);
        lops[(size_t) i].getSlot().offer (std::move (s), atBoundary);
        if (onLopChanged) onLopChanged (i);
    });
}

void TorquiseProcessor::clearLop (int index)
{
    const int i = juce::jlimit (0, numLops - 1, index);
    lopFiles[(size_t) i] = juce::File();
    lops[(size_t) i].getSlot().clear();
    if (onLopChanged) onLopChanged (i);
}

void TorquiseProcessor::timerCallback()
{
    // RCY: re-slice when slice mode, sensitivity or region change.
    const int sliceMode = juce::roundToInt (param ("rcy1_slicemode"));
    const float sens = param ("rcy1_sens");
    const int rcyBlock = juce::roundToInt (param ("rcy1_block"));
    const float rcyStart = rcyRegionStart.load();
    if (sliceMode != lastSliceMode || std::abs (sens - lastSens) > 0.5f || rcyBlock != lastRcyBlock || std::abs (rcyStart - lastRcyStart) > 1.0e-4f)
    {
        if (rcyBlock == 5 && lastRcyBlock != 5)
            rcyRegionStart.store ((float) rng.nextInt (4) * 0.25f);   // Random: a random quarter
        lastSliceMode = sliceMode;
        lastSens = sens;
        lastRcyBlock = rcyBlock;
        lastRcyStart = rcyRegionStart.load();
        if (auto* s = rcy.getSlot().peek())
            rcy.setSlices (computeRcySlices (*s));
    }
    rcy.getSlot().collectGarbage();
    for (int row = 0; row < DrumMachine::numRows; ++row)
        etr.getSlot (row).collectGarbage();

    // Samples are converted to the session rate when loaded; if the device
    // rate changed since, reload them so pitch and tempo stay correct.
    if (! juce::exactlyEqual (loadedRate, sampleRate))
    {
        loadedRate = sampleRate;
        for (int i = 0; i < numLops; ++i)
            if (lopFiles[(size_t) i].existsAsFile())
                loadLopFile (i, lopFiles[(size_t) i]);
        if (rcyFile.existsAsFile()) loadRcyFile (rcyFile);
        for (int r = 0; r < DrumMachine::numRows; ++r)
            if (etrFiles[(size_t) r].existsAsFile()) loadEtrSample (r, etrFiles[(size_t) r]);
    }

    const double spStep = transport.samplesPerStep (param ("master_tempo"));

    for (int i = 0; i < numLops; ++i)
    {
        auto& track = lops[(size_t) i];
        auto& r = lopRefs[(size_t) i];
        const bool rec = r.rec->load() > 0.5f;
        const bool dub = r.dub->load() > 0.5f;

        // Allocate the recording buffer as soon as Rec is pressed (never on the audio thread).
        if (rec && ! recRequested[(size_t) i])
        {
            recRequested[(size_t) i] = true;
            if (! (dub && track.getSlot().peek() != nullptr) && ! track.hasArmedBuffer())
                track.armRecording (barsFromChoice (r.bars->load()), spStep, sampleRate);
        }
        if (! rec)
            recRequested[(size_t) i] = false;

        // Finished recording: release Rec, rebuild overview, save to LiveREC.
        if (auto* done = track.takeFinishedRecording())
        {
            auto* editable = const_cast<Sample*> (done);   // overview is message-thread data
            editable->buildOverview();
            if (auto* p = state.getParameter (ids::lop (i + 1, "rec")))
                p->setValueNotifyingHost (0.0f);
            const auto name = "TORQUISE_LOP" + juce::String (i + 1) + "_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
            library.saveRecordingAsync (done->audio, sampleRate, name, [this, i] (juce::File f)
            {
                if (f.existsAsFile())
                {
                    lopFiles[(size_t) i] = f;
                    if (onLopChanged) onLopChanged (i);
                }
            });
            if (onLopChanged) onLopChanged (i);
        }

        if (track.dubbedSinceLastCheck())
            if (auto* s = track.getSlot().peek())
                const_cast<Sample*> (s)->buildOverview();

        // Follow Actions
        const int follow = juce::roundToInt (r.follow->load());
        const int needed = 1 << juce::jlimit (0, 4, juce::roundToInt (r.followCount->load()));
        if (follow > 0 && track.getCyclesCompleted() >= needed && lopFiles[(size_t) i].existsAsFile()
            && ! track.getSlot().hasPending())
        {
            track.resetCycles();
            const auto next = library.followTarget (lopFiles[(size_t) i], follow, rng);
            if (next.existsAsFile())
                loadLopFile (i, next, true);
        }
        else if (follow == 0)
        {
            track.resetCycles();
        }

        track.getSlot().collectGarbage();
    }
}

// ============================================================================
// RCY / ETR sample management, kits

void TorquiseProcessor::loadRcyFile (const juce::File& file)
{
    library.loadAsync (file, sampleRate, [this, file] (std::unique_ptr<Sample> s)
    {
        if (s == nullptr) return;
        rcy.setSlices (computeRcySlices (*s));
        const double spStep = transport.samplesPerStep (param ("master_tempo"));
        const int barsIndex = juce::jlimit (0, 6, (int) std::round (std::log2 (juce::jmax (0.5, s->length() / (16.0 * spStep)))));
        if (auto* p = state.getParameter ("rcy1_bars"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) barsIndex));
        rcyFile = file;
        rcy.getSlot().offer (std::move (s), false);
    });
}

SliceDetector::Points TorquiseProcessor::computeRcySlices (const Sample& s) const
{
    // The 16 slices cover the selected region (All, 1/2 … 1/16, Random quarter).
    const int block = juce::roundToInt (state.getRawParameterValue ("rcy1_block")->load());
    const double frac = block >= 5 ? 0.25 : 1.0 / (double) (1 << juce::jlimit (0, 4, block));
    const int len = s.length();
    const int start = (int) (juce::jlimit (0.0, 1.0 - frac, (double) rcyRegionStart.load()) * len);
    const int count = juce::jmax (16, (int) (frac * len));
    const bool autoSlice = juce::roundToInt (state.getRawParameterValue ("rcy1_slicemode")->load()) == 1;

    SliceDetector::Points p {};
    if (autoSlice && count > 4096)
    {
        Sample region;
        region.audio.setSize (2, juce::jmin (count, len - start));
        for (int ch = 0; ch < 2; ++ch)
            region.audio.copyFrom (ch, 0, s.audio, ch, start, region.audio.getNumSamples());
        p = SliceDetector::detect (region, sampleRate, state.getRawParameterValue ("rcy1_sens")->load() / 127.0f);
    }
    else
        p = SliceDetector::grid (juce::jmin (count, len - start));
    for (auto& v : p) v += start;
    return p;
}

void TorquiseProcessor::clearRcy()
{
    rcyFile = juce::File();
    rcy.getSlot().clear();
}

void TorquiseProcessor::loadEtrSample (int row, const juce::File& file)
{
    const int r = juce::jlimit (0, DrumMachine::numRows - 1, row);
    library.loadAsync (file, sampleRate, [this, r, file] (std::unique_ptr<Sample> s)
    {
        if (s == nullptr) return;
        etrFiles[(size_t) r] = file;
        etr.getSlot (r).offer (std::move (s), false);
        if (auto* p = state.getParameter ("etr_" + etrRowName (r).toLowerCase() + "_smp"))
            p->setValueNotifyingHost (1.0f);
    });
}

void TorquiseProcessor::clearEtrSample (int row)
{
    const int r = juce::jlimit (0, DrumMachine::numRows - 1, row);
    etrFiles[(size_t) r] = juce::File();
    etr.getSlot (r).clear();
    if (auto* p = state.getParameter ("etr_" + etrRowName (r).toLowerCase() + "_smp"))
        p->setValueNotifyingHost (0.0f);
}

bool TorquiseProcessor::saveKit (const juce::String& name)
{
    auto dir = library.getFolder (SampleLibrary::audio1).getParentDirectory().getChildFile ("Kits");
    dir.createDirectory();
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("format", "TORQUISE kit 1");
    obj->setProperty ("name", name);
    auto* rows = new juce::DynamicObject();
    for (int r = 0; r < DrumMachine::numRows; ++r)
    {
        const auto rowId = etrRowName (r);
        auto* row = new juce::DynamicObject();
        row->setProperty ("sample", etrFiles[(size_t) r].getFullPathName());
        row->setProperty ("mode", param (("etr_" + rowId.toLowerCase() + "_smp").toRawUTF8()) > 0.5f ? "sample" : "synth");
        // the voice's parameters travel with the kit
        for (auto& id : etrLockIds (r))
            if (id.isNotEmpty())
                row->setProperty (id, state.getRawParameterValue (id)->load());
        rows->setProperty (rowId, juce::var (row));
    }
    obj->setProperty ("rows", juce::var (rows));
    const auto file = dir.getChildFile (juce::File::createLegalFileName (name) + ".torqkit");
    return file.replaceWithText (juce::JSON::toString (juce::var (obj)));
}

void TorquiseProcessor::loadKit (const juce::File& kitFile)
{
    const auto json = juce::JSON::parse (kitFile);
    const auto rows = json.getProperty ("rows", {});
    for (int r = 0; r < DrumMachine::numRows; ++r)
    {
        const auto row = rows.getProperty (etrRowName (r), {});
        if (! row.isObject()) continue;
        for (auto& id : etrLockIds (r))
            if (id.isNotEmpty() && row.hasProperty (id))
                if (auto* p = state.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) row.getProperty (id, 64.0)));
        const juce::File f (row.getProperty ("sample", "").toString());
        if (row.getProperty ("mode", "synth").toString() == "sample" && f.existsAsFile())
            loadEtrSample (r, f);
        else
        {
            if (f.existsAsFile()) loadEtrSample (r, f);
            if (auto* p = state.getParameter ("etr_" + etrRowName (r).toLowerCase() + "_smp"))
                p->setValueNotifyingHost (0.0f);
        }
    }
}

// ============================================================================
// parameter-lock editing

juce::StringArray TorquiseProcessor::lockIdsFor (int part, int row) const
{
    if (part == 1) return rcyLockIds();
    if (part == 2) return etrLockIds (row);
    return {};
}

void TorquiseProcessor::beginLockEdit (int part, int row, int step)
{
    endLockEdit();
    lockIds = lockIdsFor (part, row);
    lockBase.assign ((size_t) lockIds.size(), 0.0f);
    for (int k = 0; k < lockIds.size(); ++k)
        if (lockIds[k].isNotEmpty())
            lockBase[(size_t) k] = state.getRawParameterValue (lockIds[k])->load();

    // show the step's existing locks on the knobs
    applyingLocks = true;
    for (int k = 0; k < lockIds.size(); ++k)
    {
        if (lockIds[k].isEmpty()) continue;
        const float lock = part == 1 ? patterns.getRcyLock (step, k) : patterns.getEtrLock (row, step, k);
        if (! std::isnan (lock))
            if (auto* p = state.getParameter (lockIds[k]))
                p->setValueNotifyingHost (p->convertTo0to1 (lock));
    }
    applyingLocks = false;

    lockRow.store (row);
    lockStep.store (step);
    lockPart.store (part);
    for (auto& id : lockIds)
        if (id.isNotEmpty())
            state.addParameterListener (id, this);
}

void TorquiseProcessor::endLockEdit()
{
    if (lockPart.load() == 0)
        return;
    lockPart.store (0);
    for (auto& id : lockIds)
        if (id.isNotEmpty())
            state.removeParameterListener (id, this);
    applyingLocks = true;
    for (int k = 0; k < lockIds.size(); ++k)
        if (lockIds[k].isNotEmpty())
            if (auto* p = state.getParameter (lockIds[k]))
                p->setValueNotifyingHost (p->convertTo0to1 (lockBase[(size_t) k]));
    applyingLocks = false;
    lockIds.clear();
}

void TorquiseProcessor::parameterChanged (const juce::String& id, float value)
{
    const int part = lockPart.load();
    if (part == 0 || applyingLocks)
        return;
    const int k = lockIds.indexOf (id);
    if (k < 0)
        return;
    if (part == 1) patterns.setRcyLock (lockStep.load(), k, value);
    else           patterns.setEtrLock (lockRow.load(), lockStep.load(), k, value);
}

// ============================================================================

juce::AudioProcessorEditor* TorquiseProcessor::createEditor()
{
    return new TorquiseEditor (*this);
}

void TorquiseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto copy = state.copyState();
    copy.removeChild (copy.getChildWithName ("Patterns"), nullptr);
    copy.appendChild (patterns.toValueTree(), nullptr);

    copy.removeChild (copy.getChildWithName ("Samples"), nullptr);
    juce::ValueTree samples ("Samples");
    for (int i = 0; i < numLops; ++i)
        samples.setProperty ("lop" + juce::String (i + 1), lopFiles[(size_t) i].getFullPathName(), nullptr);
    samples.setProperty ("rcy1", rcyFile.getFullPathName(), nullptr);
    for (int r = 0; r < DrumMachine::numRows; ++r)
        samples.setProperty ("etr_" + etrRowName (r), etrFiles[(size_t) r].getFullPathName(), nullptr);
    copy.appendChild (samples, nullptr);

    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, dest);
}

void TorquiseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.hasType (state.state.getType()))
            return;
        patterns.fromValueTree (tree.getChildWithName ("Patterns"));
        const auto samples = tree.getChildWithName ("Samples");
        state.replaceState (tree);
        for (int i = 0; i < numLops; ++i)
        {
            const juce::File f (samples.getProperty ("lop" + juce::String (i + 1)).toString());
            if (f.existsAsFile())
                loadLopFile (i, f);
        }
        const juce::File rf (samples.getProperty ("rcy1").toString());
        if (rf.existsAsFile()) loadRcyFile (rf);
        for (int r = 0; r < DrumMachine::numRows; ++r)
        {
            const juce::File ef (samples.getProperty ("etr_" + etrRowName (r)).toString());
            if (ef.existsAsFile()) loadEtrSample (r, ef);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TorquiseProcessor();
}
