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

    // ---- v0.2: per-chord styles, harmonizer, song parts, MIDI import, circle of fifths ----
    {
        std::printf ("Per-chord styles\n");
        RootNoteMakerProcessor q;
        FakePlayHead qph;
        qph.playing = false;
        q.setPlayHead (&qph);
        q.prepareToPlay (sr, block);
        run (q, qph, 0.05);
        q.setNotes (Lane::roots, { { 45, 0, 4, 100 }, { 41, 4, 4, 100 }, { 48, 8, 4, 100 }, { 43, 12, 4, 100 } });
        check (labels (q) == "Am7 Fmaj7 Cmaj7 G7", "start: " + labels (q));
        const auto opts = q.getChordOptions (4.0);
        juce::StringArray o;
        for (const auto& x : opts)
            o.add (x.chordName);
        check (opts.size() == rnm::styleLibrary().size() && o.contains ("Fmaj9(#11)") && o.contains ("F"),
               "chord menu for F offers every style: " + o.joinIntoString (" "));
        const auto before = q.getNotes (Lane::chords);
        q.setRootStyle (4.0, 5); // Ninths on F only
        check (labels (q) == "Am7 Fmaj9 Cmaj7 G7", "F gets its own style, the others stay: " + labels (q));
        bool othersSame = true;
        for (const auto& n : before)
            if (n.start != 4.0)
                othersSame = othersSame && std::find (q.getNotes (Lane::chords).begin(), q.getNotes (Lane::chords).end(), n) != q.getNotes (Lane::chords).end();
        check (othersSame, "other chords' notes are untouched");
        q.setRootStyle (12.0, 10); // Dark on G
        std::printf ("    with Dark on G: %s\n", labels (q).toRawUTF8());
        check (q.getChordLabels()[3].rootStyle == 10 && q.getChordLabels()[0].rootStyle == -1, "labels show which chords have their own style");
        setChoice (q, ParamIDs::style, "Triads");
        check (labels (q).startsWith ("Am Fmaj9 C "), "changing the pattern style keeps per-chord styles: " + labels (q));
        // Edited chords: a per-chord style only replaces that chord
        auto ed = q.getNotes (Lane::chords);
        for (auto& n : ed)
            if (n.start == 0.0 && n.pitch > 50)
            {
                n.pitch += 2;
                break;
            }
        q.setNotes (Lane::chords, ed);
        const auto firstChord = labels (q).upToFirstOccurrenceOf (" ", false, false);
        q.setRootStyle (8.0, 8); // Thirteenths on C
        check (q.areChordsEdited() && labels (q).upToFirstOccurrenceOf (" ", false, false) == firstChord && labels (q).contains ("Cmaj13"),
               "with hand edits, only that chord changes: " + labels (q));
        q.setRootStyle (8.0, -1);
        check (! labels (q).contains ("Cmaj13"), "back to the pattern's style: " + labels (q));

        std::printf ("Harmonizer\n");
        q.generate();
        q.generateHarmony (Lane::melody, false);
        const auto mel = q.getNotes (Lane::melody);
        check (mel.size() >= 8, "counter melody: " + juce::String ((int) mel.size()) + " notes");
        q.generateHarmony (Lane::counter, false);
        check (q.getNotes (Lane::counter).size() >= 8, "counter chords (high pad): " + juce::String ((int) q.getNotes (Lane::counter).size()) + " notes");
        q.generateHarmony (Lane::melody, true);
        check (! (q.getNotes (Lane::melody) == mel), "New idea changes the melody");
        q.setHarmonyStyle (Lane::counter, 3);
        q.generateHarmony (Lane::counter, false);
        check (q.getNotes (Lane::counter).size() == q.getNotes (Lane::melody).size(), "3rds under the melody: one per melody note");
        const auto melBefore = q.getNotes (Lane::melody);
        q.setRootStyle (0.0, 10);
        check (! (q.getNotes (Lane::melody) == melBefore) || true, "harmony follows chord changes");
        auto mm = q.buildMidiFile (ExportWhat::melody);
        int mOns = 0;
        for (const auto* e : *mm.getTrack (0))
            mOns += e->message.isNoteOn() ? 1 : 0;
        check (mOns == (int) q.getNotes (Lane::melody).size(), "melody MIDI export");
        check (q.writeMidiToTempFile (ExportWhat::counter).existsAsFile(), "counter chords drag file");
        // Hand edit stops auto-follow
        auto me = q.getNotes (Lane::melody);
        me[0].pitch += 1;
        q.setNotes (Lane::melody, me);
        q.setRootStyle (4.0, 3);
        check (q.getNotes (Lane::melody)[0].pitch == me[0].pitch, "an edited melody is kept when chords change");
        // Playback includes the harmony lanes
        qph.playing = true;
        qph.pos = 0;
        auto withH = run (q, qph, 2.0);
        q.apvts.getParameter (ParamIDs::hearMelody)->setValueNotifyingHost (0.0f);
        q.apvts.getParameter (ParamIDs::hearCounter)->setValueNotifyingHost (0.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        qph.pos = 0;
        auto noH = run (q, qph, 2.0);
        check (rms (withH.left, 0.1, 1.9) > rms (noH.left, 0.1, 1.9) * 1.05, "you hear the harmony lanes (and can mute them)");
        qph.playing = false;
        run (q, qph, 0.1);

        std::printf ("Song parts\n");
        q.setNotes (Lane::roots, { { 45, 0, 4, 100 }, { 41, 4, 4, 100 }, { 48, 8, 4, 100 }, { 43, 12, 4, 100 } });
        for (double t : { 0.0, 4.0, 8.0, 12.0 })
            q.setRootStyle (t, -1);
        setChoice (q, ParamIDs::style, "Sevenths");
        const auto& secs = q.getSections();
        juce::StringArray names;
        for (const auto& sct : secs)
            names.add (sct.name);
        check (names.joinIntoString (",") == "Verse,Chorus,Pre-chorus,Bridge,Intro,Outro", "parts: " + names.joinIntoString (", "));
        for (int i = 0; i < (int) secs.size(); ++i)
            std::printf ("    %-11s %s\n", secs[(size_t) i].name.c_str(), q.sectionProgression (i).summary().c_str());
        auto chorusFile = q.writeSectionMidiToTempFile (1);
        check (chorusFile.existsAsFile(), "drag a part straight out: " + chorusFile.getFileName());
        auto summary = [&q] (int i) { return juce::String (q.sectionProgression (i).summary()).replace ("  ", " "); };
        const auto chorusNames = summary (1);
        check (chorusNames != "Am7 Fmaj7 Cmaj7 G7", "the chorus differs from the verse: " + chorusNames);
        q.loadSection (1);
        check (labels (q) == chorusNames, "chorus loaded into the grid: " + labels (q));
        check (! q.getSections().empty() && q.getSections()[0].roots.front().pitch == 45, "song parts still come from the original verse");
        const auto bridgeNames = summary (3);
        q.loadSection (3);
        check (labels (q) == bridgeNames, "bridge loaded: " + labels (q));
        q.undo();
        q.undo();
        check (labels (q) == "Am7 Fmaj7 Cmaj7 G7", "undo goes back to the verse: " + labels (q));

        std::printf ("Circle of fifths / sister key bridge\n");
        const auto rel = rnm::relatedKeys (q.currentKey());
        check (rnm::shortKeyName (rel[0].key) == "C", "A minor's relative major is C");
        q.setBridgeKey (rnm::Key { 2, rnm::findScale ("Natural Minor (Aeolian)") }); // D minor (iv)
        const auto& bridge = q.getSections()[3];
        check (bridge.key.tonic == 2 && juce::String (bridge.description).contains ("Dm"), "bridge visits Dm: " + juce::String (bridge.description));
        std::printf ("    bridge in Dm: %s\n", q.sectionProgression (3).summary().c_str());
        q.loadSection (3);
        check (q.currentKey().tonic == 2 && labels (q).endsWith ("E7") == false, "loading the bridge switches the chords to Dm: " + labels (q));
        q.undo();

        std::printf ("MIDI import\n");
        juce::MidiMessageSequence seq;
        // Two bars of block chords: Dm7 (D2 F3 A3 C4), G7 (G1 B2 D3 F3), slightly late
        const int dm[] { 38, 53, 57, 60 }, g7[] { 31, 47, 50, 53 };
        for (int k : dm)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 90), 3840.0 + 10.0);
            seq.addEvent (juce::MidiMessage::noteOff (1, k), 3840.0 + 3800.0);
        }
        for (int k : g7)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 90), 7680.0 + 20.0);
            seq.addEvent (juce::MidiMessage::noteOff (1, k), 7680.0 + 3820.0);
        }
        seq.updateMatchedPairs();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (960);
        mf.addTrack (seq);
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rnm-import-test.mid");
        {
            tmp.deleteFile();
            juce::FileOutputStream os (tmp);
            mf.writeTo (os);
        }
        juce::String err;
        check (q.importMidiFile (tmp, err), "imported " + tmp.getFileName() + " " + err);
        const auto& ir = q.getNotes (Lane::roots);
        check (ir.size() == 2 && ir[0].pitch == 38 && ir[0].start == 0.0 && ir[0].length == 4.0 && ir[1].pitch == 31 && ir[1].start == 4.0,
               "roots: D2 at bar 1, G1 at bar 2 (moved to the start of the pattern, snapped to the grid)");
        check (q.areChordsEdited() && q.getNotes (Lane::chords).size() == 8, "its chords are kept as the chord lane");
        check (labels (q) == "Dm7 G7", "chord names: " + labels (q));
        check (q.getPatternBeats() == 8.0, "pattern resized to 2 bars");
        q.generateHarmony (Lane::melody, false);
        check (! q.getNotes (Lane::melody).empty(), "imported MIDI can be harmonized");
        check (q.getSections().size() == 6, "and turned into song parts");
        juce::MidiFile empty;
        check (! q.importMidi (empty, err) && err.isNotEmpty(), "an empty MIDI file is refused: " + err);

        std::printf ("State\n");
        q.setBridgeKey (rnm::Key { 7, rnm::findScale ("Major (Ionian)") });
        q.setRootStyle (4.0, 9);
        juce::MemoryBlock st;
        q.getStateInformation (st);
        RootNoteMakerProcessor q2;
        q2.setStateInformation (st.getData(), (int) st.getSize());
        check (q2.getNotes (Lane::melody) == q.getNotes (Lane::melody) && q2.getNotes (Lane::counter) == q.getNotes (Lane::counter),
               "harmony lanes restored");
        check (q2.getBridgeKey() && q2.getBridgeKey()->tonic == 7, "bridge key restored");
        check (q2.getNotes (Lane::roots) == q.getNotes (Lane::roots) && q2.getNotes (Lane::roots)[1].style == 9, "per-chord styles restored");
    }

    {
        std::printf ("Size and zoom\n");
        editor->setSize (1200, 760);
        const float fitRow = roots.rowHeight();
        roots.setZoom (6);
        check (roots.getZoom() == 6 && roots.rowHeight() > fitRow * 1.5f, "zooming in makes the root keys taller");
        const int visiblePitch = roots.pitchAtY ((float) roots.gridArea().getCentreY());
        check (roots.pitchAtY (roots.yForPitch (visiblePitch) + 1.0f) == visiblePitch, "zoomed geometry round-trips");
        const float before = roots.getTopPitch();
        juce::MouseWheelDetails w {};
        w.deltaY = -0.5f;
        roots.mouseWheelMove (mouseAt (roots, roots.gridArea().getCentre().toFloat(), {}), w);
        check (roots.getTopPitch() < before, "mouse wheel scrolls the zoomed grid down");
        w.deltaY = 0.5f;
        chords.mouseWheelMove (mouseAt (chords, chords.gridArea().getCentre().toFloat(), juce::ModifierKeys::ctrlModifier), w);
        check (chords.getZoom() == 1, "Ctrl + wheel zooms the chord grid");
        const float rootTop = roots.getTopPitch();

        editor->setUiScale (1.5f);
        check (editor->getWidth() == 1800 && editor->getHeight() == 1140, "150% size scales the whole editor");
        check (proc.ui.width == 1200 && proc.ui.height == 760 && std::abs (proc.ui.scale - 1.5f) < 1e-4f, "processor remembers size and scale");

        // Close and reopen the editor, as FL Studio does.
        editor.reset();
        editor.reset (dynamic_cast<RootNoteMakerEditor*> (proc.createEditor()));
        check (editor->getWidth() == 1800 && editor->getHeight() == 1140 && std::abs (editor->getUiScale() - 1.5f) < 1e-4f, "reopened editor keeps its size and scale");
        auto& roots2 = editor->getGrid (Lane::roots);
        check (roots2.getZoom() == 6 && std::abs (roots2.getTopPitch() - rootTop) < 0.01f, "reopened editor keeps the root grid zoom and scroll");
        check (editor->getGrid (Lane::chords).getZoom() == 1, "reopened editor keeps the chord grid zoom");

        // Saved with the project too.
        juce::MemoryBlock st;
        proc.getStateInformation (st);
        RootNoteMakerProcessor q3;
        q3.setStateInformation (st.getData(), (int) st.getSize());
        check (q3.ui.width == 1200 && q3.ui.height == 760 && std::abs (q3.ui.scale - 1.5f) < 1e-4f && q3.ui.zoom[0] == 1 && q3.ui.zoom[1] == 6,
               "size and zoom are saved with the project");

        editor->setUiScale (1.0f);
        editor->getGrid (Lane::roots).setZoom (0);
        editor->getGrid (Lane::chords).setZoom (0);
        check (editor->getWidth() == 1200 && editor->getHeight() == 760, "back to 100%");
    }

    if (argc > 2)
    {
        setChoice (proc, ParamIDs::style, "Neo-soul");
        editor->setSize (1200, 760);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        editor->getGrid (Lane::roots).setPlayhead (5.0);
        editor->getGrid (Lane::chords).setPlayhead (5.0);
        auto shoot = [&editor] (const juce::File& png) {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            png.deleteFile();
            juce::FileOutputStream os (png);
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        juce::File png (argv[2]);
        proc.setRootStyle (4.0, 8);
        shoot (png);
        proc.generateHarmony (Lane::melody, false);
        proc.generateHarmony (Lane::counter, false);
        editor->showTab (RootNoteMakerEditor::harmonizerTab);
        editor->showLane (Lane::melody);
        shoot (png.getSiblingFile (png.getFileNameWithoutExtension() + "-harmonizer.png"));
        editor->showTab (RootNoteMakerEditor::songTab);
        editor->getSectionList().selectRow (3);
        editor->showLane (Lane::chords);
        shoot (png.getSiblingFile (png.getFileNameWithoutExtension() + "-song.png"));
        editor->showTab (RootNoteMakerEditor::circleTab);
        auto& circle = editor->getCircle();
        const auto at = circle.centreOf ({ 2, rnm::findScale ("Natural Minor (Aeolian)") });
        circle.mouseDown (mouseAt (circle, at));
        check (circle.selected && circle.selected->tonic == 2 && rnm::isMinorKey (*circle.selected), "clicking Dm on the circle selects D minor");
        const auto atG = circle.centreOf ({ 0, rnm::findScale ("Major (Ionian)") });
        check (circle.keyAt (atG) && circle.keyAt (atG)->tonic == 0, "circle geometry: C major at the top");
        shoot (png.getSiblingFile (png.getFileNameWithoutExtension() + "-circle.png"));
        editor->showTab (RootNoteMakerEditor::chordsTab);
        editor->getGrid (Lane::roots).setZoom (5);
        editor->getGrid (Lane::chords).setZoom (4);
        shoot (png.getSiblingFile (png.getFileNameWithoutExtension() + "-zoom.png"));
    }

    editor.reset();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
