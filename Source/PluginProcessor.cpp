#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
const StringArray& Choices::modes()
{
    static const StringArray s { "Room", "Hall", "Cathedral", "Gated", "Reverse", "Plate", "Spring", "Grain" };
    return s;
}

const StringArray& Choices::divisions()
{
    static const StringArray s { "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T",
                                 "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2.", "1/1" };
    return s;
}

double Choices::divisionInQuarters (int i)
{
    static const double q[] { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0,
                              0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0 };
    return q[jlimit (0, 13, i)];
}

//==============================================================================
namespace
{
    using APF = AudioParameterFloat;
    using APC = AudioParameterChoice;
    using APB = AudioParameterBool;
    using A   = AudioParameterFloatAttributes;

    // knob-style 0..10 read-out
    A knobAttr()
    {
        return A().withStringFromValueFunction ([] (float v, int) { return String (v * 10.0f, 1); })
                  .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 10.0f; });
    }

    A msAttr()
    {
        return A().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
            { return v < 1000.0f ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s"; });
    }

    A pctAttr()
    {
        return A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    }

    NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }
}

AudioProcessorValueTreeState::ParameterLayout ProstorProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pid = [] (const String& id, int version = 1) { return ParameterID { id, version }; };

    p.push_back (std::make_unique<APC> (pid (IDs::mode), "Mode", Choices::modes(), 1));
    p.push_back (std::make_unique<APF> (pid (IDs::blend), "Blend", NormalisableRange<float> (0.0f, 1.0f), 0.35f, pctAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::pre), "Pre-Delay", skewed (0.0f, 500.0f, 60.0f), 20.0f, msAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::decay), "Decay", NormalisableRange<float> (0.0f, 1.0f), 0.55f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::hi), "Hi Damping", NormalisableRange<float> (0.0f, 1.0f), 0.6f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::lo), "Lo Damping", NormalisableRange<float> (0.0f, 1.0f), 0.65f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::mod), "Mod", NormalisableRange<float> (0.0f, 1.0f), 0.3f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::rate), "Rate", NormalisableRange<float> (0.0f, 1.0f), 0.4f, knobAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::dtime), "Delay Time", skewed (10.0f, 2000.0f, 400.0f), 380.0f, msAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::fdbk), "Feedback", NormalisableRange<float> (0.0f, 1.0f), 0.3f, pctAttr()));
    p.push_back (std::make_unique<APF> (pid (IDs::bal), "Balance", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        A().withStringFromValueFunction ([] (float v, int)
        {
            if (v < 0.01f) return String ("Reverb");
            if (v > 0.99f) return String ("Delay");
            return String (roundToInt ((1.0f - v) * 100.0f)) + " / " + String (roundToInt (v * 100.0f));
        })));
    p.push_back (std::make_unique<APC> (pid (IDs::dyn), "Dynamics", StringArray { "Duck", "Off", "Expand" }, 1));
    p.push_back (std::make_unique<APF> (pid (IDs::thresh), "Threshold", NormalisableRange<float> (-60.0f, 0.0f), -24.0f,
        A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<APF> (pid (IDs::recov), "Recovery", skewed (20.0f, 2000.0f, 300.0f), 300.0f, msAttr()));
    p.push_back (std::make_unique<APC> (pid (IDs::inftype), "Infinite Type", StringArray { "Freeze", "Sustain" }, 0));
    p.push_back (std::make_unique<APB> (pid (IDs::infinite), "Infinite", false));
    p.push_back (std::make_unique<APB> (pid (IDs::bypass), "Bypass", false));
    p.push_back (std::make_unique<APB> (pid (IDs::trails), "Trails", true));

    // v1.1: tempo sync, mono / stereo, wet filters
    p.push_back (std::make_unique<APB> (pid (IDs::sync, 2), "Tempo Sync", false));
    p.push_back (std::make_unique<APC> (pid (IDs::division, 2), "Delay Division", Choices::divisions(), 8));
    p.push_back (std::make_unique<APB> (pid (IDs::stereo, 2), "Stereo", true,
        AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool v, int) { return v ? String ("Stereo") : String ("Mono"); })));
    p.push_back (std::make_unique<APF> (pid (IDs::loCut, 2), "Lo Cut", NormalisableRange<float> (20.0f, 1000.0f, 0.0f, 0.4f), 20.0f,
        A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int)
            { return v <= 20.5f ? String ("OFF") : String (roundToInt (v)) + " Hz"; })));
    p.push_back (std::make_unique<APF> (pid (IDs::hiCut, 2), "Hi Cut", NormalisableRange<float> (1000.0f, 20000.0f, 0.0f, 0.4f), 20000.0f,
        A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int)
            { return v >= 19950.0f ? String ("OFF") : (v < 10000.0f ? String (v / 1000.0f, 1) : String (roundToInt (v / 1000.0f))) + " kHz"; })));

    return { p.begin(), p.end() };
}

const StringArray& ProstorProcessor::learnableIDs()
{
    static const StringArray ids { IDs::mode, IDs::blend, IDs::pre, IDs::decay, IDs::hi, IDs::lo, IDs::mod, IDs::rate,
                                   IDs::dtime, IDs::fdbk, IDs::bal, IDs::dyn, IDs::thresh, IDs::recov, IDs::inftype,
                                   IDs::infinite, IDs::bypass, IDs::trails, IDs::sync, IDs::division, IDs::stereo,
                                   IDs::loCut, IDs::hiCut };
    return ids;
}

//==============================================================================
AudioProcessor::BusesProperties ProstorProcessor::makeBuses (bool withSidechain)
{
    auto b = BusesProperties()
                 .withInput  ("Input",  AudioChannelSet::stereo(), true)
                 .withOutput ("Output", AudioChannelSet::stereo(), true);
    if (withSidechain)
        b = b.withInput ("Sidechain", AudioChannelSet::stereo(), true);
    return b;
}

ProstorProcessor::ProstorProcessor (bool withSidechain)
    : AudioProcessor (makeBuses (withSidechain)),
      apvts (*this, nullptr, "PROSTOR", createLayout())
{
    auto get = [this] (const String& id) { return apvts.getRawParameterValue (id); };
    raw.mode = get (IDs::mode);       raw.blend = get (IDs::blend);     raw.pre = get (IDs::pre);
    raw.decay = get (IDs::decay);     raw.hi = get (IDs::hi);           raw.lo = get (IDs::lo);
    raw.mod = get (IDs::mod);         raw.rate = get (IDs::rate);       raw.dtime = get (IDs::dtime);
    raw.fdbk = get (IDs::fdbk);       raw.bal = get (IDs::bal);         raw.dyn = get (IDs::dyn);
    raw.thresh = get (IDs::thresh);   raw.recov = get (IDs::recov);     raw.inftype = get (IDs::inftype);
    raw.infinite = get (IDs::infinite); raw.bypass = get (IDs::bypass); raw.trails = get (IDs::trails);
    raw.sync = get (IDs::sync);       raw.division = get (IDs::division); raw.stereo = get (IDs::stereo);
    raw.loCut = get (IDs::loCut);     raw.hiCut = get (IDs::hiCut);

    for (int i = 0; i < learnableIDs().size(); ++i)
        learnParams[(size_t) i] = apvts.getParameter (learnableIDs()[i]);

    presets = std::make_unique<PresetManager> (apvts);
    presets->onPresetLoaded = [this] { updateHostDisplay (ChangeDetails().withProgramChanged (true)); };
    loadGlobalSettings();
    startTimerHz (20);
}

ProstorProcessor::~ProstorProcessor()
{
    stopTimer();
}

//==============================================================================
// MIDI (audio thread)
//==============================================================================
void ProstorProcessor::setParamFromMidi (int index, float norm)
{
    auto* p = learnParams[(size_t) index];
    if (p == nullptr) return;
    if (auto* c = dynamic_cast<AudioParameterChoice*> (p))
        norm = c->convertTo0to1 ((float) roundToInt (norm * (float) (c->choices.size() - 1)));
    else if (dynamic_cast<AudioParameterBool*> (p) != nullptr)
        norm = norm >= 0.5f ? 1.0f : 0.0f;
    if (std::abs (p->getValue() - norm) > 1.0e-6f)
        p->setValueNotifyingHost (norm);
    movedByMidi[(size_t) index] = true;
}

void ProstorProcessor::handleMidi (MidiBuffer& midiMessages)
{
    midiOut.clear();
    movedByMidi.fill (false);
    if (resetMidiFeedback.exchange (false))
        midi.lastSent.fill (-1);
    const int numLearn = learnableIDs().size();

    for (const auto meta : midiMessages)
    {
        const auto msg = meta.getMessage();
        midi.inCount.fetch_add (1, std::memory_order_relaxed);

        if (midi.thru.load())
            midiOut.addEvent (msg, meta.samplePosition);

        const int ch = msg.getChannel();
        const bool isCC   = msg.isController();
        const bool isNote = msg.isNoteOn();

        // ---- MIDI learn: the next CC / note is assigned to the waiting control
        const int learn = midi.learnIndex.load();
        if (learn >= 0 && (isCC || isNote))
        {
            midi.assign (learn, MidiControl::pack (isCC ? MidiControl::CC : MidiControl::Note, ch,
                                                   isCC ? msg.getControllerNumber() : msg.getNoteNumber()));
            midi.learnIndex = -1;
            midi.lastSent[(size_t) learn] = -1;
            continue;
        }

        if (isCC || isNote)
        {
            const int key = MidiControl::pack (isCC ? MidiControl::CC : MidiControl::Note, ch,
                                               isCC ? msg.getControllerNumber() : msg.getNoteNumber());
            for (int i = 0; i < numLearn; ++i)
            {
                if (midi.map[(size_t) i].load() != key) continue;
                if (isCC)
                {
                    setParamFromMidi (i, (float) msg.getControllerValue() / 127.0f);
                }
                else if (auto* p = learnParams[(size_t) i])
                {
                    if (dynamic_cast<AudioParameterBool*> (p) != nullptr)
                        setParamFromMidi (i, p->getValue() > 0.5f ? 0.0f : 1.0f);  // a note toggles a switch
                    else
                        setParamFromMidi (i, (float) msg.getVelocity() / 127.0f);
                }
            }
        }
        else if (msg.isProgramChange() && midi.receiveProgram.load())
        {
            const int pc = midi.programChannel.load();
            if (pc == 0 || pc == ch)
                pendingProgram = msg.getProgramChangeNumber();   // loaded on the message thread
        }
    }

    // ---- MIDI out: CC feedback for learned controls (controller LEDs / motor faders follow)
    if (midi.sendFeedback.load())
    {
        for (int i = 0; i < numLearn; ++i)
        {
            const int m = midi.map[(size_t) i].load();
            auto* p = learnParams[(size_t) i];
            if (m < 0 || p == nullptr || MidiControl::typeOf (m) != MidiControl::CC) continue;
            const int v = roundToInt (p->getValue() * 127.0f);
            auto& last = midi.lastSent[(size_t) i];
            if (v != last)
            {
                if (! movedByMidi[(size_t) i] && last >= 0)
                    midiOut.addEvent (MidiMessage::controllerEvent (MidiControl::channelOf (m), MidiControl::numberOf (m), v), 0);
                last = v;
            }
        }
    }

    // ---- MIDI out: Program Change when a preset was loaded
    if (midi.sendProgram.load())
    {
        const int prog = presets != nullptr ? presets->programChangedTo.exchange (-1) : -1;
        if (prog >= 0 && prog < 128 && prog != lastProgramSent)
        {
            const int pc = midi.programChannel.load();
            midiOut.addEvent (MidiMessage::programChange (pc == 0 ? 1 : pc, prog), 0);
            lastProgramSent = prog;
        }
        else if (prog >= 0)
            lastProgramSent = prog;
    }

    if (! midiOut.isEmpty())
        midi.outCount.fetch_add (1, std::memory_order_relaxed);

    midiMessages.swapWith (midiOut);
}

void ProstorProcessor::handlePendingProgramChange()
{
    const int pc = pendingProgram.exchange (-1);
    if (pc >= 0 && presets != nullptr && pc < presets->numTotal())
    {
        presets->load (pc);
        presets->programChangedTo = -1;   // don't echo a Program Change we just received
    }
}

void ProstorProcessor::timerCallback()
{
    handlePendingProgramChange();

    if (midi.mapChanged.exchange (false))
        saveGlobalSettings();
}

//==============================================================================
// RANDOM
//==============================================================================
void ProstorProcessor::randomise (Random& r)
{
    auto u = [&r] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    std::map<String, float> v;

    const int m = r.nextInt (8);
    v[IDs::mode]  = (float) m;
    v[IDs::blend] = u (0.28f, 0.60f);                                  // always clearly audible, never all-wet
    v[IDs::pre]   = r.nextFloat() < 0.5f ? u (0.0f, 25.0f) : u (25.0f, 140.0f);
    v[IDs::decay] = m == prostor::Cathedral ? u (0.20f, 0.80f) : u (0.25f, 0.85f);
    v[IDs::hi]    = u (0.35f, 0.90f);
    v[IDs::lo]    = u (0.40f, 0.90f);
    v[IDs::mod]   = u (0.00f, 0.75f);
    v[IDs::rate]  = u (0.10f, 0.70f);

    const bool withDelay = r.nextFloat() < 0.4f;
    v[IDs::bal]   = withDelay ? u (0.25f, 0.60f) : 0.0f;
    v[IDs::dtime] = u (120.0f, 750.0f);
    v[IDs::fdbk]  = u (0.10f, 0.60f);                                  // no runaway feedback
    v[IDs::loCut] = r.nextFloat() < 0.5f ? 20.0f : u (40.0f, 250.0f);
    v[IDs::hiCut] = r.nextFloat() < 0.5f ? 20000.0f : u (5000.0f, 16000.0f);
    v[IDs::dyn]   = 1.0f;                                              // dynamics off: the result is heard at once
    // not touched: bypass, infinite, trails, mono/stereo, tempo sync + division,
    // infinite type, dynamics threshold/recovery, MIDI settings, preset names

    presets->applyValues (v);
    presets->markDirty();
    if (presets->onChange) presets->onChange();
}

//==============================================================================
// global settings
//==============================================================================
File ProstorProcessor::globalSettingsFile()
{
    auto dir = File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("fiftyONE3").getChildFile ("PROSTOR");
    dir.createDirectory();
    return dir.getChildFile ("settings.xml");
}

void ProstorProcessor::loadGlobalSettings()
{
    if (auto xml = parseXML (globalSettingsFile()))
    {
        zoom = (float) jlimit (0.5, 1.5, xml->getDoubleAttribute ("zoom", 1.0));
        midi.readFrom (xml.get(), learnableIDs());
    }
}

void ProstorProcessor::saveGlobalSettings()
{
    XmlElement xml ("PROSTOR_SETTINGS");
    xml.setAttribute ("zoom", (double) zoom.load());
    midi.writeTo (xml, learnableIDs());
    xml.writeTo (globalSettingsFile());
}

void ProstorProcessor::setZoom (float z)
{
    zoom = jlimit (0.5f, 1.5f, z);
    saveGlobalSettings();
}

//==============================================================================
bool ProstorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    if (in  != AudioChannelSet::stereo() && in  != AudioChannelSet::mono()) return false;
    if (in == AudioChannelSet::stereo() && out == AudioChannelSet::mono()) return false;

    for (int i = 1; i < layouts.inputBuses.size(); ++i)
    {
        const auto sc = layouts.getChannelSet (true, i);
        if (! sc.isDisabled() && sc != AudioChannelSet::mono() && sc != AudioChannelSet::stereo()) return false;
    }
    return layouts.inputBuses.size() <= 2 && layouts.outputBuses.size() == 1;
}

float ProstorProcessor::currentDelayMs()
{
    float ms = raw.dtime->load();
    if (raw.sync->load() > 0.5f)
    {
        // host tempo, read every block (follows tempo changes and automation);
        // if the host reports none (e.g. stopped in some hosts) keep the last one
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    if (*b > 0.0)
                        lastBpm = jlimit (20.0, 400.0, *b);
        hostBpm.store (lastBpm);
        ms = (float) (Choices::divisionInQuarters ((int) raw.division->load()) * 60000.0 / lastBpm);
    }
    ms = jlimit (10.0f, prostor::kMaxDelayMs, ms);
    delayMsNow.store (ms, std::memory_order_relaxed);
    return ms;
}

void ProstorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    work.setSize (2, jmax (samplesPerBlock, 8192), false, true, false);   // never allocate in processBlock
    midiOut.ensureSize (8192);

    prostor::Params p;
    p.mode = (int) raw.mode->load();
    p.stereo = raw.stereo->load() > 0.5f;
    p.loCutHz = raw.loCut->load();
    p.hiCutHz = raw.hiCut->load();
    p.blend = raw.blend->load();
    p.bypass = raw.bypass->load() > 0.5f;
    p.delayMs = currentDelayMs();
    engine.setParams (p);
    engine.prepare (currentSampleRate);
}

void ProstorProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midiMessages)
{
    ScopedNoDenormals noDenormals;
    handleMidi (midiMessages);   // MIDI first, so learned controls act in this block

    const int n = buffer.getNumSamples();
    auto mainIn  = getBusBuffer (buffer, true, 0);
    auto mainOut = getBusBuffer (buffer, false, 0);
    const bool hasSide = getBusCount (true) > 1 && getBus (true, 1)->isEnabled()
                         && getBus (true, 1)->getNumberOfChannels() > 0;
    auto side = hasSide ? getBusBuffer (buffer, true, 1) : AudioBuffer<float>();
    const int numIn   = mainIn.getNumChannels();
    const int numSide = hasSide ? side.getNumChannels() : 0;
    const int numOut  = mainOut.getNumChannels();

    if (work.getNumSamples() < n)            // host sent a bigger block than promised
        work.setSize (2, n, false, false, true);

    // a mono bus feeds both channels; main and side-chain inputs are summed
    float* L = work.getWritePointer (0);
    float* R = work.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        float l = 0.0f, r = 0.0f;
        if (numIn > 0)   { l = mainIn.getSample (0, i); r = numIn > 1 ? mainIn.getSample (1, i) : l; }
        if (numSide > 0) { const float a = side.getSample (0, i); l += a; r += numSide > 1 ? side.getSample (1, i) : a; }
        L[i] = l; R[i] = r;
    }

    prostor::Params p;
    p.mode       = (int) raw.mode->load();
    p.blend      = raw.blend->load();
    p.preMs      = raw.pre->load();
    p.decay      = raw.decay->load();
    p.hi         = raw.hi->load();
    p.lo         = raw.lo->load();
    p.mod        = raw.mod->load();
    p.rate       = raw.rate->load();
    p.delayMs    = currentDelayMs();
    p.feedback   = raw.fdbk->load();
    p.balance    = raw.bal->load();
    p.dynMode    = (int) raw.dyn->load();
    p.threshDb   = raw.thresh->load();
    p.recoveryMs = raw.recov->load();
    p.infType    = (int) raw.inftype->load();
    p.infinite   = raw.infinite->load() > 0.5f;
    p.bypass     = raw.bypass->load() > 0.5f;
    p.trails     = raw.trails->load() > 0.5f;
    p.stereo     = raw.stereo->load() > 0.5f;
    p.loCutHz    = raw.loCut->load();
    p.hiCutHz    = raw.hiCut->load();
    engine.setParams (p);
    engine.process (L, R, n);

    if (numOut > 1)
    {
        mainOut.copyFrom (0, 0, L, n);
        mainOut.copyFrom (1, 0, R, n);
    }
    else if (numOut == 1)
    {
        auto* o = mainOut.getWritePointer (0);
        for (int i = 0; i < n; ++i) o[i] = 0.5f * (L[i] + R[i]);
    }
    for (int ch = 2; ch < numOut; ++ch)
        mainOut.clear (ch, 0, n);
}

AudioProcessorParameter* ProstorProcessor::getBypassParameter() const
{
    return apvts.getParameter (IDs::bypass);
}

//==============================================================================
int ProstorProcessor::getNumPrograms()                 { return PresetManager::numFactory(); }
int ProstorProcessor::getCurrentProgram()              { return jmin (presets->getCurrent(), PresetManager::numFactory() - 1); }
const String ProstorProcessor::getProgramName (int i)  { return PresetManager::factoryName (i); }

void ProstorProcessor::setCurrentProgram (int i)
{
    if (! isPositiveAndBelow (i, PresetManager::numFactory())) return;
    if (MessageManager::getInstanceWithoutCreating() != nullptr
        && MessageManager::getInstance()->isThisTheMessageThread())
        presets->load (i);
    else
        pendingProgram = i;   // some hosts call this from other threads: load on the message thread
}

//==============================================================================
void ProstorProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetIndex", presets->getCurrent(), nullptr);
    state.setProperty ("presetName", presets->getCurrentName(), nullptr);
    state.setProperty ("presetDirty", presets->isDirty(), nullptr);
    state.setProperty ("zoom", (double) zoom.load(), nullptr);

    if (auto xml = state.createXml())
    {
        midi.writeTo (*xml, learnableIDs());
        copyXmlToBinary (*xml, destData);
    }
}

void ProstorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    midi.readFrom (xml.get(), learnableIDs());
    if (auto* m = xml->getChildByName ("MIDI"))
        xml->removeChildElement (m, true);   // not part of the parameter tree
    if (auto* m = xml->getChildByName ("MIDILEARN"))
        xml->removeChildElement (m, true);   // v1.0 format (CC map is not carried over)

    auto tree = ValueTree::fromXml (*xml);
    apvts.replaceState (tree);

    // replaceState skips parameters whose stored value "looks" unchanged; push every
    // value explicitly so the restored state is always exact (bools included)
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (auto* v = apvts.getRawParameterValue (rp->paramID))
            {
                const float norm = rp->convertTo0to1 (v->load());
                if (std::abs (rp->getValue() - norm) > 1.0e-7f)
                    rp->setValueNotifyingHost (norm);
            }

    zoom = (float) jlimit (0.5, 1.5, (double) tree.getProperty ("zoom", (double) zoom.load()));
    if (tree.hasProperty ("presetName"))
        presets->restore (tree.getProperty ("presetIndex", 1), tree.getProperty ("presetName", String()),
                          tree.getProperty ("presetDirty", false));
    else   // v1.0 project
        presets->restore (1, xml->getStringAttribute ("preset"), true);
    resetMidiFeedback = true;   // the audio thread owns lastSent
}

AudioProcessorEditor* ProstorProcessor::createEditor() { return new ProstorEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ProstorProcessor(); }
