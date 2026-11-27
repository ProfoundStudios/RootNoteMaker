// Runs RootNoteMaker's processor and editor in-process the way a user would:
// clicks root notes into the grid, checks scale detection and the generated
// chords, switches style and scale, edits a chord note with the mouse, undoes,
// plays the pattern in sync with a host transport, exports MIDI, and saves and
// reloads the state. Optionally renders the editor to a PNG.
// Usage: RootNoteMakerWorkflowTest out-state.bin [screenshot.png]   (needs a display)
#include "host_common.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> p, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier,
                          juce::Point<float> downAt = { -1, -1 })
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, downAt.x < 0 ? p : downAt, now, 1, false);
}

void click (NoteGrid& g, double beat, int pitch, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
{
    const juce::Point<float> p (g.xForBeat (beat) + 3.0f, g.yForPitch (pitch) + 2.0f);
    g.mouseDown (mouseAt (g, p, mods));
    g.mouseUp (mouseAt (g, p, {}));
}

void dragNote (NoteGrid& g, double beat, int pitch, double toBeat, int toPitch)
{
    const juce::Point<float> a (g.xForBeat (beat) + 3.0f, g.yForPitch (pitch) + 2.0f);
    const juce::Point<float> b (g.xForBeat (toBeat) + 3.0f, g.yForPitch (toPitch) + 2.0f);
    g.mouseDown (mouseAt (g, a));
    g.mouseDrag (mouseAt (g, (a + b) * 0.5f, juce::ModifierKeys::leftButtonModifier, a));
    g.mouseDrag (mouseAt (g, b, juce::ModifierKeys::leftButtonModifier, a));
    g.mouseUp (mouseAt (g, b, {}, a));
}

juce::String labels (RootNoteMakerProcessor& p)
{
    juce::StringArray s;
    for (const auto& l : p.getChordLabels())
        s.add (l.name);
    return s.joinIntoString (" ");
}

void setChoice (RootNoteMakerProcessor& p, const char* id, const juce::String& text)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->getValueForText (text));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
        return 2;
    juce::ScopedJuceInitialiser_GUI gui;

    RootNoteMakerProcessor proc;
    FakePlayHead ph;
    ph.playing = false;
    proc.setPlayHead (&ph);
    proc.prepareToPlay (sr, block);
    run (proc, ph, 0.05); // let the processor see the host tempo / time signature

    std::unique_ptr<RootNoteMakerEditor> editor (dynamic_cast<RootNoteMakerEditor*> (proc.createEditor()));
    check (editor != nullptr, "editor created");
    editor->setSize (1200, 760);
    auto& roots = editor->getGrid (Lane::roots);
    auto& chords = editor->getGrid (Lane::chords);

    std::printf ("Enter roots by clicking the grid (4 bars, 1/1 grid)\n");
    check (proc.getPatternBeats() == 16.0 && proc.getSnapBeats() == 4.0, "pattern is 4 bars of 4/4, grid 1/1");
    click (roots, 0.0, 45); // A2
    click (roots, 4.0, 41); // F2
    click (roots, 8.0, 48); // C3
    click (roots, 12.0, 43); // G2
    const auto& r = proc.getNotes (Lane::roots);
    check (r.size() == 4, "4 roots entered (" + juce::String ((int) r.size()) + ")");
    bool lengthsOk = r.size() == 4;
    for (size_t i = 0; i < r.size(); ++i)
        lengthsOk = lengthsOk && std::abs (r[i].length - 4.0) < 1e-9 && std::abs (r[i].start - 4.0 * (double) i) < 1e-9;
    check (lengthsOk, "each root is a whole note on its bar");

    check (proc.isAutoScale() && proc.currentKey().name() == "A Natural Minor (Aeolian)", "detected " + juce::String (proc.currentKey().name()));
    int fits = 0;
    for (const auto& m : proc.getScaleMatches())
        fits += m.fitsAll ? 1 : 0;
    check (fits >= 10, juce::String (fits) + " scales listed that fit all roots");
    check (labels (proc) == "Am7 Fmaj7 Cmaj7 G7", "default style (Sevenths): " + labels (proc));
    check (proc.getNotes (Lane::chords).size() == 16, "16 chord notes (4 per chord with bass)");

    std::printf ("Styles\n");
    setChoice (proc, ParamIDs::style, "Triads");
    check (labels (proc) == "Am F C G", "Triads: " + labels (proc));
    setChoice (proc, ParamIDs::style, "Ninths");
    check (labels (proc) == "Am9 Fmaj9 Cmaj9 G9", "Ninths: " + labels (proc));
    setChoice (proc, ParamIDs::style, "Dark (diminished & augmented)");
    std::printf ("    Dark: %s\n", labels (proc).toRawUTF8());
    for (int s = 0; s < (int) proc.getStylePreviews().size(); ++s)
        std::printf ("    %-30s %s\n", rnm::styleLibrary()[(size_t) s].name.c_str(), proc.getStylePreviews()[(size_t) s].summary().c_str());

    std::printf ("Choose a scale\n");
    setChoice (proc, ParamIDs::style, "Sevenths");
    proc.chooseScale ({ 9, rnm::findScale ("Dorian") });
    juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
    check (! proc.isAutoScale() && proc.currentKey().name() == "A Dorian", "manual scale: " + juce::String (proc.currentKey().name()));
    check (labels (proc) == "Am7 Fmaj7 Cmaj7 Gmaj7", "A Dorian sevenths (F borrowed): " + labels (proc));
    setChoice (proc, ParamIDs::scale, "Auto-detect");
    check (labels (proc) == "Am7 Fmaj7 Cmaj7 G7", "back to auto-detect: " + labels (proc));

    std::printf ("Edit chords with the mouse\n");
    editor->resized();
    chords.refresh();
    // Am7 over A2: upper notes. Move the top note of the first chord up a semitone.
    std::vector<rnm::Note> first;
    for (const auto& n : proc.getNotes (Lane::chords))
        if (n.start == 0.0)
            first.push_back (n);
    std::sort (first.begin(), first.end(), [] (auto& a, auto& b) { return a.pitch < b.pitch; });
    std::printf ("    Am7 voiced as:");
    for (auto& n : first)
        std::printf (" %s", rnm::midiNoteName (n.pitch).c_str());
    std::printf ("\n");
    const int g = first.back().pitch; // top note
    dragNote (chords, 0.5, g, 0.5, g + 1);
    check (proc.areChordsEdited(), "dragging a chord note marks the chords as edited");
    std::printf ("    edited labels: %s\n", labels (proc).toRawUTF8());
    check (labels (proc) != "Am7 Fmaj7 Cmaj7 G7", "chord name follows the edit: " + labels (proc).upToFirstOccurrenceOf (" ", false, false));
    proc.undo();
    check (! proc.areChordsEdited() && labels (proc) == "Am7 Fmaj7 Cmaj7 G7", "undo restores the generated chords");
    proc.redo();
    check (proc.areChordsEdited(), "redo re-applies the edit");
    proc.undo();

    // Right-click deletes; the roots lane holds one root at a time.
    click (roots, 4.0, 41, juce::ModifierKeys::rightButtonModifier | juce::ModifierKeys::popupMenuClickModifier);
    check (proc.getNotes (Lane::roots).size() == 3, "right-click deletes a root");
    proc.undo();
    click (roots, 4.0, 46); // Bb over F: replaces it
    check (proc.getNotes (Lane::roots).size() == 4 && labels (proc).contains ("Bb"), "a new root replaces the one at that time: " + labels (proc));
    proc.undo();
    check (labels (proc) == "Am7 Fmaj7 Cmaj7 G7", "undo");

    // 1/8 grid: a short root.
    setChoice (proc, ParamIDs::snap, "1/8");
    editor->resized();
    roots.refresh();
    check (proc.getSnapBeats() == 0.5, "1/8 grid");

    std::printf ("Play in sync with the host (120 BPM)\n");
    setChoice (proc, ParamIDs::snap, "1/1");
    check (proc.getNotes (Lane::roots).size() == 4, "4 roots to play");
    proc.apvts.getParameter (ParamIDs::midiOut)->setValueNotifyingHost (1.0f);
    ph.playing = true;
    ph.pos = 0;
    auto out = run (proc, ph, 8.5);
    bool barsSound = true;
    for (int bar = 0; bar < 4; ++bar)
    {
        const double e = rms (out.left, bar * 2.0 + 0.1, bar * 2.0 + 1.0);
        barsSound = barsSound && e > 0.01;
        std::printf ("    bar %d rms %.4f\n", bar + 1, e);
    }
    check (barsSound, "every bar sounds");
    std::vector<int64_t> onsets;
    int ons = 0;
    for (const auto& [t, m] : out.midiOut)
        if (m.isNoteOn())
        {
            ++ons;
            if (onsets.empty() || t - onsets.back() > 100)
                onsets.push_back (t);
        }
    check (ons >= 16, "MIDI out sends the chord notes (" + juce::String (ons) + " note-ons)");
    check (onsets.size() >= 4 && onsets[0] == 0 && std::abs (onsets[1] - (int64_t) (2.0 * sr)) <= 1
               && std::abs (onsets[2] - (int64_t) (4.0 * sr)) <= 1,
           "chords start exactly on each bar (2 s apart at 120 BPM)");
    check (onsets.size() >= 5 && std::abs (onsets[4] - (int64_t) (8.0 * sr)) <= 1, "the pattern loops after 4 bars");
    ph.playing = false;
    auto after = run (proc, ph, 3.0);
    check (rms (after.left, 2.5, 3.0) < 1e-3, "stopping the transport releases the notes");

    // Preview mode plays without the host transport.
    proc.setPreviewPlaying (true);
    auto prev = run (proc, ph, 1.0);
    check (rms (prev.left, 0.1, 0.9) > 0.01, "Play button previews with the host stopped");
    proc.setPreviewPlaying (false);
    run (proc, ph, 0.1);

    // MIDI keyboard input plays the piano.
    run (proc, ph, 3.0);
    auto keys = run (proc, ph, 1.0, { { 100, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) }, { 30000, juce::MidiMessage::noteOff (1, 60) } });
    check (rms (keys.left, 0.05, 0.5) > 0.005, "incoming MIDI plays the built-in piano");

    std::printf ("Capture roots from the host's MIDI\n");
    {
        RootNoteMakerProcessor cap;
        FakePlayHead cph;
        cap.setPlayHead (&cph);
        cap.prepareToPlay (sr, block);
        cap.setCaptureArmed (true);
        // FL plays D3 for a bar from beat 0, then Bb2 from bar 2 (slightly late), at 120 BPM.
        const auto bar = (int64_t) (2.0 * sr);
        run (cap, cph, 4.2, { { 0, juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100) },
                              { bar - 200, juce::MidiMessage::noteOff (1, 50) },
                              { bar + 300, juce::MidiMessage::noteOn (1, 46, (juce::uint8) 100) },
                              { 2 * bar - 100, juce::MidiMessage::noteOff (1, 46) } });
        const int added = cap.drainCapturedNotes();
        const auto& cr = cap.getNotes (Lane::roots);
        check (added == 2 && cr.size() == 2, "captured 2 roots from MIDI (" + juce::String ((int) cr.size()) + ")");
        check (cr.size() == 2 && cr[0].pitch == 50 && cr[0].start == 0.0 && cr[0].length == 4.0 && cr[1].pitch == 46
                   && cr[1].start == 4.0 && cr[1].length == 4.0,
               "on the grid: D3 bar 1, Bb2 bar 2 (whole notes)");
        check (labels (cap).startsWith ("Dm"), "chords generated for captured roots: " + labels (cap));
    }

    std::printf ("Export MIDI\n");
    auto mf = proc.buildMidiFile (ExportWhat::chords);
    int fileOns = 0;
    double secondChordTick = -1.0;
    for (const auto* e : *mf.getTrack (0))
        if (e->message.isNoteOn())
        {
            ++fileOns;
            if (e->message.getTimeStamp() > 0.0 && secondChordTick < 0.0)
                secondChordTick = e->message.getTimeStamp();
        }
    check (fileOns == 16, "chords MIDI has 16 notes (" + juce::String (fileOns) + ")");
    check (std::abs (secondChordTick - 3840.0) < 0.5, "second chord at bar 2 (tick " + juce::String (secondChordTick) + ")");
    auto mid = proc.writeMidiToTempFile (ExportWhat::chords);
    check (mid.existsAsFile() && mid.getSize() > 60, "drag-out file: " + mid.getFileName());
    auto both = proc.buildMidiFile (ExportWhat::both);
    int bothOns = 0;
    for (const auto* e : *both.getTrack (0))
        bothOns += e->message.isNoteOn() ? 1 : 0;
    check (bothOns == 16, "chords + roots: the root is not doubled when it is the chord's bass");
    juce::MidiFile reread;
    juce::FileInputStream in (mid);
    check (reread.readFrom (in) && reread.getNumTracks() == 1, "exported file reads back as MIDI");

    std::printf ("Save and reload\n");
    // Edit a chord so the state carries manual edits.
    auto edited = proc.getNotes (Lane::chords);
    edited[1].pitch += 1;
    proc.setNotes (Lane::chords, edited);
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    RootNoteMakerProcessor proc2;
    proc2.setStateInformation (state.getData(), (int) state.getSize());
    check (proc2.getNotes (Lane::roots) == proc.getNotes (Lane::roots), "roots restored");
    check (proc2.getNotes (Lane::chords) == proc.getNotes (Lane::chords) && proc2.areChordsEdited(), "edited chords restored");
    check (labels (proc2) == labels (proc), "labels after reload: " + labels (proc2));
    proc.undo();
    proc.getStateInformation (state);
    juce::File (argv[1]).replaceWithData (state.getData(), state.getSize());

    if (argc > 2)
    {
        setChoice (proc, ParamIDs::style, "Neo-soul");
        editor->setSize (1200, 760);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        roots.setPlayhead (5.0);
        chords.setPlayhead (5.0);
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File png (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }

    editor.reset();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
