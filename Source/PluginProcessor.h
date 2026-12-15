#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ProstorEngine.h"
#include "MidiControl.h"
#include "Presets.h"

#ifndef PROSTOR_SIDECHAIN_INPUT
 #define PROSTOR_SIDECHAIN_INPUT 0
#endif

namespace IDs
{
    inline const juce::String mode     { "mode" };
    inline const juce::String blend    { "blend" };
    inline const juce::String pre      { "pre" };
    inline const juce::String decay    { "decay" };
    inline const juce::String hi       { "hi" };
    inline const juce::String lo       { "lo" };
    inline const juce::String mod      { "mod" };
    inline const juce::String rate     { "rate" };
    inline const juce::String dtime    { "dtime" };
    inline const juce::String fdbk     { "fdbk" };
    inline const juce::String bal      { "bal" };
    inline const juce::String dyn      { "dyn" };
    inline const juce::String thresh   { "thresh" };
    inline const juce::String recov    { "recov" };
    inline const juce::String inftype  { "inftype" };
    inline const juce::String infinite { "infinite" };
    inline const juce::String bypass   { "bypass" };
    inline const juce::String trails   { "trails" };
    // v1.1
    inline const juce::String sync     { "sync" };
    inline const juce::String division { "division" };
    inline const juce::String stereo   { "stereo" };
    inline const juce::String loCut    { "locut" };
    inline const juce::String hiCut    { "hicut" };
}

struct Choices
{
    static const juce::StringArray& modes();
    static const juce::StringArray& divisions();
    static double divisionInQuarters (int index);
};

//==============================================================================
class ProstorProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    /** withSidechain: adds a side-chain input. Used by the "PROSTOR? MIDI" Audio Unit,
        which Logic loads as a MIDI-controlled effect on an instrument track and feeds
        the guitar through its Side Chain menu. Main and side-chain inputs are summed. */
    explicit ProstorProcessor (bool withSidechain = PROSTOR_SIDECHAIN_INPUT);
    ~ProstorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PROSTOR?"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }

    // host program list = the 20 factory presets (user presets live in the GUI browser)
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    /** Parameters that can be MIDI-learned, in a fixed order (index = MIDI slot). */
    static const juce::StringArray& learnableIDs();
    int learnIndexOf (const juce::String& paramID) const { return learnableIDs().indexOf (paramID); }

    /** RANDOM: new sound within musically useful, safe ranges (message thread). */
    void randomise (juce::Random& rng);
    void randomise() { juce::Random r; randomise (r); }

    juce::AudioProcessorValueTreeState apvts;
    MidiControl midi;
    std::unique_ptr<PresetManager> presets;

    // GUI zoom (0.5 .. 1.5), remembered per project and as the default for new instances
    std::atomic<float> zoom { 1.0f };
    void setZoom (float z);

    /** Global settings (zoom, MIDI map, MIDI options) shared by all instances. */
    void saveGlobalSettings();

    /** Loads a preset requested by MIDI Program Change (message thread; called by the timer). */
    void handlePendingProgramChange();

    std::atomic<double> hostBpm { 120.0 };
    std::atomic<float>  delayMsNow { 380.0f };   // for the GUI read-out when synced

private:
    static BusesProperties makeBuses (bool withSidechain);
    float currentDelayMs();
    void handleMidi (juce::MidiBuffer&);
    void setParamFromMidi (int index, float normalised);
    void timerCallback() override;
    static juce::File globalSettingsFile();
    void loadGlobalSettings();

    std::array<juce::RangedAudioParameter*, MidiControl::maxParams> learnParams {};
    std::array<bool, MidiControl::maxParams> movedByMidi {};
public:
    std::atomic<bool> resetMidiFeedback { false };   // set by the message thread, consumed by the audio thread
private:
    std::atomic<int> pendingProgram { -1 };
    int lastProgramSent = -1;
    juce::MidiBuffer midiOut;
    double currentSampleRate = 48000.0;
    double lastBpm = 120.0;

    prostor::Engine engine;
    juce::AudioBuffer<float> work;

    struct Raw
    {
        std::atomic<float>* mode {}; std::atomic<float>* blend {}; std::atomic<float>* pre {};
        std::atomic<float>* decay {}; std::atomic<float>* hi {}; std::atomic<float>* lo {};
        std::atomic<float>* mod {}; std::atomic<float>* rate {}; std::atomic<float>* dtime {};
        std::atomic<float>* fdbk {}; std::atomic<float>* bal {}; std::atomic<float>* dyn {};
        std::atomic<float>* thresh {}; std::atomic<float>* recov {}; std::atomic<float>* inftype {};
        std::atomic<float>* infinite {}; std::atomic<float>* bypass {}; std::atomic<float>* trails {};
        std::atomic<float>* sync {}; std::atomic<float>* division {}; std::atomic<float>* stereo {};
        std::atomic<float>* loCut {}; std::atomic<float>* hiCut {};
    } raw;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProstorProcessor)
};
