#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

namespace torquise
{
/** Per-step trigger attributes shared by RCY and ETR (Elektron-style). */
struct StepAttributes
{
    std::atomic<float> probability { 1.0f };   // 0..1
    std::atomic<int>   condition   { 0 };      // see conditionNames()
    std::atomic<int>   ratchet     { 1 };      // 1..8 hits per step
    std::atomic<int>   velocity    { 100 };    // 1..127

    void reset() noexcept { probability = 1.0f; condition = 0; ratchet = 1; velocity = 100; }
    bool isDefault() const noexcept { return probability.load() >= 0.999f && condition.load() == 0 && ratchet.load() == 1 && velocity.load() == 100; }
};

inline const juce::StringArray& conditionNames()
{
    static const juce::StringArray n { "Immer", "1:2", "2:2", "1:4", "2:4", "3:4", "4:4", "Fill", "!Fill", "Pre", "!Pre" };
    return n;
}

/** Evaluates a trig condition. cycle = completed pattern loops,
    pre = result of the previous conditional trig on the same track. */
inline bool evaluateCondition (int condition, juce::int64 cycle, bool fill, bool pre) noexcept
{
    switch (condition)
    {
        case 1:  return cycle % 2 == 0;
        case 2:  return cycle % 2 == 1;
        case 3:  return cycle % 4 == 0;
        case 4:  return cycle % 4 == 1;
        case 5:  return cycle % 4 == 2;
        case 6:  return cycle % 4 == 3;
        case 7:  return fill;
        case 8:  return ! fill;
        case 9:  return pre;
        case 10: return ! pre;
        default: return true;
    }
}

/** Step data edited in the UI and read by the audio thread: the RCY step
    lanes (32 steps × 6 lanes) and the ETR drum pattern (8 rows × 16 steps),
    each with per-step attributes and parameter locks. Every cell is an
    atomic, so both threads can touch it without locks.

    Parameter locks store an absolute parameter value per step; NaN = no lock. */
class PatternStore
{
public:
    static constexpr int rcySteps = 32;
    static constexpr int rcySlices = 16;
    enum RcyLane { step = 0, slice, pitch, filter, roll, reverse, numRcyLanes };
    static constexpr int rcyLockParams = 6;      // tune, glide, attack, decay, filter_f, filter_q

    static constexpr int etrSteps = 16;
    enum EtrVoice { pc = 0, oh, ch, ht, lt, sd, bd, ac, numEtrVoices };
    static constexpr int etrLockParams = 7;      // volume, p1..p6 of the voice
    static constexpr int numMemories = 11;

    PatternStore();

    // ---- RCY --------------------------------------------------------------------
    float getRcy (int lane, int s) const noexcept               { return rcy[(size_t) lane][(size_t) s].load(); }
    void  setRcy (int lane, int s, float v) noexcept            { rcy[(size_t) lane][(size_t) s].store (juce::jlimit (0.0f, 1.0f, v)); }
    StepAttributes& rcyAttr (int s) noexcept                    { return rcyAttrs[(size_t) s]; }
    float getRcyLock (int s, int p) const noexcept              { return rcyLocks[(size_t) s][(size_t) p].load(); }
    void  setRcyLock (int s, int p, float v) noexcept           { rcyLocks[(size_t) s][(size_t) p].store (v); }
    bool  rcyHasLocks (int s) const noexcept;
    void  clearRcyLocks (int s) noexcept;

    void resetRcyLane (int lane);
    void randomiseRcyLane (int lane, juce::Random&, bool halfRangePitch = false, bool octavesOnly = false);
    void resetRcy();

    // ---- ETR --------------------------------------------------------------------
    bool  getEtr (int voice, int s) const noexcept              { return etr[(size_t) voice][(size_t) s].load(); }
    void  setEtr (int voice, int s, bool on) noexcept           { etr[(size_t) voice][(size_t) s].store (on); }
    StepAttributes& etrAttr (int voice, int s) noexcept         { return etrAttrs[(size_t) voice][(size_t) s]; }
    float getEtrLock (int voice, int s, int p) const noexcept   { return etrLocks[(size_t) voice][(size_t) s][(size_t) p].load(); }
    void  setEtrLock (int voice, int s, int p, float v) noexcept{ etrLocks[(size_t) voice][(size_t) s][(size_t) p].store (v); }
    bool  etrHasLocks (int voice, int s) const noexcept;
    void  clearEtrLocks (int voice, int s) noexcept;

    void resetEtrVoice (int v);
    void randomiseEtrVoice (int v, juce::Random&);
    /** Euclidean rhythm (Bjorklund) for one voice: `pulses` hits over 16
        steps, rotated by `rotation`. */
    void euclidEtrVoice (int v, int pulses, int rotation);

    // ---- memories (message thread) ---------------------------------------------------
    enum class Part { rcy, etr };
    void storeMemory (Part, int slot);
    bool recallMemory (Part, int slot);          // false if the slot is empty
    bool hasMemory (Part p, int slot) const      { return memory (p, slot).isValid(); }
    void pushUndo (Part);                        // snapshot before destructive edits
    bool undo (Part);
    void copyToClipboard (Part p)                { clipboard[(size_t) (p == Part::rcy ? 0 : 1)] = capture (p); }
    bool pasteFromClipboard (Part p);

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

private:
    static float defaultRcy (int lane, int s);
    juce::ValueTree capture (Part) const;
    void restore (Part, const juce::ValueTree&);
    juce::ValueTree& memory (Part p, int slot)             { return memories[(size_t) (p == Part::rcy ? 0 : 1)][(size_t) slot]; }
    const juce::ValueTree& memory (Part p, int slot) const { return memories[(size_t) (p == Part::rcy ? 0 : 1)][(size_t) slot]; }

    std::array<std::array<std::atomic<float>, rcySteps>, numRcyLanes> rcy {};
    std::array<StepAttributes, rcySteps> rcyAttrs {};
    std::array<std::array<std::atomic<float>, rcyLockParams>, rcySteps> rcyLocks {};

    std::array<std::array<std::atomic<bool>, etrSteps>, numEtrVoices> etr {};
    std::array<std::array<StepAttributes, etrSteps>, numEtrVoices> etrAttrs {};
    std::array<std::array<std::array<std::atomic<float>, etrLockParams>, etrSteps>, numEtrVoices> etrLocks {};

    std::array<std::array<juce::ValueTree, numMemories>, 2> memories;
    std::array<juce::ValueTree, 2> undoState, clipboard;
};

} // namespace torquise
