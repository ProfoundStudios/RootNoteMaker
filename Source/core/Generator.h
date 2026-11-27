// Chord progression generator: turns root notes into chords in a choice of
// styles, from plain triads to extended, altered and chromatic harmony, and
// voices them with smooth voice leading. Plain C++17, no JUCE.
#pragma once

#include "Theory.h"

namespace rnm
{
struct StyleDef
{
    std::string name;
    std::string description;
    int defaultVoicing; // a Voicing value
};

enum class Voicing
{
    styleDefault = 0,
    close,
    drop2,
    open,
    spread
};
const std::vector<std::string>& voicingNames(); // matches Voicing order

// Ordered from simple to complex.
const std::vector<StyleDef>& styleLibrary();

struct GenOptions
{
    Voicing voicing = Voicing::styleDefault;
    bool addBass = true;  // play the root note itself under the chord
    int centre = 64;      // where the chords sit (MIDI note the voicing centres on)
    int velocity = 92;
};

struct ChordEvent
{
    Chord chord;
    double start = 0.0, length = 1.0;
    int rootPitch = 48; // the root note as entered
    int style = 0;      // the style that made this chord (the root's own, or the pattern's)
    std::vector<int> pitches; // voiced notes (bass first if any)
};

struct Progression
{
    int style = 0;
    std::vector<ChordEvent> chords;
    std::vector<Note> notes; // every chord note, ready to play or export
    std::string summary() const; // "Am7 - Dm7 - G7 - Cmaj7"
};

// Roots overlapping in time are fine; each one gets a chord. A root with its
// own style (Note::style >= 0) uses it instead of `style`.
Progression generate (const std::vector<Note>& roots, const Key& key, int style, const GenOptions& opt = {});

// Every style at once (for the style browser).
std::vector<Progression> generateAll (const std::vector<Note>& roots, const Key& key, const GenOptions& opt = {});

// The chord a style picks for root i (roots sorted by start). Exposed for tests.
Chord styleChord (int style, const std::vector<Note>& sortedRoots, size_t i, const Key& key);

} // namespace rnm
