// Headless host test: instantiate the plugin, run audio + MIDI learn,
// save/restore state, and render the editor to PNG.
#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = dynamic_cast<ProstorProcessor&> (*base);
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    juce::Random rnd (1);
    auto block = [&] { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, rnd.nextFloat() * 0.2f - 0.1f); p.processBlock (buf, midi); midi.clear(); };

    for (int i = 0; i < 50; ++i) block();
    bool finite = true;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) finite &= std::isfinite (buf.getSample (c, i));
    check (finite, "audio finite");

    // MIDI learn: decay <- CC 21
    const int decayIdx = p.midiLearn.indexOf (IDs::decay);
    p.midiLearn.startLearning (decayIdx);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 100), 0);
    block();
    p.midiLearn.applyPending();
    check (p.midiLearn.ccForParam (decayIdx) == 21, "CC 21 learned for Decay");
    check (std::abs (p.apvts.getParameter (IDs::decay)->getValue() - 100.0f / 127.0f) < 1e-4f, "CC value applied to Decay");

    // bool footswitch via CC
    const int infIdx = p.midiLearn.indexOf (IDs::infinite);
    p.midiLearn.startLearning (infIdx);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
    block(); p.midiLearn.applyPending();
    check (p.apvts.getParameter (IDs::infinite)->getValue() > 0.5f, "CC 64 -> Infinite on");
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);
    block(); p.midiLearn.applyPending();
    check (p.apvts.getParameter (IDs::infinite)->getValue() < 0.5f, "CC 64 -> Infinite off");

    // program change
    midi.addEvent (juce::MidiMessage::programChange (1, 6), 0);
    block();
    const int prog = p.midiLearn.applyPending();
    if (prog >= 0) p.setCurrentProgram (prog);
    check (p.getCurrentProgram() == 6 && (int) p.apvts.getRawParameterValue (IDs::mode)->load() == 6, "Program change -> preset 7 (Spring)");

    // state round trip
    p.setCurrentProgram (1);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    std::unique_ptr<juce::AudioProcessor> base2 (createPluginFilter());
    auto& q = dynamic_cast<ProstorProcessor&> (*base2);
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (q.midiLearn.ccForParam (q.midiLearn.indexOf (IDs::decay)) == 21, "MIDI map restored");
    check (q.midiLearn.ccForParam (q.midiLearn.indexOf (IDs::infinite)) == 64, "footswitch map restored");
    check ((int) q.apvts.getRawParameterValue (IDs::mode)->load() == 1, "mode restored");

    // GUI snapshot
    {
        p.midiLearn.startLearning (p.midiLearn.indexOf (IDs::mod));
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (PedalPanel::W, PedalPanel::H);
        for (int i = 0; i < 3; ++i) if (auto* pe = dynamic_cast<ProstorEditor*> (ed.get())) pe->refreshNow();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, argc > 2 ? juce::String (argv[2]).getFloatValue() : 2.0f);
        juce::File out (argc > 1 ? argv[1] : "prostor_gui.png");
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        check (img.isValid(), "editor rendered");
        p.midiLearn.cancelLearning();
    }

    std::printf (fails ? "%d FAILURES\n" : "ALL HOST TESTS PASSED\n", fails);
    return fails;
}
