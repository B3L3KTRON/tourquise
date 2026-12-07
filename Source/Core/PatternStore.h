#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

namespace torquise
{
/** Step data edited in the UI and read by the audio thread: the RCY step
    lanes (32 steps × 6 lanes) and the ETR drum pattern (8 voices × 16 steps).
    Each cell is a lock-free atomic so both threads can touch it safely. */
class PatternStore
{
public:
    static constexpr int rcySteps = 32;
    static constexpr int rcySlices = 16;
    enum RcyLane { step = 0, slice, pitch, filter, roll, reverse, numRcyLanes };

    static constexpr int etrSteps = 16;
    enum EtrVoice { pc = 0, oh, ch, ht, lt, sd, bd, ac, numEtrVoices };

    PatternStore() { resetRcy(); }

    // RCY values are normalised 0..1 (pitch: 0.5 = no transposition).
    float getRcy (int lane, int s) const noexcept               { return rcy[(size_t) lane][(size_t) s].load(); }
    void  setRcy (int lane, int s, float v) noexcept            { rcy[(size_t) lane][(size_t) s].store (juce::jlimit (0.0f, 1.0f, v)); }

    bool  getEtr (int voice, int s) const noexcept              { return etr[(size_t) voice][(size_t) s].load(); }
    void  setEtr (int voice, int s, bool on) noexcept           { etr[(size_t) voice][(size_t) s].store (on); }

    void resetRcyLane (int lane)
    {
        for (int s = 0; s < rcySteps; ++s)
            setRcy (lane, s, defaultRcy (lane, s));
    }

    void randomiseRcyLane (int lane, juce::Random& r)
    {
        for (int s = 0; s < rcySteps; ++s)
        {
            float v = r.nextFloat();
            if (lane == step || lane == reverse || lane == roll)
                v = r.nextFloat() < (lane == step ? 0.75f : 0.2f) ? 1.0f : 0.0f;
            if (lane == slice)
                v = (float) r.nextInt (rcySlices) / (float) (rcySlices - 1);
            setRcy (lane, s, v);
        }
    }

    void resetRcy()
    {
        for (int l = 0; l < numRcyLanes; ++l)
            resetRcyLane (l);
    }

    void resetEtrVoice (int v)
    {
        for (int s = 0; s < etrSteps; ++s)
            setEtr (v, s, false);
    }

    void randomiseEtrVoice (int v, juce::Random& r)
    {
        const float density[] = { 0.15f, 0.12f, 0.5f, 0.1f, 0.1f, 0.25f, 0.3f, 0.2f };
        for (int s = 0; s < etrSteps; ++s)
            setEtr (v, s, r.nextFloat() < density[v]);
    }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

private:
    static float defaultRcy (int lane, int s)
    {
        switch (lane)
        {
            case step:   return 1.0f;
            case slice:  return (float) (s % rcySlices) / (float) (rcySlices - 1);
            case pitch:  return 0.5f;
            case filter: return 1.0f;
            default:     return 0.0f;
        }
    }

    std::array<std::array<std::atomic<float>, rcySteps>, numRcyLanes> rcy {};
    std::array<std::array<std::atomic<bool>, etrSteps>, numEtrVoices> etr {};
};

} // namespace torquise
