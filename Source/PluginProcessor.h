#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ProstorEngine.h"
#include "MidiLearn.h"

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
}

class ProstorProcessor : public juce::AudioProcessor,
                         private juce::Timer
{
public:
    ProstorProcessor();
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
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorValueTreeState apvts;
    MidiLearn midiLearn;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void timerCallback() override;

    prostor::Engine engine;
    juce::AudioBuffer<float> scratch;
    juce::AudioProcessorParameter* bypassParam = nullptr;
    int currentProgram = 0;

    std::atomic<float>* pMode = nullptr; std::atomic<float>* pBlend = nullptr; std::atomic<float>* pPre = nullptr;
    std::atomic<float>* pDecay = nullptr; std::atomic<float>* pHi = nullptr; std::atomic<float>* pLo = nullptr;
    std::atomic<float>* pMod = nullptr; std::atomic<float>* pRate = nullptr; std::atomic<float>* pDtime = nullptr;
    std::atomic<float>* pFdbk = nullptr; std::atomic<float>* pBal = nullptr; std::atomic<float>* pDyn = nullptr;
    std::atomic<float>* pThresh = nullptr; std::atomic<float>* pRecov = nullptr; std::atomic<float>* pInfType = nullptr;
    std::atomic<float>* pInfinite = nullptr; std::atomic<float>* pBypass = nullptr; std::atomic<float>* pTrails = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProstorProcessor)
};
