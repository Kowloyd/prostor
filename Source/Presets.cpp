#include "Presets.h"
#include "PluginProcessor.h"

using namespace juce;

namespace
{
    struct Factory
    {
        const char* name;
        int mode; float blend, pre, decay, hi, lo, mod, rate, dtime, fdbk, bal;
        int dyn; float thresh, recov;
        int sync = 0, division = 8;              // 8 = 1/4
        float loCut = 20.0f, hiCut = 20000.0f;   // OFF / OFF
        int infType = 0;
    };

    // mode: 0 Room 1 Hall 2 Cathedral 3 Gated 4 Reverse 5 Plate 6 Spring 7 Grain
    // dyn:  0 Duck 1 Off 2 Expand
    // division: 5 = 1/8, 7 = 1/8., 8 = 1/4, 10 = 1/4.
    // blend/decay/hi/lo/mod/rate/fdbk/bal are 0..1, pre / dtime in ms
    const Factory factory[] =
    {
        //  name                    mode blend  pre    decay  hi     lo     mod    rate   dtime  fdbk   bal   dyn thresh  recov
        { "Small Room",              0, 0.30f,  5.0f, 0.35f, 0.65f, 0.70f, 0.15f, 0.35f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Concert Hall",            1, 0.35f, 20.0f, 0.55f, 0.60f, 0.65f, 0.30f, 0.40f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Stone Cathedral",         2, 0.45f, 35.0f, 0.70f, 0.50f, 0.60f, 0.35f, 0.25f, 450.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Gated 80s",               3, 0.40f,  0.0f, 0.45f, 0.70f, 0.75f, 0.10f, 0.40f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Reverse Swell",           4, 0.50f,  0.0f, 0.55f, 0.65f, 0.60f, 0.30f, 0.40f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Bright Plate",            5, 0.30f, 12.0f, 0.45f, 0.80f, 0.55f, 0.25f, 0.45f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 90.0f },
        { "Surf Spring",             6, 0.40f,  0.0f, 0.50f, 0.55f, 0.55f, 0.00f, 0.50f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Grain Ghosts",            7, 0.45f, 10.0f, 0.65f, 0.55f, 0.60f, 0.25f, 0.30f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Grain Cloud",             7, 0.55f, 20.0f, 0.80f, 0.60f, 0.60f, 0.90f, 0.55f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 150.0f },
        { "Ducked Hall + Delay",     1, 0.45f, 15.0f, 0.60f, 0.55f, 0.60f, 0.30f, 0.40f, 420.0f, 0.40f, 0.50f, 0, -26.0f, 450.0f, 1, 7 },
        { "Ambient Wash",            2, 0.60f, 60.0f, 0.90f, 0.45f, 0.55f, 0.60f, 0.20f, 600.0f, 0.55f, 0.35f, 2, -40.0f, 900.0f, 0, 8, 120.0f, 8000.0f },
        { "Tremolo Spring",          6, 0.35f,  0.0f, 0.40f, 0.50f, 0.50f, 0.60f, 0.45f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f },
        { "Shimmer Grain",           7, 0.50f, 30.0f, 0.85f, 0.70f, 0.55f, 1.00f, 0.60f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 200.0f },
        { "Tight Drum Room",         0, 0.25f,  0.0f, 0.20f, 0.70f, 0.75f, 0.05f, 0.30f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 80.0f },
        { "Big Reverse Pad",         4, 0.60f, 20.0f, 0.80f, 0.70f, 0.50f, 0.50f, 0.30f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 20.0f, 9000.0f },
        { "Dub Spring Echo",         6, 0.40f,  0.0f, 0.55f, 0.45f, 0.60f, 0.30f, 0.40f, 450.0f, 0.60f, 0.50f, 1, -24.0f, 300.0f, 1, 10, 20.0f, 5000.0f },
        { "Slapback Plate",          5, 0.35f,  0.0f, 0.30f, 0.65f, 0.60f, 0.20f, 0.40f, 110.0f, 0.15f, 0.50f, 1, -24.0f, 300.0f },
        { "Endless Cathedral",       2, 0.55f, 50.0f, 1.00f, 0.45f, 0.60f, 0.45f, 0.20f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 20.0f, 20000.0f, 1 },
        { "Gated Snare",             3, 0.45f,  0.0f, 0.30f, 0.75f, 0.70f, 0.00f, 0.40f, 380.0f, 0.30f, 0.00f, 1, -24.0f, 300.0f, 0, 8, 120.0f },
        { "Ducked Ambient Delay",    1, 0.50f, 25.0f, 0.70f, 0.50f, 0.60f, 0.35f, 0.30f, 520.0f, 0.55f, 0.65f, 0, -30.0f, 600.0f, 1, 8, 100.0f, 10000.0f },
    };

    constexpr const char* fileExtension = ".prostor";
}

//==============================================================================
PresetManager::PresetManager (AudioProcessorValueTreeState& s) : state (s)
{
    for (auto& id : presetParamIDs())
        state.addParameterListener (id, this);
    currentName = factoryName (current);
    refresh();
}

PresetManager::~PresetManager()
{
    for (auto& id : presetParamIDs())
        state.removeParameterListener (id, this);
}

int PresetManager::numFactory() { return (int) std::size (factory); }

String PresetManager::factoryName (int i)
{
    return isPositiveAndBelow (i, numFactory()) ? String::fromUTF8 (factory[i].name) : String();
}

StringArray PresetManager::presetParamIDs()
{
    // the sound; not the performance / routing switches (bypass, infinite, trails, mono-stereo)
    return { IDs::mode, IDs::blend, IDs::pre, IDs::decay, IDs::hi, IDs::lo, IDs::mod, IDs::rate,
             IDs::dtime, IDs::fdbk, IDs::bal, IDs::dyn, IDs::thresh, IDs::recov, IDs::inftype,
             IDs::sync, IDs::division, IDs::loCut, IDs::hiCut };
}

String PresetManager::getName (int index) const
{
    if (index < numFactory()) return factoryName (index);
    if (isUser (index)) return userFiles[index - numFactory()].getFileNameWithoutExtension();
    return {};
}

File PresetManager::getUserFolder()
{
    auto dir = File::getSpecialLocation (File::userDocumentsDirectory)
                   .getChildFile ("fiftyONE3").getChildFile ("PROSTOR").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

void PresetManager::refresh()
{
    const auto keepName = isUser (current) ? getName (current) : String();
    userFiles = getUserFolder().findChildFiles (File::findFiles, false, String ("*") + fileExtension);
    std::sort (userFiles.begin(), userFiles.end(), [] (const File& a, const File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });

    if (keepName.isNotEmpty())
    {
        current = 0;
        for (int i = 0; i < userFiles.size(); ++i)
            if (userFiles[i].getFileNameWithoutExtension() == keepName)
                current = numFactory() + i;
    }
}

bool PresetManager::stepInBank (bool userBank, int direction)
{
    refresh();
    const int first = userBank ? numFactory() : 0;
    const int count = userBank ? numUser() : numFactory();
    if (count <= 0) return false;
    const bool inBank = userBank ? isUser (current) : current < numFactory();
    const int pos = inBank ? current - first : (direction > 0 ? -1 : 0);
    load (first + ((pos + direction) % count + count) % count);
    return true;
}

bool PresetManager::userPresetExists (const String& name) const
{
    return getUserFolder().getChildFile (File::createLegalFileName (name.trim()) + fileExtension).existsAsFile();
}

void PresetManager::applyValues (const std::map<String, float>& values)
{
    loading = true;
    for (auto& [id, v] : values)
        if (auto* p = state.getParameter (id))
        {
            const float norm = p->convertTo0to1 (v);
            if (std::abs (p->getValue() - norm) < 1.0e-7f) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
    loading = false;
}

void PresetManager::load (int index)
{
    if (! isPositiveAndBelow (index, numTotal())) return;

    // start from the defaults, so presets saved by older versions (without newer
    // parameters) still load completely and never inherit the previous sound
    std::map<String, float> v;
    for (auto& id : presetParamIDs())
        if (auto* p = state.getParameter (id))
            v[id] = p->convertFrom0to1 (p->getDefaultValue());

    if (index < numFactory())
    {
        const auto& f = factory[index];
        v[IDs::mode] = (float) f.mode;   v[IDs::blend] = f.blend;   v[IDs::pre] = f.pre;
        v[IDs::decay] = f.decay;         v[IDs::hi] = f.hi;         v[IDs::lo] = f.lo;
        v[IDs::mod] = f.mod;             v[IDs::rate] = f.rate;     v[IDs::dtime] = f.dtime;
        v[IDs::fdbk] = f.fdbk;           v[IDs::bal] = f.bal;       v[IDs::dyn] = (float) f.dyn;
        v[IDs::thresh] = f.thresh;       v[IDs::recov] = f.recov;   v[IDs::inftype] = (float) f.infType;
        v[IDs::sync] = (float) f.sync;   v[IDs::division] = (float) f.division;
        v[IDs::loCut] = f.loCut;         v[IDs::hiCut] = f.hiCut;
    }
    else
    {
        auto xml = parseXML (userFiles[index - numFactory()]);
        if (xml == nullptr || ! xml->hasTagName ("PROSTOR_PRESET")) return;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            if (presetParamIDs().contains (e->getStringAttribute ("id")))
                v[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    }

    applyValues (v);
    current = index;
    currentName = getName (index);
    dirty = false;
    programChangedTo = index;
    if (onPresetLoaded) onPresetLoaded();
    if (onChange) onChange();
}

bool PresetManager::saveUser (const String& rawName)
{
    const auto name = File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;

    XmlElement xml ("PROSTOR_PRESET");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", 2);
    for (auto& id : presetParamIDs())
        if (auto* p = state.getParameter (id))
        {
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", id);
            e->setAttribute ("value", (double) p->convertFrom0to1 (p->getValue()));
        }

    const auto file = getUserFolder().getChildFile (name + fileExtension);
    if (! xml.writeTo (file)) return false;

    refresh();
    for (int i = 0; i < userFiles.size(); ++i)
        if (userFiles[i] == file) current = numFactory() + i;
    currentName = name;
    dirty = false;
    lastSavedName = name;
    savedCounter++;
    if (onChange) onChange();
    return true;
}

bool PresetManager::renameUser (int index, const String& rawName)
{
    const auto name = File::createLegalFileName (rawName.trim());
    if (! isUser (index) || name.isEmpty()) return false;
    const auto from = userFiles[index - numFactory()];
    const auto to = getUserFolder().getChildFile (name + fileExtension);
    if (to.existsAsFile() && to != from) return false;

    // keep the name stored inside the file in step with the file name
    if (auto xml = parseXML (from))
    {
        xml->setAttribute ("name", name);
        if (! xml->writeTo (to)) return false;
        if (to != from) from.deleteFile();
    }
    else if (! from.moveFileTo (to)) return false;

    const bool wasCurrent = (index == current);
    refresh();
    if (wasCurrent)
    {
        for (int i = 0; i < userFiles.size(); ++i)
            if (userFiles[i] == to) current = numFactory() + i;
        currentName = name;
    }
    lastSavedName = name;
    if (onChange) onChange();
    return true;
}

bool PresetManager::deleteUser (int index)
{
    if (! isUser (index)) return false;
    const auto file = userFiles[index - numFactory()];
    const bool ok = file.moveToTrash() || file.deleteFile() || ! file.existsAsFile();
    if (index == current) { current = 1; currentName = factoryName (1); dirty = true; }
    refresh();
    if (onChange) onChange();
    return ok;
}

void PresetManager::restore (int index, const String& name, bool wasDirty)
{
    refresh();
    current = 1;
    currentName = name.isNotEmpty() ? name : factoryName (1);
    for (int i = 0; i < numTotal(); ++i)
        if (getName (i) == currentName && (i < numFactory()) == (index < numFactory()))
            current = i;
    dirty = wasDirty;
    if (onChange) onChange();
}

// May be called from any thread (GUI, host automation, MIDI on the audio thread):
// it only raises an atomic flag; the GUI shows "EDITED" on its next timer tick.
void PresetManager::parameterChanged (const String&, float)
{
    if (! loading)
        dirty = true;
}
