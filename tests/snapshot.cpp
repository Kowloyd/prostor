// Renders the editor to PNG at several zoom levels (dev tool, -DPROSTOR_PLUGIN_TESTS=ON).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
using namespace juce;

static void shot (ProstorProcessor& proc, const File& out, const String& name)
{
    std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
    ed->setVisible (true);
    if (auto* pe = dynamic_cast<ProstorEditor*> (ed.get())) { pe->tickNow(); pe->tickNow(); }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    out.getChildFile (name).deleteFile();
    FileOutputStream fos (out.getChildFile (name));
    PNGImageFormat().writeImageToStream (img, fos);
    std::printf ("%s -> %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    ProstorProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    proc.presets->load (1);
    const File out (argc > 1 ? argv[1] : "/tmp");
    for (float z : { 1.0f, 0.5f, 0.75f, 1.25f, 1.5f })
    {
        proc.zoom = z;
        shot (proc, out, "gui_" + String (roundToInt (z * 100)) + ".png");
    }
    // sync + learn state picture
    proc.zoom = 1.0f;
    proc.apvts.getParameter (IDs::sync)->setValueNotifyingHost (1.0f);
    proc.apvts.getParameter (IDs::stereo)->setValueNotifyingHost (0.0f);
    proc.midi.map[(size_t) proc.learnIndexOf (IDs::fdbk)] = MidiControl::pack (0, 1, 21);
    proc.midi.learnIndex = proc.learnIndexOf (IDs::decay);
    shot (proc, out, "gui_learn.png");
    proc.midi.clearAll(); proc.midi.learnIndex = -1; proc.saveGlobalSettings();
    return 0;
}
