#include "PatternStore.h"

namespace torquise
{
namespace
{
    constexpr float noLock = std::numeric_limits<float>::quiet_NaN();

    juce::String floatsToString (const float* v, int n)
    {
        juce::StringArray a;
        for (int i = 0; i < n; ++i)
            a.add (std::isnan (v[i]) ? juce::String ("-") : juce::String (v[i], 4));
        return a.joinIntoString (" ");
    }

    void stringToFloats (const juce::String& s, float* v, int n)
    {
        auto a = juce::StringArray::fromTokens (s, " ", {});
        for (int i = 0; i < juce::jmin (n, a.size()); ++i)
            v[i] = a[i] == "-" ? noLock : a[i].getFloatValue();
    }

    void attrToTree (juce::ValueTree& t, const juce::String& key, const StepAttributes& a)
    {
        if (! a.isDefault())
            t.setProperty (key, juce::String (a.probability.load(), 3) + " " + juce::String (a.condition.load()) + " "
                                + juce::String (a.ratchet.load()) + " " + juce::String (a.velocity.load()), nullptr);
    }

    void attrFromTree (const juce::ValueTree& t, const juce::String& key, StepAttributes& a)
    {
        a.reset();
        auto tok = juce::StringArray::fromTokens (t.getProperty (key).toString(), " ", {});
        if (tok.size() == 4)
        {
            a.probability = juce::jlimit (0.0f, 1.0f, tok[0].getFloatValue());
            a.condition = juce::jlimit (0, conditionNames().size() - 1, tok[1].getIntValue());
            a.ratchet = juce::jlimit (1, 8, tok[2].getIntValue());
            a.velocity = juce::jlimit (1, 127, tok[3].getIntValue());
        }
    }
}

PatternStore::PatternStore()
{
    resetRcy();
    for (auto& s : rcyLocks) for (auto& p : s) p.store (noLock);
    for (auto& v : etrLocks) for (auto& s : v) for (auto& p : s) p.store (noLock);
}

// ---------------------------------------------------------------------------
float PatternStore::defaultRcy (int lane, int s)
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

bool PatternStore::rcyHasLocks (int s) const noexcept
{
    for (auto& p : rcyLocks[(size_t) s]) if (! std::isnan (p.load())) return true;
    return false;
}

void PatternStore::clearRcyLocks (int s) noexcept
{
    for (auto& p : rcyLocks[(size_t) s]) p.store (noLock);
}

void PatternStore::resetRcyLane (int lane)
{
    for (int s = 0; s < rcySteps; ++s)
        setRcy (lane, s, defaultRcy (lane, s));
}

void PatternStore::randomiseRcyLane (int lane, juce::Random& r, bool halfRange, bool octaves)
{
    for (int s = 0; s < rcySteps; ++s)
    {
        float v = r.nextFloat();
        switch (lane)
        {
            case step:    v = r.nextFloat() < 0.75f ? 1.0f : 0.0f; break;
            case reverse: v = r.nextFloat() < 0.2f ? 1.0f : 0.0f; break;
            case roll:    v = r.nextFloat() < 0.15f ? (float) (1 + r.nextInt (3)) / 7.0f : 0.0f; break;
            case slice:   v = (float) r.nextInt (rcySlices) / (float) (rcySlices - 1); break;
            case pitch:
            {
                // pitch lane: 0.5 = 0 st, 0/1 = ±12 st
                if (octaves)        v = 0.5f + 0.5f * (float) (r.nextInt (3) - 1);
                else if (halfRange) v = 0.25f + 0.5f * r.nextFloat();
                v = std::round (v * 24.0f) / 24.0f;   // semitone steps
                break;
            }
            default: break;
        }
        setRcy (lane, s, v);
    }
}

void PatternStore::resetRcy()
{
    for (int l = 0; l < numRcyLanes; ++l)
        resetRcyLane (l);
    for (int s = 0; s < rcySteps; ++s)
    {
        rcyAttrs[(size_t) s].reset();
        clearRcyLocks (s);
    }
}

// ---------------------------------------------------------------------------
bool PatternStore::etrHasLocks (int v, int s) const noexcept
{
    for (auto& p : etrLocks[(size_t) v][(size_t) s]) if (! std::isnan (p.load())) return true;
    return false;
}

void PatternStore::clearEtrLocks (int v, int s) noexcept
{
    for (auto& p : etrLocks[(size_t) v][(size_t) s]) p.store (noLock);
}

void PatternStore::resetEtrVoice (int v)
{
    for (int s = 0; s < etrSteps; ++s)
    {
        setEtr (v, s, false);
        etrAttrs[(size_t) v][(size_t) s].reset();
        clearEtrLocks (v, s);
    }
}

void PatternStore::randomiseEtrVoice (int v, juce::Random& r)
{
    const float density[] = { 0.15f, 0.12f, 0.5f, 0.1f, 0.1f, 0.25f, 0.3f, 0.2f };
    for (int s = 0; s < etrSteps; ++s)
        setEtr (v, s, r.nextFloat() < density[v]);
}

void PatternStore::euclidEtrVoice (int v, int pulses, int rotation)
{
    pulses = juce::jlimit (0, etrSteps, pulses);
    // Bresenham form of the Bjorklund distribution: hit where the running
    // remainder wraps — gives the canonical Euclidean patterns (e.g. 3/8 tresillo).
    for (int s = 0; s < etrSteps; ++s)
    {
        const bool hit = pulses > 0 && ((s * pulses) % etrSteps) < pulses;
        const int target = ((s + rotation) % etrSteps + etrSteps) % etrSteps;
        setEtr (v, target, hit);
    }
}

// ---------------------------------------------------------------------------
juce::ValueTree PatternStore::capture (Part part) const
{
    juce::ValueTree t (part == Part::rcy ? "RCY" : "ETR");
    if (part == Part::rcy)
    {
        for (int l = 0; l < numRcyLanes; ++l)
        {
            std::array<float, rcySteps> v {};
            for (int s = 0; s < rcySteps; ++s) v[(size_t) s] = getRcy (l, s);
            t.setProperty ("lane" + juce::String (l), floatsToString (v.data(), rcySteps), nullptr);
        }
        for (int s = 0; s < rcySteps; ++s)
        {
            attrToTree (t, "a" + juce::String (s), rcyAttrs[(size_t) s]);
            if (rcyHasLocks (s))
            {
                std::array<float, rcyLockParams> v {};
                for (int p = 0; p < rcyLockParams; ++p) v[(size_t) p] = getRcyLock (s, p);
                t.setProperty ("l" + juce::String (s), floatsToString (v.data(), rcyLockParams), nullptr);
            }
        }
    }
    else
    {
        for (int v = 0; v < numEtrVoices; ++v)
        {
            juce::String bits;
            for (int s = 0; s < etrSteps; ++s)
            {
                bits << (getEtr (v, s) ? "1" : "0");
                attrToTree (t, "a" + juce::String (v) + "_" + juce::String (s), etrAttrs[(size_t) v][(size_t) s]);
                if (etrHasLocks (v, s))
                {
                    std::array<float, etrLockParams> lv {};
                    for (int p = 0; p < etrLockParams; ++p) lv[(size_t) p] = getEtrLock (v, s, p);
                    t.setProperty ("l" + juce::String (v) + "_" + juce::String (s), floatsToString (lv.data(), etrLockParams), nullptr);
                }
            }
            t.setProperty ("v" + juce::String (v), bits, nullptr);
        }
    }
    return t;
}

void PatternStore::restore (Part part, const juce::ValueTree& t)
{
    if (! t.isValid())
        return;
    if (part == Part::rcy)
    {
        for (int l = 0; l < numRcyLanes; ++l)
        {
            std::array<float, rcySteps> v {};
            for (int s = 0; s < rcySteps; ++s) v[(size_t) s] = defaultRcy (l, s);
            stringToFloats (t.getProperty ("lane" + juce::String (l)).toString(), v.data(), rcySteps);
            for (int s = 0; s < rcySteps; ++s) setRcy (l, s, v[(size_t) s]);
        }
        for (int s = 0; s < rcySteps; ++s)
        {
            attrFromTree (t, "a" + juce::String (s), rcyAttrs[(size_t) s]);
            std::array<float, rcyLockParams> v; v.fill (noLock);
            stringToFloats (t.getProperty ("l" + juce::String (s)).toString(), v.data(), rcyLockParams);
            for (int p = 0; p < rcyLockParams; ++p) setRcyLock (s, p, v[(size_t) p]);
        }
    }
    else
    {
        for (int v = 0; v < numEtrVoices; ++v)
        {
            const auto bits = t.getProperty ("v" + juce::String (v)).toString();
            for (int s = 0; s < etrSteps; ++s)
            {
                setEtr (v, s, s < bits.length() && bits[s] == '1');
                attrFromTree (t, "a" + juce::String (v) + "_" + juce::String (s), etrAttrs[(size_t) v][(size_t) s]);
                std::array<float, etrLockParams> lv; lv.fill (noLock);
                stringToFloats (t.getProperty ("l" + juce::String (v) + "_" + juce::String (s)).toString(), lv.data(), etrLockParams);
                for (int p = 0; p < etrLockParams; ++p) setEtrLock (v, s, p, lv[(size_t) p]);
            }
        }
    }
}

void PatternStore::storeMemory (Part p, int slot)    { memory (p, juce::jlimit (0, numMemories - 1, slot)) = capture (p); }
void PatternStore::pushUndo (Part p)                 { undoState[(size_t) (p == Part::rcy ? 0 : 1)] = capture (p); }

bool PatternStore::recallMemory (Part p, int slot)
{
    const auto& m = memory (p, juce::jlimit (0, numMemories - 1, slot));
    if (! m.isValid())
        return false;
    pushUndo (p);
    restore (p, m);
    return true;
}

bool PatternStore::undo (Part p)
{
    auto& u = undoState[(size_t) (p == Part::rcy ? 0 : 1)];
    if (! u.isValid())
        return false;
    auto current = capture (p);
    restore (p, u);
    u = current;   // undo toggles (undo / redo)
    return true;
}

bool PatternStore::pasteFromClipboard (Part p)
{
    const auto& c = clipboard[(size_t) (p == Part::rcy ? 0 : 1)];
    if (! c.isValid())
        return false;
    pushUndo (p);
    restore (p, c);
    return true;
}

juce::ValueTree PatternStore::toValueTree() const
{
    juce::ValueTree t ("Patterns");
    t.appendChild (capture (Part::rcy), nullptr);
    t.appendChild (capture (Part::etr), nullptr);
    juce::ValueTree mem ("Memories");
    for (int k = 0; k < 2; ++k)
        for (int m = 0; m < numMemories; ++m)
            if (memories[(size_t) k][(size_t) m].isValid())
            {
                auto c = memories[(size_t) k][(size_t) m].createCopy();
                c.setProperty ("slot", m, nullptr);
                mem.appendChild (c, nullptr);
            }
    t.appendChild (mem, nullptr);
    return t;
}

void PatternStore::fromValueTree (const juce::ValueTree& t)
{
    if (! t.hasType ("Patterns"))
        return;
    restore (Part::rcy, t.getChildWithName ("RCY"));
    restore (Part::etr, t.getChildWithName ("ETR"));
    for (auto& k : memories) for (auto& m : k) m = {};
    const auto mem = t.getChildWithName ("Memories");
    for (auto c : mem)
    {
        const int slot = juce::jlimit (0, numMemories - 1, (int) c.getProperty ("slot"));
        auto copy = c.createCopy();
        copy.removeProperty ("slot", nullptr);
        memories[c.hasType ("RCY") ? 0 : 1][(size_t) slot] = copy;
    }
}

} // namespace torquise
