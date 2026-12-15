#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ProstorLookAndFeel.h"

//==============================================================================
/** What every MIDI-learnable control needs from the editor. */
class LearnHost
{
public:
    virtual ~LearnHost() = default;
    virtual void showControlMenu (const juce::String& paramID, juce::Component& source) = 0;
    virtual bool isLearnMode() const = 0;
    virtual void learnClicked (const juce::String& paramID) = 0;     // control clicked while in learn mode
    virtual bool isLearning (const juce::String& paramID) const = 0; // waiting for MIDI for this control
    virtual bool isMapped (const juce::String& paramID) const = 0;
    virtual int  pulsePhase() const = 0;
};

/** Handles right-click (menu) and learn-mode clicks; returns true if the click was consumed. */
bool interceptLearnClick (const juce::MouseEvent&, LearnHost&, const juce::String& paramID, juce::Component&);

/** Draws the "learning" pulse / "mapped" dot around a control. */
void drawLearnState (juce::Graphics&, juce::Rectangle<float> area, LearnHost&, const juce::String& paramID);

//==============================================================================
class LearnSlider : public juce::Slider
{
public:
    LearnSlider (LearnHost& h, const juce::String& id) : host (h), paramID (id) {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    LearnHost& host;
    juce::String paramID;
    bool consumed = false;
};

/** Black rotary knob with its printed name and a fixed value read-out underneath. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, LearnHost&, const juce::String& paramID, const juce::String& name);
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    LearnSlider slider;
    std::function<juce::String()> valueText;   // optional custom read-out

private:
    LearnHost& host;
    juce::String paramID, name;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** Base for controls bound to one parameter through a ParameterAttachment. */
class ParamControl : public juce::Component
{
public:
    ParamControl (juce::AudioProcessorValueTreeState&, LearnHost&, const juce::String& paramID);
    void mouseDown (const juce::MouseEvent&) override;
    void paintOverChildren (juce::Graphics&) override;

protected:
    virtual void clicked (const juce::MouseEvent&) = 0;
    float value() const { return current; }
    void set (float denormalisedValue) { attachment->setValueAsCompleteGesture (denormalisedValue); }

    juce::RangedAudioParameter& param;
    LearnHost& host;
    juce::String paramID;

private:
    float current = 0.0f;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

/** Row of buttons for a choice parameter (MODE, DYNAMICS). */
class Segmented : public ParamControl
{
public:
    Segmented (juce::AudioProcessorValueTreeState&, LearnHost&, const juce::String& paramID, juce::StringArray labels);
    void paint (juce::Graphics&) override;

private:
    void clicked (const juce::MouseEvent&) override;
    juce::StringArray labels;
};

/** Metal bat toggle switch with a label on each side (MONO/STEREO, FREE/SYNC, ...). */
class ToggleSwitch : public ParamControl
{
public:
    ToggleSwitch (juce::AudioProcessorValueTreeState&, LearnHost&, const juce::String& paramID,
                  juce::String offLabel, juce::String onLabel);
    void paint (juce::Graphics&) override;

private:
    void clicked (const juce::MouseEvent&) override;
    juce::String offLabel, onLabel;
};

/** Metal stomp footswitch with its LED and label (INFINITE, ON).
    holdIsMomentary: tap = latch on/off, hold = on only while held. */
class FootSwitch : public ParamControl
{
public:
    FootSwitch (juce::AudioProcessorValueTreeState&, LearnHost&, const juce::String& paramID,
                juce::String label, juce::Colour led, bool inverted, bool holdIsMomentary = false);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void clicked (const juce::MouseEvent&) override;
    juce::String label;
    juce::Colour led;
    bool inverted;   // ON switch: the parameter is "bypass", lit when bypass == 0
    bool momentary, pressed = false, wasOnAtPress = false;
    juce::uint32 downTime = 0;
};

//==============================================================================
class Led : public juce::Component
{
public:
    explicit Led (juce::Colour c) : colour (c) { setInterceptsMouseClicks (false, false); }
    void setLevel (float v) { if (std::abs (v - level) > 0.004f) { level = v; repaint(); } }
    float getLevel() const { return level; }
    void paint (juce::Graphics&) override;

private:
    juce::Colour colour;
    float level = 0.0f;
};

/** Small machined push button (preset arrows, BANK, SAVE, RANDOM, MIDI SETUP, SIZE). */
class MetalButton : public juce::Button
{
public:
    explicit MetalButton (const juce::String& buttonText) : Button (buttonText) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** Round push button with an LED ring (MIDI LEARN). */
class LearnButton : public juce::Button
{
public:
    LearnButton() : Button ("MIDI LEARN") {}
    bool active = false;
    float glow = 0.0f;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

//==============================================================================
/** Hardware-style preset display with RANDOM, BANK, arrows, SAVE and SAVE AS. */
class PresetBar : public juce::Component
{
public:
    PresetBar (ProstorProcessor&, ProstorLookAndFeel&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void tick();

private:
    void showMenu();
    void saveAs();
    void quickSave();
    void rename (int index);
    void confirmDelete (int index);
    void flash (const juce::String& message);

    ProstorProcessor& proc;
    ProstorLookAndFeel& lnf;
    MetalButton random { "RANDOM" }, bank { "BANK" }, prev { "<" }, next { ">" }, save { "SAVE" }, saveAsButton { "SAVE AS" };
    juce::Rectangle<int> display;
    bool userBank = false;
    juce::String flashText;
    int flashFrames = 0, loadFlash = 0, lastSaved = 0, lastPreset = -1;
};

//==============================================================================
class MainPanel : public juce::Component, public LearnHost
{
public:
    static constexpr int baseW = 1100, baseH = 760;

    MainPanel (ProstorProcessor&, ProstorLookAndFeel&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

    // LearnHost
    void showControlMenu (const juce::String& paramID, juce::Component& source) override;
    bool isLearnMode() const override { return learnMode; }
    void learnClicked (const juce::String& paramID) override;
    bool isLearning (const juce::String& paramID) const override;
    bool isMapped (const juce::String& paramID) const override;
    int  pulsePhase() const override { return pulse; }

    std::function<void (float)> onZoom;

private:
    void showMidiMenu();
    void showZoomMenu();
    void setLearnMode (bool);
    void drawSectionTitle (juce::Graphics&, juce::Rectangle<float> section, const juce::String& title);
    juce::String modCaption() const;

    ProstorProcessor& proc;
    ProstorLookAndFeel& lnf;
    juce::Image logo, texture;

    Knob blend, pre, decay, hi, lo, mod, rate, bal, dtime, division, fdbk, loCut, hiCut, thresh, recov;
    Segmented mode, dyn;
    ToggleSwitch stereo, sync, infType, trails;
    FootSwitch infiniteSwitch, onSwitch;
    PresetBar presetBar;
    Led midiInLed { Palette::ledMidi }, midiOutLed { Palette::ledMidi };
    LearnButton learnButton;
    MetalButton midiButton { "MIDI SETUP" }, zoomButton { "SIZE 100%" };

    juce::Rectangle<float> revSec, dampSec, modSec, delaySec, filterSec, dynSec;
    bool learnMode = false;
    uint32_t lastIn = 0, lastOut = 0;
    int pulse = 0, lastLearn = -2, lastMode = -1;
};

//==============================================================================
class ProstorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ProstorEditor (ProstorProcessor&);
    ~ProstorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void tickNow() { panel.tick(); }

private:
    void timerCallback() override { panel.tick(); }
    void applyZoom (float z);

    ProstorProcessor& proc;
    ProstorLookAndFeel lnf;
    MainPanel panel;
    // Deliberately no TooltipWindow and no slider pop-up bubbles: those were the
    // text that appeared over the knobs when the mouse moved across them.

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProstorEditor)
};
