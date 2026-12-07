#include "PluginProcessor.h"
#include "PluginEditor.h"

TorquiseProcessor::TorquiseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Mix",   juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Bus2",  juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "TORQUISE", torquise::createParameterLayout())
{
    state.state.appendChild (patterns.toValueTree(), nullptr);
}

bool TorquiseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto main = layouts.getMainOutputChannelSet();
    if (main != juce::AudioChannelSet::stereo())
        return false;

    const auto bus2 = layouts.getChannelSet (false, 1);
    return bus2.isDisabled() || bus2 == juce::AudioChannelSet::stereo();
}

void TorquiseProcessor::prepareToPlay (double sr, int maxBlockSize)
{
    loadMeasurer.reset (sr, maxBlockSize);
    sampleRate = sr;
    transport.prepare (sr);
    clickDecay = (float) std::exp (-1.0 / (0.012 * sr));   // ~12 ms decay
    masterGain.reset (sr, 0.02);
    masterGain.setCurrentAndTargetValue (param ("master_volume") / 127.0f);
}

void TorquiseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer loadTimer (loadMeasurer, buffer.getNumSamples());
    midi.clear();

    const int numSamples = buffer.getNumSamples();
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    torquise::Transport::Settings ts;
    ts.bpm         = param ("master_tempo");
    ts.stepsPerBar = (int) param ("master_bar_length");
    ts.shuffle     = param ("master_shuffle") / 127.0;
    ts.running     = param ("master_run") > 0.5f;
    transport.publishRunState (ts.running);

    const bool clickOn = param ("master_click") > 0.5f;

    // Collect step events of this block (at most a handful), then render.
    struct StepEvent { int offset; juce::int64 step; };
    std::array<StepEvent, 16> events {};
    int numEvents = 0;
    transport.process (ts, numSamples, [&] (int offset, juce::int64 step)
    {
        if (numEvents < (int) events.size())
            events[(size_t) numEvents++] = { offset, step };
    });

    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    masterGain.setTargetValue (param ("master_volume") / 127.0f);

    int nextEvent = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        while (nextEvent < numEvents && events[(size_t) nextEvent].offset == i)
        {
            const auto step = events[(size_t) nextEvent].step;
            const int inBar = (int) (step % juce::jmax (1, ts.stepsPerBar));
            if (clickOn && step % 4 == 0)
            {
                clickFreq = inBar == 0 ? 1600.0 : 1000.0;
                clickEnv  = inBar == 0 ? 0.5f : 0.3f;
                clickPhase = 0.0;
            }
            ++nextEvent;
        }

        float s = 0.0f;
        if (clickEnv > 1.0e-4f)
        {
            s = clickEnv * (float) std::sin (clickPhase);
            clickPhase += juce::MathConstants<double>::twoPi * clickFreq / sampleRate;
            clickEnv *= clickDecay;
        }

        const float g = masterGain.getNextValue();
        left[i] = s * g;
        if (right != nullptr)
            right[i] = s * g;
    }

    for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
    {
        const float peak = buffer.getMagnitude (ch, 0, numSamples);
        const float prev = outputLevel[(size_t) ch].load();
        outputLevel[(size_t) ch].store (juce::jmax (peak, prev * 0.85f));
    }
}

juce::AudioProcessorEditor* TorquiseProcessor::createEditor()
{
    return new TorquiseEditor (*this);
}

void TorquiseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto copy = state.copyState();
    copy.removeChild (copy.getChildWithName ("Patterns"), nullptr);
    copy.appendChild (patterns.toValueTree(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, dest);
}

void TorquiseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.hasType (state.state.getType()))
        {
            patterns.fromValueTree (tree.getChildWithName ("Patterns"));
            state.replaceState (tree);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TorquiseProcessor();
}
