#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/**
    MIDI learn table + MIDI options, shared between the audio thread and the GUI.

    Each learnable parameter has one slot holding a packed assignment:
        -1                    = not assigned
        type << 16 | ch << 8 | number      (type 0 = CC, 1 = Note; ch 1..16)
    Everything is atomic, so the audio thread never locks.
*/
struct MidiControl
{
    enum Type { CC = 0, Note = 1 };

    static constexpr int maxParams = 32;

    static int pack (int type, int channel, int number) { return (type << 16) | (channel << 8) | number; }
    static int typeOf (int packed)    { return (packed >> 16) & 0xff; }
    static int channelOf (int packed) { return (packed >> 8) & 0xff; }
    static int numberOf (int packed)  { return packed & 0xff; }

    static juce::String describe (int packed)
    {
        if (packed < 0) return {};
        return juce::String (typeOf (packed) == CC ? "CC " : "Note ")
             + juce::String (numberOf (packed)) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ch "))
             + juce::String (channelOf (packed));
    }

    MidiControl() { for (auto& m : map) m = -1; for (auto& s : lastSent) s = -1; }

    std::array<std::atomic<int>, maxParams> map;
    std::atomic<int> learnIndex { -1 };       // parameter waiting for a MIDI message
    std::atomic<bool> mapChanged { false };   // tells the message thread to save settings

    // options
    std::atomic<bool> thru { true };          // pass incoming MIDI to MIDI out
    std::atomic<bool> sendFeedback { true };  // send CC out when a learned control moves
    std::atomic<bool> receiveProgram { true };// Program Change selects a preset
    std::atomic<bool> sendProgram { true };   // send Program Change when a preset loads
    std::atomic<int>  programChannel { 0 };   // 0 = omni, else 1..16

    // activity (GUI LEDs)
    std::atomic<uint32_t> inCount { 0 }, outCount { 0 };

    // audio-thread only
    std::array<int, maxParams> lastSent {};

    void clear (int index)              { if (juce::isPositiveAndBelow (index, maxParams)) { map[(size_t) index] = -1; mapChanged = true; } }
    void clearAll()                     { for (auto& m : map) m = -1; mapChanged = true; }

    void assign (int index, int packed)
    {
        for (auto& m : map) if (m.load() == packed) m = -1;   // one message → one control
        map[(size_t) index] = packed;
        mapChanged = true;
    }

    // ---------------------------------------------------------------- persistence
    void writeTo (juce::XmlElement& parent, const juce::StringArray& ids) const
    {
        auto* x = parent.createNewChildElement ("MIDI");
        x->setAttribute ("thru", thru.load());
        x->setAttribute ("sendFeedback", sendFeedback.load());
        x->setAttribute ("receiveProgram", receiveProgram.load());
        x->setAttribute ("sendProgram", sendProgram.load());
        x->setAttribute ("programChannel", programChannel.load());
        for (int i = 0; i < ids.size() && i < maxParams; ++i)
            if (map[(size_t) i].load() >= 0)
            {
                auto* e = x->createNewChildElement ("MAP");
                e->setAttribute ("param", ids[i]);
                e->setAttribute ("type", typeOf (map[(size_t) i]));
                e->setAttribute ("channel", channelOf (map[(size_t) i]));
                e->setAttribute ("number", numberOf (map[(size_t) i]));
            }
    }

    void readFrom (const juce::XmlElement* parent, const juce::StringArray& ids)
    {
        if (parent == nullptr) return;
        auto* x = parent->getChildByName ("MIDI");
        if (x == nullptr) return;
        thru           = x->getBoolAttribute ("thru", true);
        sendFeedback   = x->getBoolAttribute ("sendFeedback", true);
        receiveProgram = x->getBoolAttribute ("receiveProgram", true);
        sendProgram    = x->getBoolAttribute ("sendProgram", true);
        programChannel = juce::jlimit (0, 16, x->getIntAttribute ("programChannel", 0));
        for (auto& m : map) m = -1;
        for (auto* e : x->getChildWithTagNameIterator ("MAP"))
        {
            const int i = ids.indexOf (e->getStringAttribute ("param"));
            if (juce::isPositiveAndBelow (i, maxParams))
                map[(size_t) i] = pack (juce::jlimit (0, 1, e->getIntAttribute ("type")),
                                        juce::jlimit (1, 16, e->getIntAttribute ("channel", 1)),
                                        juce::jlimit (0, 127, e->getIntAttribute ("number")));
        }
    }
};
