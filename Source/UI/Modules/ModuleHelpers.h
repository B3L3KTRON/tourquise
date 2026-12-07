#pragma once

// Small layout helpers shared by the module implementations (internal).
#include "Modules.h"

namespace torquise
{
namespace helpers
{
    template <typename C, typename... Args>
    C& place (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, int x, int y, int w, int h, Args&&... args)
    {
        auto* c = new C (std::forward<Args> (args)...);
        owner.add (c);
        parent.addAndMakeVisible (c);
        c->setBounds (x, y, w, h);
        return *c;
    }

    inline void caption (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, const juce::String& t,
                  int x, int y, int w, juce::Justification j = juce::Justification::centredLeft)
    {
        place<Caption> (parent, owner, x, y, w, 13, t, j);
    }

    inline IconToggle& toggle (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, APVTS& s,
                        const juce::String& paramId, IconToggle::Icon icon, int x, int y, int size = 15)
    {
        auto& t = place<IconToggle> (parent, owner, x, y, size, size, icon,
                                     s.getParameter (paramId) != nullptr ? s.getParameter (paramId)->getName (64) : juce::String());
        t.attach (s, paramId);
        return t;
    }

    inline ParamKnob& knob (juce::Component& parent, juce::OwnedArray<juce::Component>& owner, APVTS& s,
                     const juce::String& paramId, const juce::String& label, int x, int y, bool bipolar = false)
    {
        return place<ParamKnob> (parent, owner, x, y, ParamKnob::width, ParamKnob::height, s, paramId, label, bipolar);
    }

    /** Fills a folder menu: files of the folder, separator, "Ordner wählen…". */
    inline void fillFolderMenu (juce::ComboBox& box, const juce::Array<juce::File>& files, const juce::String& title)
    {
        box.clear (juce::dontSendNotification);
        box.setTextWhenNothingSelected (title);
        for (int k = 0; k < files.size(); ++k)
            box.addItem (files[k].getFileName(), k + 1);
        if (! files.isEmpty())
            box.addSeparator();
        box.addItem (TQ ("Ordner wählen …"), 10000);
        box.addItem ("Im Finder zeigen", 10001);
    }
}


} // namespace torquise
