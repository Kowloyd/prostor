#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

/**
    MIDI learn: right-click any control -> "MIDI Learn", move a knob/pedal on your
    controller, done. Mappings are saved with the plugin state.

    Thread model: the audio thread reads CCs, writes learned mappings into atomics
    and pushes value changes into a lock-free FIFO; the message thread applies them
    to the parameters (so the host sees proper automation gestures).
*/
class MidiLearn
{
public:
    static constexpr int kNone = -1;
    static constexpr int kProgramChangeBase = -1000;

    MidiLearn()
    {
        for (auto& c : ccToParam) c.store (kNone);
    }

    void setParameters (juce::Array<juce::RangedAudioParameter*> p) { params = std::move (p); }
    const juce::Array<juce::RangedAudioParameter*>& getParameters() const { return params; }

    int indexOf (const juce::String& paramID) const
    {
        for (int i = 0; i < params.size(); ++i)
            if (params[i]->getParameterID() == paramID) return i;
        return kNone;
    }

    //== message thread =========================================================
    void startLearning (int paramIndex) { learning.store (paramIndex); }
    void cancelLearning()               { learning.store (kNone); }
    int  getLearningIndex() const       { return learning.load(); }
    bool consumeActivity()              { return activity.exchange (false); }

    void clearMapping (int paramIndex)
    {
        for (auto& c : ccToParam)
            if (c.load() == paramIndex) c.store (kNone);
    }

    void clearAll() { for (auto& c : ccToParam) c.store (kNone); }

    int ccForParam (int paramIndex) const
    {
        for (int cc = 0; cc < 128; ++cc)
            if (ccToParam[(size_t) cc].load() == paramIndex) return cc;
        return kNone;
    }

    /** Applies queued CC values; call from a message-thread timer.
        Returns program numbers requested via Program Change (or -1). */
    int applyPending()
    {
        int program = -1;
        int start1, size1, start2, size2;
        const int ready = fifo.getNumReady();
        if (ready <= 0) return program;

        fifo.prepareToRead (ready, start1, size1, start2, size2);
        auto handle = [&] (int start, int size)
        {
            for (int i = 0; i < size; ++i)
            {
                const auto& e = slots[(size_t) (start + i)];
                if (e.index <= kProgramChangeBase) { program = kProgramChangeBase - e.index; continue; }
                if (auto* p = params[e.index])
                {
                    if (std::abs (p->getValue() - e.value) < 1.0e-6f) continue;
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (e.value);
                    p->endChangeGesture();
                }
            }
        };
        handle (start1, size1);
        handle (start2, size2);
        fifo.finishedRead (size1 + size2);
        return program;
    }

    //== audio thread ===========================================================
    void processMidi (const juce::MidiBuffer& midi)
    {
        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            if (msg.isController() || msg.isProgramChange()) activity.store (true);

            if (msg.isProgramChange())
            {
                push (kProgramChangeBase - msg.getProgramChangeNumber(), 0.0f);
                continue;
            }
            if (! msg.isController()) continue;

            const int cc = msg.getControllerNumber();
            const int value = msg.getControllerValue();

            const int learnIdx = learning.load();
            if (learnIdx >= 0 && learnIdx < params.size())
            {
                for (auto& c : ccToParam)
                    if (c.load() == learnIdx) c.store (kNone);   // one CC per parameter
                ccToParam[(size_t) cc].store (learnIdx);
                learning.store (kNone);
            }

            const int idx = ccToParam[(size_t) cc].load();
            if (idx < 0 || idx >= params.size()) continue;

            auto* p = params[idx];
            float norm = (float) value / 127.0f;
            if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr)
                norm = value >= 64 ? 1.0f : 0.0f;          // footswitch-style CC
            push (idx, norm);
        }
    }

    //== state ==================================================================
    std::unique_ptr<juce::XmlElement> toXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("MIDILEARN");
        for (int cc = 0; cc < 128; ++cc)
        {
            const int idx = ccToParam[(size_t) cc].load();
            if (idx >= 0 && idx < params.size())
            {
                auto* e = xml->createNewChildElement ("MAP");
                e->setAttribute ("cc", cc);
                e->setAttribute ("param", params[idx]->getParameterID());
            }
        }
        return xml;
    }

    void fromXml (const juce::XmlElement* xml)
    {
        if (xml == nullptr || ! xml->hasTagName ("MIDILEARN")) return;
        clearAll();
        for (auto* e : xml->getChildWithTagNameIterator ("MAP"))
        {
            const int cc = e->getIntAttribute ("cc", -1);
            const int idx = indexOf (e->getStringAttribute ("param"));
            if (cc >= 0 && cc < 128 && idx >= 0) ccToParam[(size_t) cc].store (idx);
        }
    }

private:
    struct Entry { int index = 0; float value = 0.0f; };

    void push (int index, float value)
    {
        int start1, size1, start2, size2;
        fifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)      slots[(size_t) start1] = { index, value };
        else if (size2 > 0) slots[(size_t) start2] = { index, value };
        fifo.finishedWrite (size1 + size2);
    }

    juce::Array<juce::RangedAudioParameter*> params;
    std::array<std::atomic<int>, 128> ccToParam;
    std::atomic<int> learning { kNone };
    std::atomic<bool> activity { false };

    static constexpr int kFifoSize = 1024;
    juce::AbstractFifo fifo { kFifoSize };
    std::array<Entry, kFifoSize> slots {};
};
