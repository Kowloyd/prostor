#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace Palette
{
    const juce::Colour cashmere      { 0xffcdc4b9 };   // main enclosure (grey-leaning cashmere)
    const juce::Colour cashmereLight { 0xffe0d9d0 };
    const juce::Colour cashmereDark  { 0xffaea498 };
    const juce::Colour bronze        { 0xffa8743a };
    const juce::Colour bronzeLight   { 0xffd6a467 };
    const juce::Colour bronzeDark    { 0xff6e4720 };
    const juce::Colour ink           { 0xff121110 };   // all lettering
    const juce::Colour knob          { 0xff1a1817 };
    const juce::Colour ledRed        { 0xffe2412b };
    const juce::Colour ledAmber      { 0xffffa632 };
    const juce::Colour learn         { 0xffe8731c };
}

//==============================================================================
class PedalLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PedalLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
    int getSliderThumbRadius (juce::Slider&) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip,
                     const juce::Rectangle<float>& body) override;

    static juce::Font font (float size, bool bold = true);
};

//==============================================================================
/** Rotary knob / toggle / selector with right-click MIDI learn. */
class PedalControl : public juce::Slider
{
public:
    PedalControl (ProstorProcessor& p, const juce::String& paramID);
    void mouseDown (const juce::MouseEvent&) override;

    ProstorProcessor& proc;
    juce::String paramID;
    int learnIndex = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
class Footswitch : public juce::Component
{
public:
    enum class Kind { Toggle, Infinite };
    Footswitch (ProstorProcessor& p, const juce::String& paramID, Kind k);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isOn() const { return on; }

    ProstorProcessor& proc;
    int learnIndex = -1;

private:
    Kind kind;
    bool on = false, pressed = false, wasOnAtPress = false, ignoreUp = false;
    juce::uint32 downTime = 0;
    juce::ParameterAttachment attachment;
};

//==============================================================================
void showMidiLearnMenu (ProstorProcessor& proc, int paramIndex, juce::Component* target);

//==============================================================================
class PedalPanel : public juce::Component
{
public:
    static constexpr int W = 460, H = 860, kTop = 56;   // kTop: title band

    explicit PedalPanel (ProstorProcessor&);
    ~PedalPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();   // called by the editor timer

private:
    struct Labelled { std::unique_ptr<PedalControl> control; juce::String label; };

    PedalControl* addKnob (const juce::String& id, const juce::String& label, bool small);
    juce::Rectangle<float> modeLabelArea (int i) const;
    void drawScrew (juce::Graphics&, juce::Point<float>) const;
    void drawLed (juce::Graphics&, juce::Point<float>, juce::Colour, bool on) const;

    ProstorProcessor& proc;
    PedalLookAndFeel lnf;

    std::vector<Labelled> bigKnobs, smallKnobs;
    std::unique_ptr<PedalControl> modeSel, dynSw, infTypeSw, trailsSw;
    std::unique_ptr<Footswitch> bypassFs, infiniteFs;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::Rectangle<float> presetArea;
    juce::Image logo;
    int lastLearning = -2, lastProgram = -1, midiLedHold = 0;
    bool midiLedOn = false;
    juce::String lastStateKey;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalPanel)
};

//==============================================================================
class ProstorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ProstorEditor (ProstorProcessor&);
    ~ProstorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshNow() { panel.refresh(); }

private:
    void timerCallback() override;

    ProstorProcessor& proc;
    PedalPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProstorEditor)
};
