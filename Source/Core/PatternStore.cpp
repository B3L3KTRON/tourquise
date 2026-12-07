#include "PatternStore.h"

namespace torquise
{
juce::ValueTree PatternStore::toValueTree() const
{
    juce::ValueTree t ("Patterns");

    for (int l = 0; l < numRcyLanes; ++l)
    {
        juce::StringArray values;
        for (int s = 0; s < rcySteps; ++s)
            values.add (juce::String (getRcy (l, s), 4));
        t.setProperty ("rcy" + juce::String (l), values.joinIntoString (" "), nullptr);
    }

    for (int v = 0; v < numEtrVoices; ++v)
    {
        juce::String bits;
        for (int s = 0; s < etrSteps; ++s)
            bits << (getEtr (v, s) ? "1" : "0");
        t.setProperty ("etr" + juce::String (v), bits, nullptr);
    }
    return t;
}

void PatternStore::fromValueTree (const juce::ValueTree& t)
{
    if (! t.hasType ("Patterns"))
        return;

    for (int l = 0; l < numRcyLanes; ++l)
    {
        auto values = juce::StringArray::fromTokens (t.getProperty ("rcy" + juce::String (l)).toString(), " ", {});
        for (int s = 0; s < juce::jmin (rcySteps, values.size()); ++s)
            setRcy (l, s, values[s].getFloatValue());
    }

    for (int v = 0; v < numEtrVoices; ++v)
    {
        const auto bits = t.getProperty ("etr" + juce::String (v)).toString();
        for (int s = 0; s < juce::jmin (etrSteps, bits.length()); ++s)
            setEtr (v, s, bits[s] == '1');
    }
}

} // namespace torquise
