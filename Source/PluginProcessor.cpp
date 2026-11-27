#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const double snapValues[] { 4.0, 2.0, 1.0, 0.5 }; // 1/1, 1/2, 1/4, 1/8 note in beats
const int barValues[] { 1, 2, 4, 8, 16 };

juce::StringArray keyNames()
{
    juce::StringArray s;
    for (int i = 0; i < 12; ++i)
        s.add (rnm::pitchClassName (i));
    return s;
}

juce::StringArray scaleChoices()
{
    juce::StringArray s { "Auto-detect" };
    for (const auto& d : rnm::scaleLibrary())
        s.add (d.name);
    return s;
}

juce::StringArray styleChoices()
{
    juce::StringArray s;
    for (const auto& d : rnm::styleLibrary())
        s.add (d.name);
    return s;
}

juce::StringArray voicingChoices()
{
    juce::StringArray s;
    for (const auto& v : rnm::voicingNames())
        s.add (v);
    return s;
}

juce::String notesToString (const std::vector<rnm::Note>& notes)
{
    juce::StringArray parts;
    for (const auto& n : notes)
        parts.add (juce::String (n.pitch) + ":" + juce::String (n.start, 4) + ":" + juce::String (n.length, 4) + ":" + juce::String (n.velocity)
                   + (n.style >= 0 ? ":" + juce::String (n.style) : juce::String()));
    return parts.joinIntoString (";");
}

std::vector<rnm::Note> notesFromString (const juce::String& s)
{
    std::vector<rnm::Note> out;
    for (const auto& part : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto f = juce::StringArray::fromTokens (part, ":", "");
        if (f.size() < 3)
            continue;
        rnm::Note n;
        n.pitch = juce::jlimit (0, 127, f[0].getIntValue());
        n.start = juce::jmax (0.0, f[1].getDoubleValue());
        n.length = juce::jmax (0.0625, f[2].getDoubleValue());
        n.velocity = f.size() > 3 ? juce::jlimit (1, 127, f[3].getIntValue()) : 100;
        n.style = f.size() > 4 ? juce::jlimit (-1, (int) rnm::styleLibrary().size() - 1, f[4].getIntValue()) : -1;
        out.push_back (n);
    }
    return out;
}
} // namespace

RootNoteMakerProcessor::RootNoteMakerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RootNoteMaker", createLayout())
{
    for (auto* id : { ParamIDs::key, ParamIDs::scale, ParamIDs::style, ParamIDs::voicing, ParamIDs::bass, ParamIDs::bars,
                      ParamIDs::hearRoots, ParamIDs::hearChords, ParamIDs::hearMelody, ParamIDs::hearCounter })
        apvts.addParameterListener (id, this);
    rebuild (true);
}

RootNoteMakerProcessor::~RootNoteMakerProcessor()
{
    *alive = false;
    cancelPendingUpdate();
    for (auto* id : { ParamIDs::key, ParamIDs::scale, ParamIDs::style, ParamIDs::voicing, ParamIDs::bass, ParamIDs::bars,
                      ParamIDs::hearRoots, ParamIDs::hearChords, ParamIDs::hearMelody, ParamIDs::hearCounter })
        apvts.removeParameterListener (id, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout RootNoteMakerProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::key, 1 }, "Key", keyNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::scale, 1 }, "Scale", scaleChoices(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::style, 1 }, "Style", styleChoices(), 3));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::voicing, 1 }, "Voicing", voicingChoices(), 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bass, 1 }, "Root in bass", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::bars, 1 }, "Bars", StringArray { "1", "2", "4", "8", "16" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::snap, 1 }, "Grid", StringArray { "1/1", "1/2", "1/4", "1/8" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::hearRoots, 1 }, "Hear roots", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::hearChords, 1 }, "Hear chords", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverb, 1 }, "Reverb", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.25f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::midiOut, 1 }, "MIDI out", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::hearMelody, 1 }, "Hear counter melody", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::hearCounter, 1 }, "Hear counter chords", true));
    return l;
}

int RootNoteMakerProcessor::paramIndex (const char* id) const
{
    return (int) apvts.getRawParameterValue (id)->load();
}

bool RootNoteMakerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

// ---- Model ---------------------------------------------------------------------------

const std::vector<rnm::Note>& RootNoteMakerProcessor::getNotes (Lane lane) const
{
    switch (lane)
    {
        case Lane::roots: return roots;
        case Lane::chords: return chordNotes;
        case Lane::melody: return melodyNotes;
        case Lane::counter: return counterNotes;
    }
    return roots;
}

std::vector<rnm::Note>& RootNoteMakerProcessor::laneRef (Lane lane)
{
    return const_cast<std::vector<rnm::Note>&> (getNotes (lane));
}

RootNoteMakerProcessor::Snapshot RootNoteMakerProcessor::snapshotModel() const
{
    return { roots, chordNotes, melodyNotes, counterNotes, chordsEdited, melodyAuto, counterAuto,
             paramIndex (ParamIDs::key), paramIndex (ParamIDs::scale), paramIndex (ParamIDs::bars) };
}

void RootNoteMakerProcessor::restoreModel (const Snapshot& s)
{
    roots = s.roots;
    chordNotes = s.chords;
    melodyNotes = s.melody;
    counterNotes = s.counter;
    chordsEdited = s.edited;
    melodyAuto = s.melodyAuto;
    counterAuto = s.counterAuto;
    restoring = true;
    auto set = [this] (const char* id, int index) {
        if (paramIndex (id) != index)
        {
            auto* p = apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        }
    };
    set (ParamIDs::key, s.keyParam);
    set (ParamIDs::scale, s.scaleParam);
    set (ParamIDs::bars, s.barsParam);
    restoring = false;
    cancelPendingUpdate();
    regenerateOnUpdate = false;
    rebuild (false);
}

void RootNoteMakerProcessor::pushUndo()
{
    undoStack.push_back (snapshotModel());
    if (undoStack.size() > 200)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void RootNoteMakerProcessor::setNotes (Lane lane, std::vector<rnm::Note> notes, bool undoable)
{
    if (notes == getNotes (lane))
        return;
    if (undoable)
        pushUndo();
    laneRef (lane) = std::move (notes);
    switch (lane)
    {
        case Lane::roots: rebuild (! chordsEdited); break;
        case Lane::chords: chordsEdited = true; rebuild (false); break;
        case Lane::melody: melodyAuto = false; publishSnapshot(); sendChangeMessage(); break;
        case Lane::counter: counterAuto = false; publishSnapshot(); sendChangeMessage(); break;
    }
}

void RootNoteMakerProcessor::clearLane (Lane lane)
{
    pushUndo();
    laneRef (lane).clear();
    if (lane == Lane::roots)
    {
        chordsEdited = false;
        rebuild (true);
        return;
    }
    if (lane == Lane::chords)
        chordsEdited = true;
    if (lane == Lane::melody)
        melodyAuto = false;
    if (lane == Lane::counter)
        counterAuto = false;
    rebuild (false);
}

void RootNoteMakerProcessor::generate()
{
    pushUndo();
    chordsEdited = false;
    rebuild (true);
}

void RootNoteMakerProcessor::undo()
{
    if (undoStack.empty())
        return;
    redoStack.push_back (snapshotModel());
    auto s = undoStack.back();
    undoStack.pop_back();
    restoreModel (s);
}

void RootNoteMakerProcessor::redo()
{
    if (redoStack.empty())
        return;
    undoStack.push_back (snapshotModel());
    auto s = redoStack.back();
    redoStack.pop_back();
    restoreModel (s);
}

// ---- Per-chord styles ---------------------------------------------------------------------

void RootNoteMakerProcessor::setRootStyle (double rootStart, int style)
{
    auto it = std::find_if (roots.begin(), roots.end(), [rootStart] (const rnm::Note& n) { return std::abs (n.start - rootStart) < 1e-6; });
    if (it == roots.end() || it->style == style)
        return;
    pushUndo();
    it->style = style;
    if (! chordsEdited)
    {
        rebuild (true);
        return;
    }
    // Chords were edited by hand: replace only this chord's notes.
    const double a = it->start, b = it->end();
    const auto p = rnm::generate (roots, currentKey(), paramIndex (ParamIDs::style), genOptions());
    std::vector<rnm::Note> kept;
    for (const auto& n : chordNotes)
        if (! (n.start >= a - 1e-9 && n.start < b - 1e-9))
            kept.push_back (n);
    for (const auto& n : p.notes)
        if (n.start >= a - 1e-9 && n.start < b - 1e-9)
            kept.push_back (n);
    chordNotes = kept;
    rebuild (false);
}

std::vector<RootNoteMakerProcessor::ChordOption> RootNoteMakerProcessor::getChordOptions (double rootStart) const
{
    std::vector<ChordOption> out;
    auto sorted = roots;
    std::sort (sorted.begin(), sorted.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });
    for (size_t i = 0; i < sorted.size(); ++i)
        if (std::abs (sorted[i].start - rootStart) < 1e-6)
        {
            const auto key = currentKey();
            for (int s = 0; s < (int) rnm::styleLibrary().size(); ++s)
                out.push_back ({ s, juce::String (rnm::styleChord (s, sorted, i, key).name()) });
            break;
        }
    return out;
}

// ---- Harmonizer -------------------------------------------------------------------------------

void RootNoteMakerProcessor::setHarmonyStyle (Lane lane, int style)
{
    if (lane == Lane::melody)
        melodyStyle = juce::jlimit (0, (int) rnm::melodyStyleNames().size() - 1, style);
    else
        counterStyle = juce::jlimit (0, (int) rnm::counterChordStyleNames().size() - 1, style);
    sendChangeMessage();
}

void RootNoteMakerProcessor::generateHarmony (Lane lane, bool newIdea)
{
    pushUndo();
    if (lane == Lane::melody)
    {
        if (newIdea)
            ++melodySeed;
        melodyAuto = true;
    }
    else
    {
        if (newIdea)
            ++counterSeed;
        counterAuto = true;
    }
    refreshHarmony();
    publishSnapshot();
    sendChangeMessage();
}

void RootNoteMakerProcessor::refreshHarmony()
{
    if (! melodyAuto && ! counterAuto)
        return;
    const auto chords = rnm::harmonyChords (roots, chordNotes);
    const auto key = currentKey();
    if (melodyAuto)
        melodyNotes = rnm::counterMelody (chords, key, melodyStyle, melodySeed);
    if (counterAuto)
        counterNotes = rnm::counterChords (chords, key, counterStyle, counterSeed, melodyNotes);
}

// ---- Song parts -------------------------------------------------------------------------------

void RootNoteMakerProcessor::useGridAsSongSource()
{
    songSource = roots;
    songSourceKey = currentKey();
    rebuild (false);
}

juce::String RootNoteMakerProcessor::getSongSourceSummary() const
{
    const auto& src = songSource.empty() ? roots : songSource;
    if (src.empty())
        return "Enter a progression first.";
    const auto key = songSource.empty() ? currentKey() : songSourceKey;
    auto sorted = src;
    std::sort (sorted.begin(), sorted.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });
    juce::StringArray names;
    for (const auto& r : sorted)
        names.add (rnm::pitchClassName (r.pitch));
    return "From " + names.joinIntoString (" ") + " in " + juce::String (rnm::shortKeyName (key));
}

void RootNoteMakerProcessor::loadSection (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) sections.size()))
        return;
    const auto sec = sections[(size_t) index];
    if (songSource.empty())
    {
        songSource = roots;
        songSourceKey = currentKey();
    }
    pushUndo();
    roots = sec.roots;
    chordsEdited = false;
    // The section's key becomes the chords' key; the pattern grows to fit it.
    restoring = true;
    auto set = [this] (const char* id, int idx) {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) idx));
        p->endChangeGesture();
    };
    set (ParamIDs::key, sec.key.tonic);
    set (ParamIDs::scale, sec.key.scale + 1);
    const double beats = sec.lengthBeats();
    int barsIdx = 4;
    for (int i = 0; i < 5; ++i)
        if (barValues[i] * hostBeatsPerBar.load() >= beats - 1e-9)
        {
            barsIdx = i;
            break;
        }
    set (ParamIDs::bars, barsIdx);
    restoring = false;
    cancelPendingUpdate();
    regenerateOnUpdate = false;
    rebuild (true);
}

rnm::Progression RootNoteMakerProcessor::sectionProgression (int index) const
{
    if (! juce::isPositiveAndBelow (index, (int) sections.size()))
        return {};
    const auto& sec = sections[(size_t) index];
    return rnm::generate (sec.roots, sec.key, paramIndex (ParamIDs::style), genOptions());
}

juce::MidiFile RootNoteMakerProcessor::buildSectionMidiFile (int index) const
{
    constexpr int tpq = 960;
    juce::MidiFile file;
    file.setTicksPerQuarterNote (tpq);
    juce::MidiMessageSequence seq;
    if (juce::isPositiveAndBelow (index, (int) sections.size()))
    {
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, juce::String (sections[(size_t) index].name)), 0.0);
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / hostBpm.load())), 0.0);
        for (const auto& n : sectionProgression (index).notes)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) juce::jlimit (1, 127, n.velocity)), n.start * tpq);
            seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), std::max (n.start * tpq + 1.0, n.end() * tpq - 1.0));
        }
    }
    seq.sort();
    seq.updateMatchedPairs();
    file.addTrack (seq);
    return file;
}

juce::File RootNoteMakerProcessor::writeSectionMidiToTempFile (int index) const
{
    if (! juce::isPositiveAndBelow (index, (int) sections.size()))
        return {};
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RootNoteMaker");
    dir.createDirectory();
    const auto& sec = sections[(size_t) index];
    auto f = dir.getChildFile (juce::File::createLegalFileName ("RootNoteMaker - " + juce::String (sec.name) + " - "
                                                                + juce::String (rnm::shortKeyName (sec.key))) + ".mid");
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (! out.openedOk() || ! buildSectionMidiFile (index).writeTo (out))
        return {};
    return f;
}

// ---- MIDI import --------------------------------------------------------------------------------

bool RootNoteMakerProcessor::importMidiFile (const juce::File& f, juce::String& error)
{
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        error = "Couldn't read " + f.getFileName() + " as a MIDI file.";
        return false;
    }
    return importMidi (mf, error);
}

bool RootNoteMakerProcessor::importMidi (const juce::MidiFile& mfIn, juce::String& error)
{
    juce::MidiFile mf (mfIn);
    const double tpq = mf.getTimeFormat() > 0 ? (double) mf.getTimeFormat() : 960.0;
    std::vector<rnm::Note> notes;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            const auto* e = seq.getEventPointer (i);
            if (! e->message.isNoteOn() || e->message.getChannel() == 10)
                continue;
            const double a = e->message.getTimeStamp() / tpq;
            const double b = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / tpq : a + 1.0;
            notes.push_back ({ e->message.getNoteNumber(), a, std::max (0.0625, b - a), e->message.getVelocity() });
        }
    }
    if (notes.empty())
    {
        error = "The MIDI file has no notes.";
        return false;
    }
    std::sort (notes.begin(), notes.end(), [] (const rnm::Note& x, const rnm::Note& y) { return x.start < y.start || (x.start == y.start && x.pitch < y.pitch); });
    // Move the first bar with notes to the start of the pattern.
    const double beatsPerBar = hostBeatsPerBar.load();
    const double offset = std::floor (notes.front().start / beatsPerBar + 1e-9) * beatsPerBar;
    for (auto& n : notes)
        n.start -= offset;

    // Group notes that start together (within a 1/16) into onsets.
    const double grid = getSnapBeats();
    std::vector<rnm::Note> newRoots;
    bool hasChords = false;
    for (size_t i = 0; i < notes.size();)
    {
        size_t j = i;
        int lowest = notes[i].pitch;
        double longest = notes[i].length;
        while (j < notes.size() && notes[j].start - notes[i].start < 0.25)
        {
            lowest = std::min (lowest, notes[j].pitch);
            longest = std::max (longest, notes[j].length);
            ++j;
        }
        hasChords = hasChords || j - i >= 3;
        const double start = std::round (notes[i].start / grid) * grid;
        newRoots.push_back ({ lowest, start, std::max (grid, std::round (longest / grid) * grid), 100 });
        i = j;
    }
    // One root at a time: each root lasts until the next one starts.
    std::vector<rnm::Note> mono;
    for (size_t i = 0; i < newRoots.size(); ++i)
    {
        auto r = newRoots[i];
        if (! mono.empty() && r.start < mono.back().start + 1e-9)
            continue; // same grid slot
        if (i + 1 < newRoots.size() && newRoots[i + 1].start > r.start + 1e-9)
            r.length = std::min (r.length, newRoots[i + 1].start - r.start);
        mono.push_back (r);
    }
    for (auto& r : mono)
    {
        while (r.pitch > 64) r.pitch -= 12;
        while (r.pitch < 28) r.pitch += 12;
    }

    pushUndo();
    double endBeat = 0.0;
    for (const auto& r : mono)
        endBeat = std::max (endBeat, r.end());
    restoring = true;
    int barsIdx = 4;
    for (int i = 0; i < 5; ++i)
        if (barValues[i] * beatsPerBar >= endBeat - 1e-9)
        {
            barsIdx = i;
            break;
        }
    auto* bp = apvts.getParameter (ParamIDs::bars);
    bp->setValueNotifyingHost (bp->convertTo0to1 ((float) barsIdx));
    restoring = false;
    cancelPendingUpdate();
    regenerateOnUpdate = false;

    roots = mono;
    if (hasChords)
    {
        chordNotes = notes;
        chordsEdited = true;
    }
    else
        chordsEdited = false;
    songSource.clear();
    rebuild (! hasChords);
    return true;
}

// ---- Circle of fifths ---------------------------------------------------------------------------

void RootNoteMakerProcessor::setBridgeKey (std::optional<rnm::Key> k)
{
    bridgeKey = k;
    rebuild (false);
}

rnm::GenOptions RootNoteMakerProcessor::genOptions() const
{
    rnm::GenOptions opt;
    opt.voicing = (rnm::Voicing) paramIndex (ParamIDs::voicing);
    opt.addBass = apvts.getRawParameterValue (ParamIDs::bass)->load() > 0.5f;
    return opt;
}

bool RootNoteMakerProcessor::isAutoScale() const { return paramIndex (ParamIDs::scale) == 0; }

rnm::Key RootNoteMakerProcessor::currentKey() const
{
    if (! isAutoScale())
        return { paramIndex (ParamIDs::key), paramIndex (ParamIDs::scale) - 1 };
    if (! matches.empty())
        return matches.front().key;
    return { paramIndex (ParamIDs::key), rnm::findScale ("Major (Ionian)") };
}

void RootNoteMakerProcessor::chooseScale (const rnm::Key& k)
{
    auto set = [this] (const char* id, int index) {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        p->endChangeGesture();
    };
    set (ParamIDs::key, k.tonic);
    set (ParamIDs::scale, k.scale + 1);
}

double RootNoteMakerProcessor::getPatternBeats() const
{
    return barValues[juce::jlimit (0, 4, paramIndex (ParamIDs::bars))] * hostBeatsPerBar.load();
}

double RootNoteMakerProcessor::getSnapBeats() const
{
    return snapValues[juce::jlimit (0, 3, paramIndex (ParamIDs::snap))];
}

juce::String RootNoteMakerProcessor::styleSummary (const rnm::Progression& p)
{
    return juce::String (p.summary());
}

std::vector<ChordLabel> RootNoteMakerProcessor::getChordLabels() const
{
    std::vector<ChordLabel> out;
    auto sorted = roots;
    std::sort (sorted.begin(), sorted.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });

    if (! chordsEdited && ! previews.empty())
    {
        const auto& p = previews[(size_t) juce::jlimit (0, (int) previews.size() - 1, paramIndex (ParamIDs::style))];
        for (const auto& c : p.chords)
        {
            int own = -1;
            for (const auto& r : sorted)
                if (std::abs (r.start - c.start) < 1e-6 && r.pitch == c.rootPitch)
                    own = r.style;
            out.push_back ({ c.start, c.length, juce::String (c.chord.name()), own });
        }
        return out;
    }
    // Edited chords: name whatever is sounding over each root.
    for (const auto& r : sorted)
    {
        std::vector<int> pitches;
        const double probe = r.start + std::min (r.length * 0.5, 0.25);
        for (const auto& n : chordNotes)
            if (n.start <= probe && n.end() > probe)
                pitches.push_back (n.pitch);
        if (! pitches.empty())
            out.push_back ({ r.start, r.length, juce::String (rnm::identifyChord (pitches, rnm::pitchClass (r.pitch))), r.style });
    }
    return out;
}

void RootNoteMakerProcessor::parameterChanged (const juce::String& id, float)
{
    // May be called on the audio thread: do the work on the message thread.
    if (restoring)
        return;
    if (id == ParamIDs::key || id == ParamIDs::scale || id == ParamIDs::style || id == ParamIDs::voicing || id == ParamIDs::bass)
        regenerateOnUpdate = true;
    triggerAsyncUpdate();
}

void RootNoteMakerProcessor::handleAsyncUpdate()
{
    const bool regen = regenerateOnUpdate.exchange (false);
    if (regen && chordsEdited)
    {
        // A new style / scale / voicing replaces the manual edits, but can be undone.
        pushUndo();
        chordsEdited = false;
    }
    rebuild (regen || ! chordsEdited);
}

void RootNoteMakerProcessor::rebuild (bool regenerateChords)
{
    matches = rnm::detectScales (roots, 40);
    const auto key = currentKey();
    const auto opt = genOptions();
    previews = rnm::generateAll (roots, key, opt);
    if (regenerateChords && ! chordsEdited)
        chordNotes = previews[(size_t) juce::jlimit (0, (int) previews.size() - 1, paramIndex (ParamIDs::style))].notes;
    refreshHarmony();
    if (songSource.empty())
        sections = rnm::songSections (roots, key, bridgeKey);
    else
        sections = rnm::songSections (songSource, songSourceKey, bridgeKey);
    publishSnapshot();
    sendChangeMessage();
}

void RootNoteMakerProcessor::publishSnapshot()
{
    auto s = std::make_shared<PlaySnapshot>();
    const bool hearRoots = apvts.getRawParameterValue (ParamIDs::hearRoots)->load() > 0.5f;
    const bool hearChords = apvts.getRawParameterValue (ParamIDs::hearChords)->load() > 0.5f;
    if (hearChords)
        s->notes = chordNotes;
    if (hearRoots)
        for (const auto& r : roots)
        {
            // Skip a root the chord already plays as its bass note.
            const bool doubled = hearChords && std::any_of (chordNotes.begin(), chordNotes.end(), [&r] (const rnm::Note& n) {
                return n.pitch == r.pitch && std::abs (n.start - r.start) < 1e-6;
            });
            if (! doubled)
                s->notes.push_back (r);
        }
    if (apvts.getRawParameterValue (ParamIDs::hearMelody)->load() > 0.5f)
        s->notes.insert (s->notes.end(), melodyNotes.begin(), melodyNotes.end());
    if (apvts.getRawParameterValue (ParamIDs::hearCounter)->load() > 0.5f)
        s->notes.insert (s->notes.end(), counterNotes.begin(), counterNotes.end());
    std::sort (s->notes.begin(), s->notes.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });
    s->version = ++snapshotVersion;
    const juce::SpinLock::ScopedLockType sl (snapLock);
    snapshot = std::move (s);
}

// ---- Audio --------------------------------------------------------------------------

void RootNoteMakerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rightScratch.assign ((size_t) juce::jmax (512, samplesPerBlock), 0.0f);
    captureNoteStart.fill (-1.0);
    currentSampleRate = sampleRate;
    piano.prepare (sampleRate);
    player.reset();
    auditionQueue.reset (sampleRate);
    reverbFx.setSampleRate (sampleRate);
    reverbFx.reset();
    gainSmoothed.reset (sampleRate, 0.05);
    gainSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue (ParamIDs::volume)->load()));
}

void RootNoteMakerProcessor::setPreviewPlaying (bool shouldPlay)
{
    if (shouldPlay && ! previewPlaying.load())
        previewPpq = 0.0;
    previewPlaying = shouldPlay;
}

void RootNoteMakerProcessor::auditionNoteOn (int pitch, int velocity)
{
    auto m = juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, pitch), (juce::uint8) juce::jlimit (1, 127, velocity));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    auditionQueue.addMessageToQueue (m);
}

void RootNoteMakerProcessor::auditionNoteOff (int pitch)
{
    auto m = juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, pitch));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    auditionQueue.addMessageToQueue (m);
}

void RootNoteMakerProcessor::auditionChordAt (double beat)
{
    std::vector<int> pitches;
    for (const auto& n : chordNotes)
        if (n.start <= beat + 1e-9 && n.end() > beat + 1e-9)
            pitches.push_back (n.pitch);
    for (int p : pitches)
        auditionNoteOn (p, 90);
    juce::Timer::callAfterDelay (700, [this, flag = alive, pitches] {
        if (*flag)
            for (int p : pitches)
                auditionNoteOff (p);
    });
}

void RootNoteMakerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    // Transport
    bool playing = false;
    double ppq = 0.0, bpm = 120.0, beatsPerBar = 4.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm(); b && *b > 1.0)
                bpm = *b;
            if (auto p = pos->getPpqPosition())
                ppq = *p;
            else if (auto t = pos->getTimeInSeconds())
                ppq = *t * bpm / 60.0;
            if (auto sig = pos->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                beatsPerBar = sig->numerator * 4.0 / sig->denominator;
        }
    hostPlaying = playing;
    hostBpm = bpm;
    hostBeatsPerBar = beatsPerBar;

    const double beatsPerSample = bpm / 60.0 / currentSampleRate;
    bool run = playing;
    if (! playing && previewPlaying.load())
    {
        run = true;
        ppq = previewPpq;
    }
    previewPpq = run && ! playing ? ppq + numSamples * beatsPerSample : (playing ? 0.0 : previewPpq);

    std::shared_ptr<const PlaySnapshot> snap;
    {
        const juce::SpinLock::ScopedTryLockType sl (snapLock);
        if (sl.isLocked())
            snap = snapshot;
    }
    static const std::vector<rnm::Note> none;
    const auto& notes = snap != nullptr ? snap->notes : none;
    if (snap != nullptr && snap->version != playedVersion)
    {
        if (playedVersion >= 0)
            player.invalidate(); // pattern edited: re-chase from the current position
        playedVersion = snap->version;
    }

    const double loopBeats = barValues[juce::jlimit (0, 4, paramIndex (ParamIDs::bars))] * beatsPerBar;
    events.clear();
    player.process (notes, loopBeats, run, ppq, ppq + numSamples * beatsPerSample, events);
    playPosition = run ? rnm::PatternPlayer::wrap (ppq, loopBeats) : -1.0;

    // Capture: record the host's notes as roots (with their song position).
    if (captureArmed.load() && run)
    {
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            const double at = ppq + meta.samplePosition * beatsPerSample;
            if (m.isNoteOn())
                captureNoteStart[(size_t) m.getNoteNumber()] = at;
            else if (m.isNoteOff() && captureNoteStart[(size_t) m.getNoteNumber()] >= 0.0)
            {
                const auto scope = captureFifo.write (1);
                if (scope.blockSize1 > 0)
                    captureBuffer[(size_t) scope.startIndex1] = { m.getNoteNumber(), captureNoteStart[(size_t) m.getNoteNumber()], at };
                else if (scope.blockSize2 > 0)
                    captureBuffer[(size_t) scope.startIndex2] = { m.getNoteNumber(), captureNoteStart[(size_t) m.getNoteNumber()], at };
                captureNoteStart[(size_t) m.getNoteNumber()] = -1.0;
            }
        }
    }
    else if (! run)
        captureNoteStart.fill (-1.0);

    // Everything the piano plays: the host's MIDI, the pattern, and auditioned notes.
    synthMidi.clear();
    for (const auto meta : midi)
        synthMidi.addEvent (meta.getMessage(), meta.samplePosition);
    juce::MidiBuffer patternMidi;
    for (const auto& e : events)
    {
        const int pos = juce::jlimit (0, numSamples - 1, (int) std::floor (e.beatOffset / beatsPerSample));
        patternMidi.addEvent (e.velocity > 0 ? juce::MidiMessage::noteOn (1, e.pitch, (juce::uint8) e.velocity)
                                             : juce::MidiMessage::noteOff (1, e.pitch),
                              pos);
    }
    synthMidi.addEvents (patternMidi, 0, numSamples, 0);
    juce::MidiBuffer aud;
    auditionQueue.removeNextBlockOfMessages (aud, numSamples);
    synthMidi.addEvents (aud, 0, numSamples, 0);

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {
        if ((int) rightScratch.size() < numSamples)
            rightScratch.resize ((size_t) numSamples);
        std::fill (rightScratch.begin(), rightScratch.begin() + numSamples, 0.0f);
        R = rightScratch.data();
    }

    int cursor = 0;
    for (const auto meta : synthMidi)
    {
        const int pos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (pos > cursor)
        {
            piano.render (L + cursor, R + cursor, pos - cursor);
            cursor = pos;
        }
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            piano.noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())
            piano.noteOff (m.getNoteNumber());
        else if (m.isSustainPedalOn())
            piano.setSustain (true);
        else if (m.isSustainPedalOff())
            piano.setSustain (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            piano.allNotesOff (m.isAllSoundOff());
    }
    if (cursor < numSamples)
        piano.render (L + cursor, R + cursor, numSamples - cursor);

    // Room
    const float rv = apvts.getRawParameterValue (ParamIDs::reverb)->load();
    if (rv > 0.001f)
    {
        juce::Reverb::Parameters p;
        p.roomSize = 0.55f + 0.3f * rv;
        p.damping = 0.45f;
        p.wetLevel = 0.32f * rv;
        p.dryLevel = 1.0f - 0.25f * rv;
        p.width = 0.9f;
        reverbFx.setParameters (p);
        reverbFx.processStereo (L, R, numSamples);
    }

    gainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue (ParamIDs::volume)->load()));
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = gainSmoothed.getNextValue();
        L[i] = juce::jlimit (-1.5f, 1.5f, L[i] * g);
        R[i] = juce::jlimit (-1.5f, 1.5f, R[i] * g);
    }
    if (buffer.getNumChannels() == 1)
        for (int i = 0; i < numSamples; ++i)
            L[i] = 0.5f * (L[i] + R[i]);

    // MIDI out: the pattern, so other instruments in the host can play it.
    midi.clear();
    if (apvts.getRawParameterValue (ParamIDs::midiOut)->load() > 0.5f)
        midi.addEvents (patternMidi, 0, numSamples, 0);
}

// ---- Capture -----------------------------------------------------------------------------

void RootNoteMakerProcessor::setCaptureArmed (bool shouldCapture)
{
    captureArmed = shouldCapture;
    captureUndoPushed = false;
    sendChangeMessage();
}

int RootNoteMakerProcessor::drainCapturedNotes()
{
    std::vector<CapturedNote> got;
    const int ready = captureFifo.getNumReady();
    if (ready <= 0)
        return 0;
    const auto scope = captureFifo.read (ready);
    for (int i = 0; i < scope.blockSize1; ++i)
        got.push_back (captureBuffer[(size_t) (scope.startIndex1 + i)]);
    for (int i = 0; i < scope.blockSize2; ++i)
        got.push_back (captureBuffer[(size_t) (scope.startIndex2 + i)]);

    const double loop = getPatternBeats(), grid = getSnapBeats();
    auto result = roots;
    int added = 0;
    for (const auto& c : got)
    {
        double start = std::round (rnm::PatternPlayer::wrap (c.start, loop) / grid) * grid;
        if (start >= loop - 1e-9)
            start = 0.0;
        double len = std::max (grid, std::round ((c.end - c.start) / grid) * grid);
        len = std::min (len, loop - start);
        int pitch = c.pitch;
        while (pitch > 64) pitch -= 12; // keep roots in the bass lane's range
        while (pitch < 28) pitch += 12;
        // One root at a time: the new note wins.
        std::vector<rnm::Note> keep;
        for (auto n : result)
        {
            if (n.start < start + len - 1e-9 && n.end() > start + 1e-9)
            {
                if (n.start < start - 1e-9)
                {
                    n.length = start - n.start;
                    keep.push_back (n);
                }
                continue;
            }
            keep.push_back (n);
        }
        keep.push_back ({ pitch, start, len, 100 });
        result = keep;
        ++added;
    }
    std::sort (result.begin(), result.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });
    setNotes (Lane::roots, result, ! captureUndoPushed);
    captureUndoPushed = true;
    return added;
}

// ---- Export ----------------------------------------------------------------------------

juce::MidiFile RootNoteMakerProcessor::buildMidiFile (ExportWhat what) const
{
    static constexpr int tpq = 960;
    juce::MidiFile file;
    file.setTicksPerQuarterNote (tpq);
    juce::MidiMessageSequence seq;
    const double bpm = hostBpm.load();
    const char* trackName = what == ExportWhat::roots ? "Roots" : what == ExportWhat::melody ? "Counter melody" : what == ExportWhat::counter ? "Counter chords" : "Chords";
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0.0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0.0);
    const int num = juce::jlimit (1, 32, (int) std::lround (hostBeatsPerBar.load()));
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (num, 4), 0.0);

    auto add = [&seq] (const std::vector<rnm::Note>& notes) {
        for (const auto& n : notes)
        {
            const double a = n.start * tpq;
            const double b = std::max (a + 1.0, n.end() * tpq - 1.0);
            seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) juce::jlimit (1, 127, n.velocity)), a);
            seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), b);
        }
    };
    if (what == ExportWhat::chords)
        add (chordNotes);
    else if (what == ExportWhat::roots)
        add (roots);
    else if (what == ExportWhat::melody)
        add (melodyNotes);
    else if (what == ExportWhat::counter)
        add (counterNotes);
    else
    {
        add (chordNotes);
        for (const auto& r : roots) // roots the chords don't already have as their bass
            if (std::none_of (chordNotes.begin(), chordNotes.end(), [&r] (const rnm::Note& n) {
                    return n.pitch == r.pitch && std::abs (n.start - r.start) < 1e-6;
                }))
                add ({ r });
    }
    seq.sort();
    seq.updateMatchedPairs();
    file.addTrack (seq);
    return file;
}

bool RootNoteMakerProcessor::saveMidi (const juce::File& f, ExportWhat what) const
{
    f.deleteFile();
    juce::FileOutputStream out (f);
    return out.openedOk() && buildMidiFile (what).writeTo (out);
}

juce::File RootNoteMakerProcessor::writeMidiToTempFile (ExportWhat what) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RootNoteMaker");
    dir.createDirectory();
    const auto key = currentKey();
    const juce::String styleName = rnm::styleLibrary()[(size_t) juce::jlimit (0, (int) rnm::styleLibrary().size() - 1, paramIndex (ParamIDs::style))].name;
    juce::String name = what == ExportWhat::roots ? juce::String ("Roots")
                      : what == ExportWhat::melody ? juce::String ("Counter melody - ") + rnm::melodyStyleNames()[(size_t) melodyStyle]
                      : what == ExportWhat::counter ? juce::String ("Counter chords - ") + rnm::counterChordStyleNames()[(size_t) counterStyle]
                      : (chordsEdited ? juce::String ("Chords (edited)") : styleName);
    name = juce::File::createLegalFileName ("RootNoteMaker - " + juce::String (key.name()) + " - " + name
                                            + (what == ExportWhat::both ? " + roots" : ""));
    auto f = dir.getChildFile (name + ".mid");
    return saveMidi (f, what) ? f : juce::File();
}

// ---- State ------------------------------------------------------------------------------

void RootNoteMakerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("Pattern"), nullptr);
    juce::ValueTree pat ("Pattern");
    pat.setProperty ("roots", notesToString (roots), nullptr);
    pat.setProperty ("chords", notesToString (chordNotes), nullptr);
    pat.setProperty ("edited", chordsEdited, nullptr);
    pat.setProperty ("melody", notesToString (melodyNotes), nullptr);
    pat.setProperty ("counter", notesToString (counterNotes), nullptr);
    pat.setProperty ("melodyAuto", melodyAuto, nullptr);
    pat.setProperty ("counterAuto", counterAuto, nullptr);
    pat.setProperty ("melodyStyle", melodyStyle, nullptr);
    pat.setProperty ("counterStyle", counterStyle, nullptr);
    pat.setProperty ("melodySeed", (int) melodySeed, nullptr);
    pat.setProperty ("counterSeed", (int) counterSeed, nullptr);
    pat.setProperty ("songSource", notesToString (songSource), nullptr);
    pat.setProperty ("songSourceKey", songSourceKey.tonic * 1000 + songSourceKey.scale, nullptr);
    pat.setProperty ("bridgeKey", bridgeKey ? bridgeKey->tonic * 1000 + bridgeKey->scale : -1, nullptr);
    state.appendChild (pat, nullptr);
    state.removeChild (state.getChildWithName ("UI"), nullptr);
    juce::ValueTree uiTree ("UI");
    uiTree.setProperty ("width", ui.width, nullptr);
    uiTree.setProperty ("height", ui.height, nullptr);
    uiTree.setProperty ("scale", ui.scale, nullptr);
    for (int i = 0; i < 2; ++i)
    {
        uiTree.setProperty ("zoom" + juce::String (i), ui.zoom[i], nullptr);
        uiTree.setProperty ("top" + juce::String (i), ui.topPitch[i], nullptr);
    }
    state.appendChild (uiTree, nullptr);
    juce::MemoryOutputStream out (destData, false);
    state.writeToStream (out);
}

void RootNoteMakerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.isValid() || ! state.hasType (apvts.state.getType()))
        return;
    auto pat = state.getChildWithName ("Pattern");
    state.removeChild (pat, nullptr);
    if (auto uiTree = state.getChildWithName ("UI"); uiTree.isValid())
    {
        ui.width = juce::jlimit (600, 4000, (int) uiTree.getProperty ("width", ui.width));
        ui.height = juce::jlimit (400, 3000, (int) uiTree.getProperty ("height", ui.height));
        ui.scale = juce::jlimit (0.5f, 2.5f, (float) uiTree.getProperty ("scale", ui.scale));
        for (int i = 0; i < 2; ++i)
        {
            ui.zoom[i] = juce::jlimit (0, 8, (int) uiTree.getProperty ("zoom" + juce::String (i), 0));
            ui.topPitch[i] = (float) uiTree.getProperty ("top" + juce::String (i), -1.0f);
        }
        state.removeChild (uiTree, nullptr);
    }
    apvts.replaceState (state);
    // replaceState fires parameter callbacks; apply the pattern after them.
    handleUpdateNowIfNeeded();
    regenerateOnUpdate = false;
    if (pat.isValid())
    {
        roots = notesFromString (pat.getProperty ("roots").toString());
        chordNotes = notesFromString (pat.getProperty ("chords").toString());
        chordsEdited = (bool) pat.getProperty ("edited", false);
        melodyNotes = notesFromString (pat.getProperty ("melody").toString());
        counterNotes = notesFromString (pat.getProperty ("counter").toString());
        melodyAuto = (bool) pat.getProperty ("melodyAuto", false);
        counterAuto = (bool) pat.getProperty ("counterAuto", false);
        melodyStyle = juce::jlimit (0, (int) rnm::melodyStyleNames().size() - 1, (int) pat.getProperty ("melodyStyle", 0));
        counterStyle = juce::jlimit (0, (int) rnm::counterChordStyleNames().size() - 1, (int) pat.getProperty ("counterStyle", 0));
        melodySeed = (uint32_t) (int) pat.getProperty ("melodySeed", 1);
        counterSeed = (uint32_t) (int) pat.getProperty ("counterSeed", 1);
        songSource = notesFromString (pat.getProperty ("songSource").toString());
        const int sk = pat.getProperty ("songSourceKey", 0);
        songSourceKey = { juce::jlimit (0, 11, sk / 1000), juce::jlimit (0, (int) rnm::scaleLibrary().size() - 1, sk % 1000) };
        const int bk = pat.getProperty ("bridgeKey", -1);
        if (bk >= 0)
            bridgeKey = rnm::Key { juce::jlimit (0, 11, bk / 1000), juce::jlimit (0, (int) rnm::scaleLibrary().size() - 1, bk % 1000) };
        else
            bridgeKey.reset();
    }
    undoStack.clear();
    redoStack.clear();
    rebuild (! chordsEdited);
}

juce::AudioProcessorEditor* RootNoteMakerProcessor::createEditor()
{
    return new RootNoteMakerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RootNoteMakerProcessor();
}
