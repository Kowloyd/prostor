// PROSTOR? plugin-level validation: every control reaches the DSP, presets, RANDOM,
// MIDI learn / in / out, mono/stereo, LO/HI CUT, tempo sync, bypass, sample rates,
// block sizes, real-time safety and a long stability run.
// Built only with -DPROSTOR_PLUGIN_TESTS=ON.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <new>

using namespace juce;

//==============================================================================
// Allocation counter: any heap allocation while `watching` is set is counted.
static std::atomic<bool> watching { false };
static std::atomic<int>  allocations { 0 };
void* operator new (std::size_t n)
{
    if (watching.load (std::memory_order_relaxed)) allocations.fetch_add (1);
    if (void* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void  operator delete (void* p) noexcept { std::free (p); }
void  operator delete[] (void* p) noexcept { std::free (p); }
void  operator delete (void* p, std::size_t) noexcept { std::free (p); }
void  operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

//==============================================================================
static int fails = 0;
static void check (bool ok, const String& what)
{
    std::printf ("  %-72s %s\n", what.toRawUTF8(), ok ? "ok" : "FAIL");
    if (! ok) ++fails;
}

struct TestPlayHead : public AudioPlayHead
{
    double bpm = 120.0; bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setIsPlaying (playing); return p;
    }
};

static void setParam (ProstorProcessor& p, const String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}
static float getParam (ProstorProcessor& p, const String& id)
{
    auto* prm = p.apvts.getParameter (id);
    return prm->convertFrom0to1 (prm->getValue());
}

// guitar-like plucks (harmonics <= 1.2 kHz, 5 ms attack, 50 ms release)
static float pluck (double t)
{
    static const double notes[] = { 146.83, 196.0, 220.0, 293.66 };
    double v = 0;
    for (int k = 0; k < 2; ++k)
    {
        const int n = (int) (t / 0.6) - k;
        if (n < 0) continue;
        const double tn = t - n * 0.6;
        if (tn > 1.2) continue;
        const double env = jmin (1.0, tn / 0.005) * std::exp (-tn * 3.0) * jmin (1.0, (1.2 - tn) / 0.05);
        const double f = notes[n % 4];
        double note = 0;
        for (int h = 1; h * f <= 1200.0; ++h) note += std::sin (MathConstants<double>::twoPi * f * h * tn) / h;
        v += note * 0.25 * env;
    }
    return (float) v;
}

// worst click ratio (> 1 = click): 2nd-difference spike vs band-limited bound and local energy
static double worstClick (const std::vector<float>& x, double sr, double fmax = 2500.0)
{
    const double k = std::pow (MathConstants<double>::twoPi * fmax / sr, 2);
    const int W = (int) (0.01 * sr), H = (int) (0.005 * sr);
    std::vector<double> d2 (x.size(), 0.0), cs (x.size() + 1, 0.0);
    for (size_t i = 2; i < x.size(); ++i) d2[i] = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]);
    for (size_t i = 0; i < x.size(); ++i) cs[i + 1] = cs[i] + d2[i] * d2[i];
    double worst = 0;
    for (size_t i = (size_t) W; i + (size_t) W < x.size(); ++i)
    {
        float pk = 0;
        for (int j = -W; j <= W; j += 8) pk = jmax (pk, std::abs (x[(size_t) ((long) i + j)]));
        if (d2[i] <= k * pk * 1.6 + 2e-4) continue;
        const double loc = (cs[i + (size_t) H + 1] - cs[i - (size_t) H] - d2[i] * d2[i]) / (2.0 * H);
        worst = jmax (worst, d2[i] / (6.0 * std::sqrt (jmax (0.0, loc)) + 1e-9));
    }
    return worst;
}

static double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double a = 0; to = jmin (to, v.size());
    for (size_t i = from; i < to; ++i) a += (double) v[i] * v[i];
    return std::sqrt (a / (double) jmax<size_t> (1, to - from));
}

struct RunResult { std::vector<float> L, R; double cpuPercent = 0; bool finite = true; double peak = 0; };

static RunResult run (ProstorProcessor& p, double sr, int block, double seconds,
                      std::function<void (int, float&, float&)> gen,
                      std::function<void (double)> automate = nullptr, bool variableBlocks = false,
                      bool sendMidi = false)
{
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    const int total = (int) (sr * seconds);
    RunResult r; r.L.resize ((size_t) total); r.R.resize ((size_t) total);
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    Random rnd (7);
    int pos = 0, blockIndex = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (pos < total)
    {
        const int n = jmin (total - pos, variableBlocks ? 1 + rnd.nextInt (block) : block);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i) { float l, rr; gen (pos + i, l, rr); buf.setSample (0, i, l); buf.setSample (1, i, rr); }
        if (automate) automate (pos / sr);
        midi.clear();
        if (sendMidi && (blockIndex % 4) == 0)
            midi.addEvent (MidiMessage::controllerEvent (1, 21, (blockIndex / 4) % 128), 0);
        watching = pos > (int) (sr * 0.5);   // after warm-up: count allocations inside processBlock only
        p.processBlock (buf, midi);
        watching = false;
        for (int i = 0; i < n; ++i)
        {
            const float l = buf.getSample (0, i), rr = buf.getSample (1, i);
            if (! std::isfinite (l) || ! std::isfinite (rr)) r.finite = false;
            r.peak = jmax (r.peak, (double) jmax (std::abs (l), std::abs (rr)));
            r.L[(size_t) (pos + i)] = l; r.R[(size_t) (pos + i)] = rr;
        }
        pos += n; ++blockIndex;
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    r.cpuPercent = 100.0 * secs / seconds;
    p.releaseResources();
    return r;
}

static void resetDefaults (ProstorProcessor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
}

static auto guitar = [] (int i, float& l, float& r) { l = r = pluck (i / 48000.0); };

int main()
{
    ScopedJuceInitialiser_GUI init;

    //--------------------------------------------------------------------------
    std::puts ("\n[every control reaches the DSP and changes the sound]");
    {
        TestPlayHead ph;
        struct Case
        {
            const char* id;
            std::function<void (ProstorProcessor&)> setup;    // context in which the control matters
            float a, b;                                        // the two values compared
            std::function<void (int, float&, float&)> input;
            std::function<void (ProstorProcessor&, double)> automate;
        };
        auto lOnly = [] (int i, float& l, float& r) { l = pluck (i / 48000.0); r = 0.0f; };
        auto withDelay = [] (ProstorProcessor& p) { setParam (p, IDs::bal, 0.5f); };
        auto ducking   = [] (ProstorProcessor& p) { setParam (p, IDs::dyn, 0.0f); setParam (p, IDs::thresh, -40.0f); };
        auto synced    = [&ph] (ProstorProcessor& p) { setParam (p, IDs::bal, 0.5f); setParam (p, IDs::sync, 1.0f); p.setPlayHead (&ph); };
        auto bypassMid = [] (ProstorProcessor& p, double t) { setParam (p, IDs::bypass, t > 1.5 ? 1.0f : 0.0f); };
        auto infMid    = [] (ProstorProcessor& p, double t) { setParam (p, IDs::infinite, (t > 1.0 && t < 2.5) ? 1.0f : 0.0f); };

        std::vector<Case> cases =
        {
            { "blend",    nullptr,   0.35f, 0.8f,   guitar, nullptr },
            { "pre",      nullptr,   20.0f, 250.0f, guitar, nullptr },
            { "decay",    nullptr,   0.55f, 0.95f,  guitar, nullptr },
            { "hi",       nullptr,   0.6f,  0.05f,  guitar, nullptr },
            { "lo",       nullptr,   0.65f, 0.0f,   guitar, nullptr },
            { "mod",      nullptr,   0.0f,  1.0f,   guitar, nullptr },
            { "rate",     [] (ProstorProcessor& p) { setParam (p, IDs::mod, 1.0f); }, 0.05f, 1.0f, guitar, nullptr },
            { "mode",     nullptr,   1.0f,  5.0f,   guitar, nullptr },
            { "bal",      nullptr,   0.0f,  0.5f,   guitar, nullptr },
            { "dtime",    withDelay, 380.0f, 900.0f, guitar, nullptr },
            { "fdbk",     withDelay, 0.3f,  0.85f,  guitar, nullptr },
            { "dyn",      [] (ProstorProcessor& p) { setParam (p, IDs::thresh, -40.0f); }, 1.0f, 0.0f, guitar, nullptr },
            { "thresh",   ducking,   -40.0f, -6.0f, guitar, nullptr },
            { "recov",    ducking,   100.0f, 1800.0f, guitar, nullptr },
            { "infinite", nullptr,   0.0f,  1.0f,   guitar, nullptr },
            { "inftype",  nullptr,   0.0f,  1.0f,   guitar, infMid },
            { "bypass",   nullptr,   0.0f,  1.0f,   guitar, nullptr },
            { "trails",   nullptr,   1.0f,  0.0f,   guitar, bypassMid },
            { "sync",     withDelay, 0.0f,  1.0f,   guitar, nullptr },
            { "division", synced,    8.0f,  5.0f,   guitar, nullptr },
            { "stereo",   nullptr,   1.0f,  0.0f,   lOnly,  nullptr },
            { "locut",    nullptr,   20.0f, 600.0f, guitar, nullptr },
            { "hicut",    nullptr,   20000.0f, 1500.0f, guitar, nullptr },
        };

        StringArray covered;
        for (auto& c : cases)
        {
            auto render = [&] (float v)
            {
                ProstorProcessor p; resetDefaults (p);
                if (c.setup) c.setup (p);
                if (String (c.id) != "infinite" || true) setParam (p, c.id, v);
                auto r = run (p, 48000.0, 256, 3.0, c.input, c.automate ? [&] (double t) { c.automate (p, t); } : std::function<void (double)>());
                p.setPlayHead (nullptr);
                return r;
            };
            auto A = render (c.a), B = render (c.b);
            double num = 0, den = 0;
            for (size_t i = 0; i < A.L.size(); ++i)
            {
                num += std::pow (A.L[i] - B.L[i], 2) + std::pow (A.R[i] - B.R[i], 2);
                den += std::pow (A.L[i], 2) + std::pow (A.R[i], 2);
            }
            const double changeDb = 10.0 * std::log10 (num / (den + 1e-12) + 1e-12);
            check (A.finite && B.finite && changeDb > -30.0,
                   String (c.id).paddedRight (' ', 9) + " changes the output (difference " + String (changeDb, 1) + " dB re. signal)");
            covered.add (c.id);
        }
        // every automatable parameter is covered by the test above
        ProstorProcessor p;
        bool all = true;
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
                if (! covered.contains (r->paramID)) { all = false; std::printf ("    not covered: %s\n", r->paramID.toRawUTF8()); }
        check (all, "all " + String (p.getParameters().size()) + " parameters covered (none disconnected)");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[parameters: ranges, defaults, automation, state]");
    {
        ProstorProcessor p;
        bool rangesOk = true;
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            {
                const float d = r->getDefaultValue();
                rangesOk = rangesOk && d >= 0.0f && d <= 1.0f && r->getName (30).isNotEmpty() && r->isAutomatable();
                for (float v : { 0.0f, 0.37f, 1.0f })
                    rangesOk = rangesOk && r->getText (v, 20).isNotEmpty() && std::isfinite (r->convertFrom0to1 (v));
            }
        check (rangesOk, "every parameter: valid default, name, text read-out, automatable");
        check (p.getNumPrograms() == 20 && p.getProgramName (0) == "Small Room", "host program list = 20 factory presets");

        // a fresh instance is exactly "Concert Hall" (defaults = factory 02)
        p.presets->load (1);
        bool same = true;
        ProstorProcessor fresh;
        for (auto& id : PresetManager::presetParamIDs())
            same = same && std::abs (getParam (p, id) - getParam (fresh, id)) < 1e-4f;
        check (same, "parameter defaults are identical to preset 02 Concert Hall");

        // every automatable parameter survives a project save / reopen (random values)
        Random rnd (42);
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
                r->setValueNotifyingHost (rnd.nextFloat());
        MemoryBlock mb; p.getStateInformation (mb);
        ProstorProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        bool exact = true;
        for (int i = 0; i < p.getParameters().size(); ++i)
        {
            auto* a = p.getParameters()[i];
            auto* b2 = q.getParameters()[i];
            const bool same = dynamic_cast<AudioParameterBool*> (a) != nullptr
                                ? (a->getValue() >= 0.5f) == (b2->getValue() >= 0.5f)   // a bool is on/off
                                : std::abs (a->getValue() - b2->getValue()) < 1e-5f;
            if (! same) std::printf ("    differs: %s  %.7f vs %.7f\n", p.getParameters()[i]->getName (20).toRawUTF8(),
                                     p.getParameters()[i]->getValue(), q.getParameters()[i]->getValue());
            exact = exact && same;
        }
        check (exact, "project save / reopen restores all " + String (p.getParameters().size()) + " parameters exactly");

        // v1.0 project (no v1.1 parameters, old MIDI format) still opens
        String v10 = "<PROSTOR preset=\"Gated 80s\" uiScale=\"1.0\"><PARAM id=\"mode\" value=\"3\"/><PARAM id=\"blend\" value=\"0.4\"/>"
                     "<PARAM id=\"bypass\" value=\"0\"/><MIDILEARN><MAP cc=\"21\" param=\"decay\"/></MIDILEARN></PROSTOR>";
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*parseXML (v10), old);
        ProstorProcessor r; r.setStateInformation (old.getData(), (int) old.getSize());
        check ((int) getParam (r, IDs::mode) == 3 && std::abs (getParam (r, IDs::blend) - 0.4f) < 1e-4f
               && getParam (r, IDs::loCut) < 20.5f && getParam (r, IDs::stereo) > 0.5f,
               "v1.0 project opens (old values kept, new controls at defaults)");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[presets]");
    {
        ProstorProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        auto& pm = *proc.presets;

        // all 20 factory presets: load cleanly, sound, stay safe
        bool allOk = true; double loudest = 0, quietest = 1e9;
        for (int i = 0; i < PresetManager::numFactory(); ++i)
        {
            ProstorProcessor p; p.presets->load (i);
            const bool clean = ! p.presets->isDirty() && p.presets->getCurrentName() == PresetManager::factoryName (i);
            auto r = run (p, 48000.0, 256, 4.0, guitar);
            const double lvl = rms (r.L, 0, r.L.size());
            loudest = jmax (loudest, r.peak); quietest = jmin (quietest, lvl);
            allOk = allOk && clean && r.finite && r.peak < 1.2 && lvl > 0.01;
        }
        check (allOk, "20 factory presets load, sound and stay below clipping (peak " + String (loudest, 2) + ")");

        auto* fb = proc.apvts.getParameter (IDs::fdbk);
        auto* md = proc.apvts.getParameter (IDs::mode);
        auto* lc = proc.apvts.getParameter (IDs::loCut);
        pm.load (3);
        check (pm.getCurrentName() == "Gated 80s" && ! pm.isDirty(), "factory preset loads, not marked as edited");
        fb->setValueNotifyingHost (0.123f);
        lc->setValueNotifyingHost (lc->convertTo0to1 (400.0f));
        setParam (proc, IDs::sync, 1.0f); setParam (proc, IDs::division, 7.0f);
        check (pm.isDirty(), "turning a knob marks the preset as edited");
        const String name = String::fromUTF8 ("Moj prostor \xc4\x8d\xc4\x87\xc5\xbe");
        check (pm.saveUser (name), "SAVE AS: user preset (name with diacritics)");
        const int idx = pm.getCurrent();
        check (pm.isUser (idx) && pm.getCurrentName() == name && ! pm.isDirty(), "saved preset becomes current, in the USER bank");
        fb->setValueNotifyingHost (0.9f); md->setValueNotifyingHost (0.0f); lc->setValueNotifyingHost (0.0f);
        setParam (proc, IDs::sync, 0.0f);
        pm.load (0); pm.load (idx);
        check (std::abs (fb->getValue() - 0.123f) < 0.002f, "user preset restores FEEDBACK");
        check (std::abs (md->getValue() - md->convertTo0to1 (3.0f)) < 0.001f, "user preset restores MODE");
        check (std::abs (getParam (proc, IDs::loCut) - 400.0f) < 1.0f, "user preset restores LO CUT");
        check (getParam (proc, IDs::sync) > 0.5f && (int) getParam (proc, IDs::division) == 7, "user preset restores SYNC and note value");

        // SAVE = overwrite the current user preset
        fb->setValueNotifyingHost (0.456f);
        check (pm.saveUser (pm.getCurrentName()) && pm.getCurrent() == idx, "SAVE overwrites the current user preset");
        fb->setValueNotifyingHost (0.0f); pm.load (0); pm.load (idx);
        check (std::abs (fb->getValue() - 0.456f) < 0.002f, "overwritten preset has the new value");

        const String renamed = "Renamed preset";
        check (pm.renameUser (idx, renamed) && pm.getCurrentName() == renamed, "RENAME user preset");
        check (pm.getUserFolder().getChildFile (renamed + ".prostor").existsAsFile()
               && ! pm.getUserFolder().getChildFile (name + ".prostor").existsAsFile(), "rename moves the file");
        check (pm.stepInBank (true, +1) && pm.isUser (pm.getCurrent()), "arrows stay inside the USER bank");
        check (pm.stepInBank (false, +1) && ! pm.isUser (pm.getCurrent()), "arrows stay inside the FACTORY bank");

        // older preset file without the v1.1 parameters gets defaults
        pm.getUserFolder().getChildFile ("Old v10.prostor").replaceWithText (
            "<PROSTOR_PRESET name=\"Old v10\" version=\"1\"><PARAM id=\"fdbk\" value=\"0.5\"/></PROSTOR_PRESET>");
        lc->setValueNotifyingHost (lc->convertTo0to1 (700.0f));
        pm.refresh();
        for (int i = 0; i < pm.numTotal(); ++i) if (pm.getName (i) == "Old v10") pm.load (i);
        check (std::abs (getParam (proc, IDs::loCut) - 20.0f) < 0.5f, "older preset files load (missing LO CUT -> default)");
        for (int i = pm.numTotal() - 1; i >= PresetManager::numFactory(); --i)
            if (pm.getName (i) == renamed || pm.getName (i) == "Old v10") pm.deleteUser (i);
        check (! pm.getUserFolder().getChildFile (renamed + ".prostor").existsAsFile(), "DELETE user preset");

        // user presets persist between sessions (a new instance sees them)
        pm.saveUser ("Persist test");
        { ProstorProcessor other; check (other.presets->userPresetExists ("Persist test"), "user presets persist for new instances / sessions"); }
        for (int i = pm.numTotal() - 1; i >= PresetManager::numFactory(); --i)
            if (pm.getName (i) == "Persist test") pm.deleteUser (i);

        // project state round trip (incl. preset name, edited flag and zoom)
        pm.load (5); setParam (proc, IDs::hiCut, 3000.0f); setParam (proc, IDs::stereo, 0.0f); proc.zoom = 1.25f;
        MemoryBlock mb; proc.getStateInformation (mb);
        ProstorProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (getParam (other, IDs::hiCut) - 3000.0f) < 1.0f
               && getParam (other, IDs::stereo) < 0.5f && std::abs (other.zoom.load() - 1.25f) < 1e-4f
               && other.presets->getCurrentName() == "Bright Plate" && other.presets->isDirty(),
               "project state restores HI CUT, MONO, zoom and the preset name / edited flag");

        // loading presets while audio runs: no clicks, no NaN
        ProstorProcessor live; resetDefaults (live);
        auto r = run (live, 48000.0, 256, 6.0, guitar, [&] (double t)
                      { static int last = -1; const int k = (int) (t / 0.5); if (k != last) { last = k; live.presets->load (k % 20); } });
        check (r.finite && r.peak < 1.5, "switching presets every 0.5 s while playing: stable");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[RANDOM]");
    {
        Random rng (2024);
        bool safe = true, audible = true, protectedOk = true, different = true;
        for (int k = 0; k < 40; ++k)
        {
            ProstorProcessor p; resetDefaults (p);
            setParam (p, IDs::sync, 1.0f); setParam (p, IDs::stereo, 0.0f); setParam (p, IDs::trails, 0.0f);
            setParam (p, IDs::division, 3.0f); setParam (p, IDs::thresh, -12.0f);
            p.midi.assign (p.learnIndexOf (IDs::decay), MidiControl::pack (0, 1, 30));
            const float before = getParam (p, IDs::decay);
            p.randomise (rng);
            protectedOk = protectedOk && getParam (p, IDs::sync) > 0.5f && getParam (p, IDs::stereo) < 0.5f
                          && getParam (p, IDs::trails) < 0.5f && getParam (p, IDs::bypass) < 0.5f && getParam (p, IDs::infinite) < 0.5f
                          && (int) getParam (p, IDs::division) == 3 && std::abs (getParam (p, IDs::thresh) + 12.0f) < 0.01f
                          && p.midi.map[(size_t) p.learnIndexOf (IDs::decay)].load() >= 0 && p.presets->isDirty();
            different = different && std::abs (getParam (p, IDs::decay) - before) > 1e-6f;
            auto r = run (p, 48000.0, 256, 3.0, guitar);
            safe = safe && r.finite && r.peak < 1.2;
            // wet clearly present: compare with the dry input
            double diff = 0, ref = 0;
            for (size_t i = 0; i < r.L.size(); ++i) { const float d = pluck ((double) i / 48000.0); diff += std::pow (r.L[i] - d, 2); ref += (double) d * d; }
            audible = audible && 10.0 * std::log10 (diff / ref) > -20.0;
            p.midi.clearAll();
        }
        check (different, "RANDOM changes the sound-design parameters");
        check (safe, "40 random sounds: finite, below clipping");
        check (audible, "every random sound is clearly audible (wet > -20 dB re. dry)");
        check (protectedOk, "RANDOM leaves bypass, infinite, trails, mono/stereo, sync, MIDI map untouched");
        ProstorProcessor p2; p2.midi.clearAll(); p2.saveGlobalSettings();
    }


    //--------------------------------------------------------------------------
    std::puts ("\n[GUI: hover / click / drag on every control at 50, 75, 100, 125, 150 %]");
    {
        ProstorProcessor proc; resetDefaults (proc);
        auto& desktop = Desktop::getInstance();
        const int desktopBefore = desktop.getNumComponents();
        bool hitOk = true, noPopups = true, dragWorks = true, sizeOk = true, noTextComponents = true;
        int controls = 0;

        std::function<void (Component&, std::function<void (Component&)>)> walk = [&] (Component& c, std::function<void (Component&)> f)
        {
            f (c);
            for (auto* ch : c.getChildren()) walk (*ch, f);
        };

        for (float z : { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f })
        {
            proc.zoom = z;
            std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
            sizeOk = sizeOk && ed->getWidth() == roundToInt (1100 * z) && ed->getHeight() == roundToInt (760 * z);
            ed->setVisible (true);

            std::vector<Component*> targets;
            walk (*ed, [&] (Component& c)
            {
                if (dynamic_cast<Slider*> (&c) != nullptr || dynamic_cast<ParamControl*> (&c) != nullptr)
                {
                    bool visible = true;   // the editor is not on screen in the test: check the chain up to it
                    for (auto* q = &c; q != nullptr && q != ed.get(); q = q->getParentComponent())
                        visible = visible && q->isVisible();
                    if (visible) targets.push_back (&c);
                }
                // nothing in the editor may be a text label / bubble / tooltip
                if (dynamic_cast<Label*> (&c) != nullptr || dynamic_cast<BubbleComponent*> (&c) != nullptr
                    || dynamic_cast<TooltipWindow*> (&c) != nullptr)
                    noTextComponents = false;
            });

            auto src = desktop.getMainMouseSource();
            for (auto* c : targets)
            {
                ++controls;
                // hit test: the centre of the control, in editor (zoomed) coordinates, finds the control
                const auto centre = ed->getLocalPoint (c, c->getLocalBounds().getCentre().toFloat());
                auto* hit = ed->getComponentAt (centre.roundToInt());
                hitOk = hitOk && hit != nullptr && (hit == c || c->isParentOf (hit));

                auto make = [&] (Point<float> p, ModifierKeys mods, bool dragged)
                {
                    return MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, Time::getCurrentTime(),
                                       c->getLocalBounds().getCentre().toFloat(), Time::getCurrentTime(), 1, dragged);
                };
                const auto mid = c->getLocalBounds().getCentre().toFloat();
                auto* slider = dynamic_cast<Slider*> (c);
                const double before = slider != nullptr ? slider->getValue() : 0.0;

                c->mouseEnter (make (mid, {}, false));
                c->mouseMove  (make (mid.translated (3, 2), {}, false));
                c->mouseDown  (make (mid, ModifierKeys::leftButtonModifier, false));
                c->mouseDrag  (make (mid.translated (0, -40), ModifierKeys::leftButtonModifier, true));
                c->mouseUp    (make (mid.translated (0, -40), {}, true));
                c->mouseExit  (make (mid, {}, false));

                if (slider != nullptr && before < slider->getMaximum() - 1e-6)
                    dragWorks = dragWorks && slider->getValue() > before;

                // no pop-up of any kind may appear while hovering / clicking / dragging
                noPopups = noPopups && desktop.getNumComponents() == desktopBefore;
                walk (*ed, [&] (Component& cc) { if (dynamic_cast<BubbleComponent*> (&cc) != nullptr) noPopups = false; });
            }
            for (auto* prm : proc.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue());
        }
        check (sizeOk, "editor is 1100 x 760 at 100 % and scales exactly to 50 / 75 / 125 / 150 %");
        check (hitOk && controls >= 5 * 21, "clicks land on the right control at every zoom (" + String (controls) + " control tests)");
        check (dragWorks, "dragging every knob up raises its value at every zoom");
        check (noPopups, "hover / click / drag never opens a pop-up, bubble or tooltip");
        check (noTextComponents, "no text labels / bubbles / tooltips exist in the editor (all text is painted, fixed)");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[MIDI learn, MIDI in / out]");
    {
        ProstorProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        auto* fb = proc.apvts.getParameter (IDs::fdbk);
        const int fbIdx = proc.learnIndexOf (IDs::fdbk);
        proc.midi.clearAll();
        AudioBuffer<float> buf (2, 256);
        auto send = [&] (MidiMessage m) { MidiBuffer mb; mb.addEvent (m, 0); buf.clear(); proc.processBlock (buf, mb); return mb; };

        proc.midi.learnIndex = fbIdx;
        send (MidiMessage::controllerEvent (3, 74, 50));
        check (proc.midi.learnIndex.load() == -1, "learn finishes after the first CC");
        check (proc.midi.map[(size_t) fbIdx].load() == MidiControl::pack (MidiControl::CC, 3, 74), "FEEDBACK learned CC 74, channel 3");
        send (MidiMessage::controllerEvent (3, 74, 127));
        check (fb->getValue() > 0.99f, "the learned CC moves FEEDBACK");
        send (MidiMessage::controllerEvent (4, 74, 0));
        check (fb->getValue() > 0.99f, "same CC on another channel is ignored");

        // a note toggles a footswitch
        const int infIdx = proc.learnIndexOf (IDs::infinite);
        proc.midi.learnIndex = infIdx;
        send (MidiMessage::noteOn (1, 60, (uint8) 100));
        send (MidiMessage::noteOn (1, 60, (uint8) 100));
        check (getParam (proc, IDs::infinite) > 0.5f, "a learned note toggles INFINITE");
        send (MidiMessage::noteOn (1, 60, (uint8) 100));
        check (getParam (proc, IDs::infinite) < 0.5f, "pressing it again switches INFINITE off");

        for (auto& id : ProstorProcessor::learnableIDs())
        {
            proc.midi.learnIndex = proc.learnIndexOf (id);
            send (MidiMessage::controllerEvent (1, 80, 0));
        }
        check (proc.midi.map[(size_t) proc.learnIndexOf (IDs::hiCut)].load() >= 0, "all " + String (ProstorProcessor::learnableIDs().size()) + " controls are learnable");
        check (proc.midi.map[(size_t) proc.learnIndexOf (IDs::loCut)].load() == -1, "re-learning a CC moves it to the new control");
        proc.midi.clear (proc.learnIndexOf (IDs::hiCut));
        check (proc.midi.map[(size_t) proc.learnIndexOf (IDs::hiCut)].load() == -1, "forget MIDI removes the assignment");
        proc.midi.learnIndex = fbIdx;                       // FEEDBACK back on CC 74 / ch 3 for the next tests
        send (MidiMessage::controllerEvent (3, 74, 64));

        // MIDI out: CC feedback when the control is moved by the GUI / automation, no echo
        proc.midi.thru = false; proc.midi.sendFeedback = true;
        send (MidiMessage::controllerEvent (3, 74, 64));
        fb->setValueNotifyingHost (0.25f);
        auto out = send (MidiMessage::controllerEvent (9, 1, 0));   // unrelated message
        bool fbOut = false, echo = false;
        for (const auto m : out) if (m.getMessage().isController() && m.getMessage().getControllerNumber() == 74) fbOut = m.getMessage().getControllerValue() == 32;
        check (fbOut, "MIDI OUT: moving a learned control sends its CC (value 32)");
        out = send (MidiMessage::controllerEvent (3, 74, 100));
        for (const auto m : out) if (m.getMessage().isController() && m.getMessage().getControllerNumber() == 74) echo = true;
        check (! echo, "MIDI OUT: a value that came from the controller is not echoed");
        proc.midi.thru = true;
        out = send (MidiMessage::noteOn (2, 64, (uint8) 90));
        bool thru = false; for (const auto m : out) thru = thru || m.getMessage().isNoteOn();
        check (thru, "MIDI THRU passes incoming MIDI to the output");

        // Program Change in / out
        send (MidiMessage::programChange (1, 6));
        proc.handlePendingProgramChange();   // what the message-thread timer does
        check (proc.presets->getCurrent() == 6, "Program Change 6 loads factory preset 07");
        proc.presets->load (9);
        out = send (MidiMessage::controllerEvent (9, 1, 0));
        bool pc = false; for (const auto m : out) pc = pc || (m.getMessage().isProgramChange() && m.getMessage().getProgramChangeNumber() == 9);
        check (pc, "loading a preset sends Program Change 9");

        // MIDI and automation share the same parameter (no fight): host automation after MIDI wins
        fb->setValueNotifyingHost (0.1f);
        check (std::abs (fb->getValue() - 0.1f) < 1e-6f, "host automation still controls a MIDI-learned parameter");

        // assignments persist (project + global defaults)
        MemoryBlock mb; proc.getStateInformation (mb);
        ProstorProcessor q; q.midi.clearAll(); q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.midi.map[(size_t) fbIdx].load() == MidiControl::pack (MidiControl::CC, 3, 74), "MIDI assignments are saved with the project");

        proc.setZoom (0.2f); check (std::abs (proc.zoom.load() - 0.5f) < 1e-6f, "zoom clamps to 50 %");
        proc.setZoom (3.0f); check (std::abs (proc.zoom.load() - 1.5f) < 1e-6f, "zoom clamps to 150 %");
        proc.setZoom (1.0f);
        proc.midi.clearAll(); proc.saveGlobalSettings();
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[dry path, latency, bypass]");
    {
        ProstorProcessor proc; resetDefaults (proc);
        check (proc.getLatencySamples() == 0, "no plugin latency reported");
        setParam (proc, IDs::blend, 0.0f);
        auto r = run (proc, 48000.0, 256, 1.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = -0.5f * l; });
        double err = 0; for (int i = 0; i < 48000; ++i) err = jmax (err, (double) std::abs (r.L[(size_t) i] - pluck (i / 48000.0)));
        check (err < 1e-6, "BLEND 0: output = input, sample exact, no latency");

        resetDefaults (proc);
        setParam (proc, IDs::trails, 0.0f);
        setParam (proc, IDs::bypass, 1.0f);
        r = run (proc, 48000.0, 256, 2.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = l * 0.3f; });
        err = 0; for (int i = 4800; i < 96000; ++i) err = jmax (err, (double) std::abs (r.R[(size_t) i] - 0.3f * pluck (i / 48000.0)));
        check (err < 1e-6, "BYPASS (trails off): untouched input, both channels");

        resetDefaults (proc);
        auto rb = run (proc, 48000.0, 256, 4.0, guitar, [&] (double t) { setParam (proc, IDs::bypass, std::fmod (t, 1.0) < 0.5 ? 0.0f : 1.0f); });
        check (worstClick (rb.L, 48000.0) < 1.5, "toggling bypass while playing: no clicks");
        auto ri = run (proc, 48000.0, 256, 4.0, guitar, [&] (double t) { setParam (proc, IDs::bypass, 0.0f); setParam (proc, IDs::infinite, std::fmod (t, 1.0) < 0.5 ? 0.0f : 1.0f); });
        check (ri.finite && ri.peak < 1.5 && worstClick (ri.L, 48000.0) < 1.5, "toggling INFINITE while playing: stable, no clicks");
        auto rm = run (proc, 48000.0, 256, 8.0, guitar, [&] (double t) { setParam (proc, IDs::infinite, 0.0f); setParam (proc, IDs::mode, (float) ((int) (t / 1.0) % 8)); });
        check (rm.finite && rm.peak < 1.5 && worstClick (rm.L, 48000.0) < 1.5, "changing MODE every second while playing: no clicks");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[MONO / STEREO]");
    {
        ProstorProcessor proc; resetDefaults (proc);
        setParam (proc, IDs::blend, 0.0f);
        auto r = run (proc, 48000.0, 256, 2.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = 0.0f; });
        check (rms (r.R, 0, r.R.size()) < 1e-9, "STEREO: dry L and R independent (no leakage)");
        setParam (proc, IDs::blend, 0.5f);
        setParam (proc, IDs::stereo, 0.0f);
        r = run (proc, 48000.0, 256, 3.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = 0.0f; });
        double diff = 0; for (size_t i = 0; i < r.L.size(); ++i) diff = jmax (diff, (double) std::abs (r.L[i] - r.R[i]));
        check (diff < 1e-6, "MONO: left and right outputs are identical");
        for (int m : { 1, 6 })
        {
            setParam (proc, IDs::mode, (float) m); setParam (proc, IDs::blend, 0.5f);
            setParam (proc, IDs::stereo, 1.0f);
            auto rs = run (proc, 48000.0, 256, 4.0, guitar);
            setParam (proc, IDs::stereo, 0.0f);
            auto rmo = run (proc, 48000.0, 256, 4.0, guitar);
            const double ls = 0.5 * (rms (rs.L, 0, rs.L.size()) + rms (rs.R, 0, rs.R.size())), lm = rms (rmo.L, 0, rmo.L.size());
            check (std::abs (20 * std::log10 (lm / ls)) < 1.0, String (m == 1 ? "HALL" : "SPRING") + ": MONO vs STEREO level " + String (20 * std::log10 (lm / ls), 2) + " dB (< 1 dB)");
        }
        auto rsw = run (proc, 48000.0, 256, 4.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = pluck (i / 48000.0 * 1.5); },
                        [&] (double t) { setParam (proc, IDs::stereo, std::fmod (t, 0.5) < 0.25 ? 1.0f : 0.0f); });
        const double w = jmax (worstClick (rsw.L, 48000.0), worstClick (rsw.R, 48000.0));
        check (w < 1.5, "switching MONO / STEREO while playing: no clicks (worst " + String (w, 2) + ")");

        // host channel layouts
        for (auto [in, out, name] : { std::tuple<AudioChannelSet, AudioChannelSet, const char*> { AudioChannelSet::mono(), AudioChannelSet::stereo(), "mono in -> stereo out" },
                                      { AudioChannelSet::mono(), AudioChannelSet::mono(), "mono in -> mono out" },
                                      { AudioChannelSet::stereo(), AudioChannelSet::stereo(), "stereo in -> stereo out" } })
        {
            ProstorProcessor p; resetDefaults (p);
            AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (in); layout.outputBuses.add (out);
            const bool supported = p.checkBusesLayoutSupported (layout);
            p.setBusesLayout (layout);
            p.prepareToPlay (48000.0, 256);
            AudioBuffer<float> b (2, 256); MidiBuffer m; bool ok = true; float mag = 0;
            for (int k = 0; k < 300; ++k)
            {
                for (int i = 0; i < 256; ++i) b.setSample (0, i, pluck ((k * 256 + i) / 48000.0));
                if (in.size() < 2) b.clear (1, 0, 256); else b.copyFrom (1, 0, b, 0, 0, 256);
                p.processBlock (b, m);
                for (int c = 0; c < out.size(); ++c) { for (int i = 0; i < 256; ++i) ok = ok && std::isfinite (b.getSample (c, i)); mag = jmax (mag, b.getMagnitude (c, 0, 256)); }
            }
            check (supported && ok && mag > 0.0f, String ("layout ") + name + ": supported and processed");
        }
        AudioProcessor::BusesLayout bad;
        bad.inputBuses.add (AudioChannelSet::stereo()); bad.outputBuses.add (AudioChannelSet::mono());
        check (! proc.checkBusesLayoutSupported (bad), "stereo in -> mono out is refused (would lose the stereo image)");

        // "PROSTOR? MIDI" (Logic MIDI-controlled effect): the guitar arrives on the side chain
        ProstorProcessor sc (true); resetDefaults (sc);
        setParam (sc, IDs::blend, 0.0f);
        check (sc.getBusCount (true) == 2, "MIDI variant has a side-chain input bus");
        sc.prepareToPlay (48000.0, 256);
        AudioBuffer<float> b4 (4, 256); MidiBuffer m4; double err = 0;
        for (int k = 0; k < 100; ++k)
        {
            b4.clear();
            for (int i = 0; i < 256; ++i) { const float v = pluck ((k * 256 + i) / 48000.0); b4.setSample (2, i, v); b4.setSample (3, i, v); }
            sc.processBlock (b4, m4);
            for (int i = 0; i < 256; ++i) err = jmax (err, (double) std::abs (b4.getSample (0, i) - pluck ((k * 256 + i) / 48000.0)));
        }
        check (err < 1e-6, "side-chain input is processed (main input silent, as on a Logic instrument track)");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[LO CUT / HI CUT]");
    {
        ProstorProcessor proc; resetDefaults (proc);
        setParam (proc, IDs::blend, 1.0f); setParam (proc, IDs::mode, 0.0f); setParam (proc, IDs::mod, 0.0f);
        setParam (proc, IDs::decay, 0.3f);
        auto level = [&] (double freq, float lo, float hi)
        {
            setParam (proc, IDs::loCut, lo); setParam (proc, IDs::hiCut, hi);
            auto r = run (proc, 48000.0, 256, 2.0, [freq] (int i, float& l, float& rr)
                          { l = rr = (float) (0.2 * std::sin (MathConstants<double>::twoPi * freq * i / 48000.0)); });
            return 20.0 * std::log10 (rms (r.L, 48000, 96000) + 1e-12);
        };
        const double l100 = level (100.0, 20.0, 20000.0), l100cut = level (100.0, 1000.0, 20000.0);
        const double l8k = level (8000.0, 20.0, 20000.0), l8kcut = level (8000.0, 20.0, 1000.0);
        std::printf ("    100 Hz: %.1f dB -> LO CUT 1 kHz %.1f dB | 8 kHz: %.1f dB -> HI CUT 1 kHz %.1f dB\n", l100, l100cut, l8k, l8kcut);
        check (l100 - l100cut > 35.0, "LO CUT at 1 kHz removes 100 Hz (> 35 dB, 12 dB/oct)");
        check (l8k - l8kcut > 30.0, "HI CUT at 1 kHz removes 8 kHz (> 30 dB, 12 dB/oct)");
        setParam (proc, IDs::blend, 0.6f);
        auto r = run (proc, 48000.0, 256, 4.0, guitar,
                      [&] (double t) { setParam (proc, IDs::loCut, 20.0f + 600.0f * (float) (0.5 + 0.5 * std::sin (t * 3.0)));
                                       setParam (proc, IDs::hiCut, 1500.0f + 15000.0f * (float) (0.5 + 0.5 * std::sin (t * 2.1))); });
        const double w = worstClick (r.L, 48000.0);
        check (w < 1.5, "sweeping LO CUT and HI CUT while playing: no clicks (worst " + String (w, 2) + ")");
        // the dry signal is never filtered
        setParam (proc, IDs::blend, 0.0f); setParam (proc, IDs::loCut, 1000.0f); setParam (proc, IDs::hiCut, 1000.0f);
        auto rd = run (proc, 48000.0, 256, 1.0, guitar);
        double err = 0; for (int i = 0; i < 48000; ++i) err = jmax (err, (double) std::abs (rd.L[(size_t) i] - pluck (i / 48000.0)));
        check (err < 1e-6, "filters act on the wet signal only (dry untouched)");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[tempo sync]");
    {
        ProstorProcessor proc; resetDefaults (proc);
        TestPlayHead ph; proc.setPlayHead (&ph);
        setParam (proc, IDs::blend, 1.0f); setParam (proc, IDs::bal, 1.0f); setParam (proc, IDs::fdbk, 0.0f);
        setParam (proc, IDs::sync, 1.0f);
        auto onset = [&] (double bpm, int division)
        {
            ph.bpm = bpm;
            setParam (proc, IDs::division, (float) division);
            auto r = run (proc, 48000.0, 256, 4.5, [] (int i, float& l, float& rr)
                          { l = rr = (i < 480) ? (float) (0.5 * std::sin (MathConstants<double>::twoPi * 1000.0 * i / 48000.0)) : 0.0f; });
            for (size_t i = 0; i < r.L.size(); ++i) if (std::abs (r.L[i]) > 0.05f) return (double) i / 48000.0;
            return -1.0;
        };
        struct Case { double bpm; int div; double expect; const char* name; };
        for (auto c : { Case { 120.0, 8, 0.500, "1/4 @ 120 BPM" }, Case { 150.0, 8, 0.400, "1/4 @ 150 BPM" },
                        Case { 120.0, 5, 0.250, "1/8 @ 120 BPM" }, Case { 120.0, 7, 0.375, "1/8. @ 120 BPM" },
                        Case { 120.0, 6, 1.0 / 3.0, "1/4T @ 120 BPM" }, Case { 100.0, 11, 1.2, "1/2 @ 100 BPM" },
                        Case { 60.0, 13, 4.0, "1/1 @ 60 BPM (4 s)" } })
        {
            const double t = onset (c.bpm, c.div);
            std::printf ("    %-20s expected %.3f s, measured %.3f s\n", c.name, c.expect, t);
            check (std::abs (t - c.expect) < 0.005, String ("sync ") + c.name);
        }
        ph.playing = false;
        check (std::abs (onset (120.0, 8) - 0.5) < 0.005, "sync keeps working with the transport stopped");
        ph.playing = true;

        // tempo change while playing: the delay follows the host
        ph.bpm = 120.0; setParam (proc, IDs::division, 8.0f); setParam (proc, IDs::fdbk, 0.0f);
        auto r = run (proc, 48000.0, 256, 6.0, [] (int i, float& l, float& rr)
                      { const int k = i % 48000; l = rr = (k < 480) ? (float) (0.5 * std::sin (MathConstants<double>::twoPi * 1000.0 * k / 48000.0)) : 0.0f; },
                      [&] (double t) { ph.bpm = t < 3.0 ? 120.0 : 90.0; });
        // the burst at 5 s must echo 1/4 @ 90 BPM = 0.667 s later
        size_t at = 0; for (size_t i = (size_t) (5.2 * 48000); i < r.L.size(); ++i) if (std::abs (r.L[i]) > 0.05f) { at = i; break; }
        const double echo = (double) at / 48000.0 - 5.0;
        std::printf ("    after tempo change 120 -> 90 BPM: echo after %.3f s (expected 0.667)\n", echo);
        check (std::abs (echo - 0.6667) < 0.01, "delay follows a host tempo change");

        setParam (proc, IDs::sync, 0.0f); setParam (proc, IDs::dtime, 300.0f);
        check (std::abs (onset (90.0, 8) - 0.300) < 0.005, "SYNC OFF: free delay time (300 ms) is used, tempo ignored");
        proc.setPlayHead (nullptr);
        ProstorProcessor noHead; resetDefaults (noHead);
        setParam (noHead, IDs::sync, 1.0f); setParam (noHead, IDs::bal, 1.0f);
        auto rn = run (noHead, 48000.0, 256, 1.0, guitar);
        check (rn.finite, "SYNC without a host tempo (standalone): falls back to 120 BPM, stable");
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[sample rates x block sizes, real-time safety]");
    {
        double worstCpu = 0; int totalAllocs = 0; bool allFinite = true; double worstPeak = 0, worstClickAll = 0;
        int k = 0;
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            for (int block : { 32, 64, 256, 1024, 4096 })
            {
                ProstorProcessor proc;
                proc.presets->load ((k++ * 7) % 20);
                proc.midi.assign (proc.learnIndexOf (IDs::mod), MidiControl::pack (0, 1, 21));
                allocations = 0;
                auto r = run (proc, sr, block, 2.0,
                              [sr] (int i, float& l, float& rr) { l = pluck (i / sr); rr = pluck (i / sr * 1.25); },
                              nullptr, block == 1024, true);
                totalAllocs += allocations.load();
                allFinite = allFinite && r.finite;
                worstPeak = jmax (worstPeak, r.peak);
                worstCpu = jmax (worstCpu, r.cpuPercent);
                if (block == 256) worstClickAll = jmax (worstClickAll, worstClick (r.L, sr));
                proc.midi.clearAll();
            }
        std::printf ("    worst CPU %.2f %% of real time (one core), worst peak %.2f\n", worstCpu, worstPeak);
        check (allFinite, "44.1 / 48 / 88.2 / 96 / 192 kHz x 32..4096 samples (+ random sizes): all output finite");
        check (worstPeak < 1.5, "no runaway level at any rate / block size");
        check (worstClickAll < 1.5, "no clicks at any sample rate (worst " + String (worstClickAll, 2) + ")");
        check (totalAllocs == 0, "no heap allocations inside processBlock, MIDI in/out active (" + String (totalAllocs) + ")");
        check (worstCpu < 25.0, "CPU well inside real time");
        ProstorProcessor p2; p2.midi.clearAll(); p2.saveGlobalSettings();
    }

    //--------------------------------------------------------------------------
    std::puts ("\n[long run: 10 minutes of playing with constant automation]");
    if (SystemStats::getEnvironmentVariable ("PROSTOR_QUICK", {}).isNotEmpty())
        std::puts ("  (skipped: PROSTOR_QUICK set)");
    else
    {
        ProstorProcessor proc; resetDefaults (proc);
        Random rnd (99);
        allocations = 0;
        auto r = run (proc, 48000.0, 512, 600.0, [] (int i, float& l, float& rr) { l = pluck (i / 48000.0); rr = pluck (i / 48000.0 * 1.01); },
                      [&] (double t)
                      {
                          static int last = -1; const int s = (int) (t / 2.0);
                          if (s == last) return;
                          last = s;
                          for (auto& id : PresetManager::presetParamIDs())
                              if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (rnd.nextFloat());
                          setParam (proc, IDs::infinite, (s % 7) == 3 ? 1.0f : 0.0f);
                          setParam (proc, IDs::inftype, (float) (s % 2));
                          setParam (proc, IDs::stereo, (s % 5) == 0 ? 0.0f : 1.0f);
                          setParam (proc, IDs::fdbk, jmin (getParam (proc, IDs::fdbk), 0.98f));
                      });
        // level in the last minute stays in a sane range (no build-up, no dying engine)
        const double lastMin = rms (r.L, r.L.size() - 48000 * 60, r.L.size());
        std::printf ("    peak %.2f, last-minute RMS %.4f, CPU %.2f %%, allocations %d\n", r.peak, lastMin, r.cpuPercent, allocations.load());
        check (r.finite && r.peak < 1.5 && lastMin > 0.005 && lastMin < 0.6, "10 minutes with random automation every 2 s: stable, no level build-up");
        check (allocations.load() == 0, "no allocations during the long run");
    }

    std::printf (fails ? "\n%d FAILURES\n" : "\nALL PLUGIN TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}
