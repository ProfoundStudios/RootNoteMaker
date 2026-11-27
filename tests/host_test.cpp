// Loads the built RootNoteMaker.vst3 like a DAW would: scan, instantiate as an
// instrument, parameters, editor, MIDI keyboard input, loading a project state
// with a pattern and playing it in sync, and save/reload through the wrapper.
// Usage: RootNoteMakerHostTest RootNoteMaker.vst3 state.bin   (needs a display)
#include "host_common.h"

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf ("usage: %s RootNoteMaker.vst3 state.bin\n", argv[0]);
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;

    juce::AudioPluginFormatManager fm;
    fm.addDefaultFormats();
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::File (argv[1]).getFullPathName());
    check (types.size() == 1, "VST3 scanned: " + juce::String (types.size()) + " plugin(s)");
    if (types.isEmpty())
        return 1;
    std::printf ("  %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(),
                 types[0]->category.toRawUTF8());
    check (types[0]->isInstrument, "registers as an instrument (FL Studio: Channel rack)");

    juce::String err;
    auto plugin = fm.createPluginInstance (*types[0], sr, block, err);
    check (plugin != nullptr, "instantiated " + err);
    if (plugin == nullptr)
        return 1;

    FakePlayHead ph;
    ph.playing = false;
    plugin->setPlayHead (&ph);
    plugin->enableAllBuses();
    plugin->prepareToPlay (sr, block);
    check (plugin->getTotalNumInputChannels() == 0 && plugin->getTotalNumOutputChannels() == 2, "no audio in, stereo out");
    check (plugin->acceptsMidi(), "accepts MIDI");
    check (plugin->getParameters().size() >= 10, "parameters exposed: " + juce::String (plugin->getParameters().size()));
    for (auto* prm : plugin->getParameters())
        std::printf ("    param: %s = %s\n", prm->getName (40).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());

    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorIfNeeded());
        check (editor != nullptr && editor->getWidth() > 800, "editor created (" + juce::String (editor != nullptr ? editor->getWidth() : 0) + " px wide)");
    }

    auto silent = run (*plugin, ph, 0.5);
    check (rms (silent.left, 0.0, 0.5) < 1e-6, "silent with no pattern and no input");
    auto keys = run (*plugin, ph, 1.0, { { 0, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) }, { 30000, juce::MidiMessage::noteOff (1, 60) } });
    check (rms (keys.left, 0.05, 0.5) > 0.005, "MIDI note plays the built-in piano");

    // Load the project state the workflow test saved (4 roots + chords) and play it.
    juce::MemoryBlock state;
    check (juce::File (argv[2]).loadFileAsData (state) && state.getSize() > 100, "read saved state");
    {
        // Wrap the plugin's own state the way a VST3 host stores a project.
        juce::XmlElement xml ("VST3PluginState");
        xml.createNewChildElement ("IComponent")->addTextElement (state.toBase64Encoding());
        juce::MemoryBlock hostState;
        juce::AudioProcessor::copyXmlToBinary (xml, hostState);
        plugin->setStateInformation (hostState.getData(), (int) hostState.getSize());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    run (*plugin, ph, 2.5); // let the earlier note ring out
    ph.playing = true;
    ph.pos = 0;
    auto a = run (*plugin, ph, 8.0);
    bool allBars = true;
    for (int bar = 0; bar < 4; ++bar)
    {
        const double e = rms (a.left, bar * 2.0 + 0.1, bar * 2.0 + 1.0);
        std::printf ("    bar %d rms %.4f\n", bar + 1, e);
        allBars = allBars && e > 0.01;
    }
    check (allBars, "loaded pattern plays all 4 bars in sync with the transport");

    // Save through the wrapper and reload into a fresh instance: it must play the same.
    juce::MemoryBlock saved;
    plugin->getStateInformation (saved);
    auto plugin2 = fm.createPluginInstance (*types[0], sr, block, err);
    plugin2->setPlayHead (&ph);
    plugin2->enableAllBuses();
    plugin2->prepareToPlay (sr, block);
    plugin2->setStateInformation (saved.getData(), (int) saved.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    ph.pos = 0;
    auto b = run (*plugin2, ph, 8.0);
    double diff = 0.0, ref = 0.0;
    for (size_t i = 0; i < std::min (a.left.size(), b.left.size()); ++i)
    {
        diff += std::abs (a.left[i] - b.left[i]);
        ref += std::abs (a.left[i]);
    }
    check (ref > 0.0 && diff / ref < 0.35, "reloaded instance plays the same pattern (difference " + juce::String (diff / juce::jmax (1e-9, ref), 3) + ")");
    plugin2.reset();

    ph.playing = false;
    auto stopped = run (*plugin, ph, 3.0);
    check (rms (stopped.left, 2.5, 3.0) < 1e-3, "transport stopped: notes released");

    plugin->releaseResources();
    plugin.reset();
    juce::ignoreUnused (argc);
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
