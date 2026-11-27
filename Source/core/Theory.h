// Music theory core: scale library, chord construction and naming, scale
// detection. Plain C++17, no JUCE.
#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace rnm
{
// ---- Notes -----------------------------------------------------------------

// A note on the grid. Times are in beats (quarter notes) from the start of the pattern.
struct Note
{
    int pitch = 60;
    double start = 0.0;
    double length = 1.0;
    int velocity = 100;
    int style = -1; // roots only: chord style for this root, -1 = the pattern's style

    double end() const noexcept { return start + length; }
    bool operator== (const Note& o) const noexcept
    {
        return pitch == o.pitch && velocity == o.velocity && style == o.style && std::abs (start - o.start) < 1e-9 && std::abs (length - o.length) < 1e-9;
    }
};

inline int pitchClass (int midi) noexcept { return ((midi % 12) + 12) % 12; }
std::string pitchClassName (int pc);       // C, C#, D, Eb, E, F, F#, G, Ab, A, Bb, B
std::string midiNoteName (int midi);       // C4 = 60

// ---- Scales ----------------------------------------------------------------

struct ScaleDef
{
    std::string name;
    std::string family;
    std::vector<int> intervals; // ascending semitones from the tonic, starting with 0
    std::string aka;            // other common names, may be empty
    int commonness = 3;         // 0..10, how often it is the intended scale (detection prior)
};

// The whole library, grouped by family. Index into it is stable (it is saved in projects).
const std::vector<ScaleDef>& scaleLibrary();
int findScale (const std::string& name); // -1 if not found

struct Key
{
    int tonic = 0; // pitch class
    int scale = 0; // index into scaleLibrary()

    const ScaleDef& def() const { return scaleLibrary()[(size_t) scale]; }
    bool contains (int pc) const;
    std::vector<int> pitchClasses() const; // absolute pcs in scale order
    std::string name() const;              // e.g. "A Natural Minor (Aeolian)"
};

// ---- Scale detection ----------------------------------------------------------

struct ScaleMatch
{
    Key key;
    double coverage = 0.0; // share of the root notes (by duration) that are in the scale, 0..1
    bool fitsAll = false;  // every root note's pitch class is in the scale
    double score = 0.0;    // ranking score (higher is better)
    std::vector<int> outside; // pitch classes of the roots that are not in the scale
};

// Ranks every scale x tonic against the root notes, best first. Only the top
// `maxResults` are returned. Scales that contain every root come first.
std::vector<ScaleMatch> detectScales (const std::vector<Note>& roots, size_t maxResults = 40);

// ---- Chords -------------------------------------------------------------------

struct Chord
{
    int root = 0;               // pitch class
    std::vector<int> intervals; // semitones above the root, ascending; extensions keep their
                                // compound value (9th = 14, 11th = 17, 13th = 21)
    std::string name() const;   // e.g. "Am7", "G13", "Bdim", "Cmaj9(#11)"
    std::string suffix() const; // the part after the root: "m7", "13", "dim", ...
};

// Name for a chord quality given its intervals above the root (any octave).
std::string chordSuffix (const std::vector<int>& intervals);

// Names a set of sounding notes. If preferredRoot >= 0 that pitch class is
// tried first as the root (the note the user entered).
std::string identifyChord (const std::vector<int>& midiNotes, int preferredRoot = -1);

// How many notes to stack.
enum class Extension
{
    triad = 3,
    seventh = 4,
    ninth = 5,
    eleventh = 6,
    thirteenth = 7
};

// Builds the chord the scale gives on `rootPc` (stacked in thirds for 7-note
// scales, nearest chord tone for other scales). Avoid notes are left out: a
// natural 11 over a major 3rd, a b13 over a non-dominant chord, a b9 on
// anything but a dominant. Roots outside the scale get the chord quality with
// the most notes in the scale (e.g. a borrowed bVII major).
Chord diatonicChord (const Key& key, int rootPc, Extension ext);

// Number of chord tones that belong to the key.
int notesInKey (const Chord& c, const Key& key);

} // namespace rnm
