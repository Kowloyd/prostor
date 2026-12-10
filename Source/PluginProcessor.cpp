#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using APF = juce::AudioParameterFloat;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;

    // knob-style 0..10 readout
    juce::AudioParameterFloatAttributes knobAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v * 10.0f, 1); })
            .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 10.0f; });
    }

    juce::AudioParameterFloatAttributes msAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms"
                                                                                 : juce::String (v / 1000.0f, 2) + " s"; });
    }

    juce::AudioParameterFloatAttributes pctAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
    }

    juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }

    //==========================================================================
    struct Preset
    {
        const char* name;
        int mode; float blend, pre, decay, hi, lo, mod, rate, dtime, fdbk, bal;
        int dyn; float thresh, recov;
    };

    // blend/decay/hi/lo/mod/rate/fdbk/bal are 0..1
    const Preset presets[] =
    {
        { "Small Room",        0, 0.30f,   5.0f, 0.35f, 0.65f, 0.70f, 0.15f, 0.35f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Concert Hall",      1, 0.35f,  20.0f, 0.55f, 0.55f, 0.65f, 0.30f, 0.40f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Stone Cathedral",   2, 0.45f,  35.0f, 0.70f, 0.50f, 0.60f, 0.35f, 0.25f,  450.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Gated 80s",         3, 0.40f,   0.0f, 0.45f, 0.70f, 0.75f, 0.10f, 0.40f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Reverse Swell",     4, 0.50f,   0.0f, 0.55f, 0.65f, 0.60f, 0.30f, 0.40f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Bright Plate",      5, 0.30f,  12.0f, 0.45f, 0.80f, 0.55f, 0.25f, 0.45f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Surf Spring",       6, 0.40f,   0.0f, 0.50f, 0.55f, 0.55f, 0.00f, 0.50f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Grain Ghosts",      7, 0.45f,  10.0f, 0.65f, 0.55f, 0.60f, 0.25f, 0.30f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Grain Cloud",       7, 0.55f,  20.0f, 0.80f, 0.60f, 0.60f, 0.90f, 0.55f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Ducked Hall+Delay", 1, 0.45f,  15.0f, 0.60f, 0.55f, 0.60f, 0.30f, 0.40f,  420.0f, 0.40f, 0.50f, 0, -26.0f, 450.0f },
        { "Ambient Wash",      2, 0.60f,  60.0f, 0.90f, 0.45f, 0.55f, 0.60f, 0.20f,  600.0f, 0.55f, 0.35f, 2, -40.0f, 900.0f },
        { "Tremolo Spring",    6, 0.35f,   0.0f, 0.40f, 0.50f, 0.50f, 0.60f, 0.45f,  380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ProstorProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto pid = [] (const juce::String& id) { return juce::ParameterID { id, 1 }; };

    p.push_back (std::make_unique<APC> (pid (IDs::mode), "Mode",
        juce::StringArray { "Room", "Hall", "Cathedral", "Gated", "Reverse", "Plate", "Spring", "Grain" }, 1));
    p.push_back (std::make_unique<APF> (pid (IDs::blend), "Blend", juce::NormalisableRange<float> (0.0f, 1.0f), 0.35f, pctAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::pre), "Pre-Delay", skewed (0.0f, 500.0f, 60.0f), 20.0f, msAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::decay), "Decay", juce::NormalisableRange<float> (0.0f, 1.0f), 0.55f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::hi), "Hi", juce::NormalisableRange<float> (0.0f, 1.0f), 0.6f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::lo), "Lo", juce::NormalisableRange<float> (0.0f, 1.0f), 0.65f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::mod), "Mod", juce::NormalisableRange<float> (0.0f, 1.0f), 0.3f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::rate), "Rate", juce::NormalisableRange<float> (0.0f, 1.0f), 0.4f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::dtime), "Delay Time", skewed (10.0f, 2000.0f, 400.0f), 380.0f, msAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::fdbk), "Feedback", juce::NormalisableRange<float> (0.0f, 1.0f), 0.3f, pctAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::bal), "Balance", juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            if (v < 0.01f) return juce::String ("Reverb");
            if (v > 0.99f) return juce::String ("Delay");
            return juce::String (juce::roundToInt ((1.0f - v) * 100.0f)) + "/" + juce::String (juce::roundToInt (v * 100.0f));
        })));
    p.push_back (std::make_unique<APC> (pid (IDs::dyn), "Dynamics", juce::StringArray { "Duck", "Off", "Expand" }, 1));
    p.push_back (std::make_unique<APF> (pid (IDs::thresh), "Threshold", juce::NormalisableRange<float> (-60.0f, 0.0f), -24.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<APF> (pid (IDs::recov), "Recovery", skewed (20.0f, 2000.0f, 300.0f), 300.0f, msAttr()));
    p.push_back (std::make_unique<APC> (pid (IDs::inftype), "Infinite Type", juce::StringArray { "Freeze", "Sustain" }, 0));
    p.push_back (std::make_unique<APB> (pid (IDs::infinite), "Infinite", false));
    p.push_back (std::make_unique<APB> (pid (IDs::bypass), "Bypass", false));
    p.push_back (std::make_unique<APB> (pid (IDs::trails), "Trails", true));

    return { p.begin(), p.end() };
}

//==============================================================================
ProstorProcessor::ProstorProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PROSTOR", createLayout())
{
    pMode = apvts.getRawParameterValue (IDs::mode);         pBlend = apvts.getRawParameterValue (IDs::blend);
    pPre = apvts.getRawParameterValue (IDs::pre);           pDecay = apvts.getRawParameterValue (IDs::decay);
    pHi = apvts.getRawParameterValue (IDs::hi);             pLo = apvts.getRawParameterValue (IDs::lo);
    pMod = apvts.getRawParameterValue (IDs::mod);           pRate = apvts.getRawParameterValue (IDs::rate);
    pDtime = apvts.getRawParameterValue (IDs::dtime);       pFdbk = apvts.getRawParameterValue (IDs::fdbk);
    pBal = apvts.getRawParameterValue (IDs::bal);           pDyn = apvts.getRawParameterValue (IDs::dyn);
    pThresh = apvts.getRawParameterValue (IDs::thresh);     pRecov = apvts.getRawParameterValue (IDs::recov);
    pInfType = apvts.getRawParameterValue (IDs::inftype);   pInfinite = apvts.getRawParameterValue (IDs::infinite);
    pBypass = apvts.getRawParameterValue (IDs::bypass);     pTrails = apvts.getRawParameterValue (IDs::trails);

    bypassParam = apvts.getParameter (IDs::bypass);

    juce::Array<juce::RangedAudioParameter*> list;
    for (auto* id : { &IDs::mode, &IDs::blend, &IDs::pre, &IDs::decay, &IDs::hi, &IDs::lo, &IDs::mod, &IDs::rate,
                      &IDs::dtime, &IDs::fdbk, &IDs::bal, &IDs::dyn, &IDs::thresh, &IDs::recov, &IDs::inftype,
                      &IDs::infinite, &IDs::bypass, &IDs::trails })
        list.add (apvts.getParameter (*id));
    midiLearn.setParameters (list);

    startTimerHz (100);
}

ProstorProcessor::~ProstorProcessor() { stopTimer(); }

//==============================================================================
void ProstorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    scratch.setSize (2, juce::jmax (1, samplesPerBlock));
    prostor::Params p;
    p.mode = (int) pMode->load();
    engine.setParams (p);
    engine.prepare (sampleRate);
}

bool ProstorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    if (in  != juce::AudioChannelSet::stereo() && in  != juce::AudioChannelSet::mono()) return false;
    return ! (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono());
}

void ProstorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    midiLearn.processMidi (midi);
    midi.clear();

    prostor::Params p;
    p.mode       = (int) pMode->load();
    p.blend      = pBlend->load();
    p.preMs      = pPre->load();
    p.decay      = pDecay->load();
    p.hi         = pHi->load();
    p.lo         = pLo->load();
    p.mod        = pMod->load();
    p.rate       = pRate->load();
    p.delayMs    = pDtime->load();
    p.feedback   = pFdbk->load();
    p.balance    = pBal->load();
    p.dynMode    = (int) pDyn->load();
    p.threshDb   = pThresh->load();
    p.recoveryMs = pRecov->load();
    p.infType    = (int) pInfType->load();
    p.infinite   = pInfinite->load() > 0.5f;
    p.bypass     = pBypass->load() > 0.5f;
    p.trails     = pTrails->load() > 0.5f;
    engine.setParams (p);

    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels();
    const int outCh = getTotalNumOutputChannels();

    if (scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);

    // mono or stereo in -> stereo processing
    scratch.copyFrom (0, 0, buffer, 0, 0, n);
    scratch.copyFrom (1, 0, buffer, inCh > 1 ? 1 : 0, 0, n);

    engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n);

    if (outCh >= 2)
    {
        buffer.copyFrom (0, 0, scratch, 0, 0, n);
        buffer.copyFrom (1, 0, scratch, 1, 0, n);
        for (int c = 2; c < outCh; ++c) buffer.clear (c, 0, n);
    }
    else
    {
        buffer.copyFrom (0, 0, scratch.getReadPointer (0), n, 0.5f);
        buffer.addFrom  (0, 0, scratch.getReadPointer (1), n, 0.5f);
    }
}

void ProstorProcessor::timerCallback()
{
    const int program = midiLearn.applyPending();
    if (program >= 0 && program < getNumPrograms())
    {
        setCurrentProgram (program);
        updateHostDisplay (ChangeDetails().withProgramChanged (true));
    }
}

//==============================================================================
int ProstorProcessor::getNumPrograms() { return numPresets; }

const juce::String ProstorProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? juce::String (presets[index].name) : juce::String();
}

void ProstorProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentProgram = index;
    const auto& pr = presets[index];

    auto set = [this] (const juce::String& id, float plainValue)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
            prm->endChangeGesture();
        }
    };

    set (IDs::mode, (float) pr.mode);   set (IDs::blend, pr.blend); set (IDs::pre, pr.pre);
    set (IDs::decay, pr.decay);         set (IDs::hi, pr.hi);       set (IDs::lo, pr.lo);
    set (IDs::mod, pr.mod);             set (IDs::rate, pr.rate);   set (IDs::dtime, pr.dtime);
    set (IDs::fdbk, pr.fdbk);           set (IDs::bal, pr.bal);     set (IDs::dyn, (float) pr.dyn);
    set (IDs::thresh, pr.thresh);       set (IDs::recov, pr.recov);
}

//==============================================================================
void ProstorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    xml->setAttribute ("program", currentProgram);
    xml->addChildElement (midiLearn.toXml().release());
    copyXmlToBinary (*xml, destData);
}

void ProstorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    midiLearn.fromXml (xml->getChildByName ("MIDILEARN"));
    currentProgram = xml->getIntAttribute ("program", 0);

    if (auto* ml = xml->getChildByName ("MIDILEARN"))
        xml->removeChildElement (ml, true);

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessorEditor* ProstorProcessor::createEditor() { return new ProstorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ProstorProcessor(); }
