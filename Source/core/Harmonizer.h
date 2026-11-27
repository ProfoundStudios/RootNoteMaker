// Harmonizer: counter melodies and counter chords over a chord progression,
// using common production techniques (chord tones on strong beats, stepwise
// passing and neighbour tones, contrary motion to the bass, a repeated rhythmic
// motif, upper-structure pads, offbeat stabs, arpeggios, diatonic 3rds under
// a melody). Plain C++17, no JUCE.
#pragma once

#include "Theory.h"

#include <cstdint>

namespace rnm
{
// One chord of the progression, as the harmonizer sees it.
struct HarmonyChord
{
    double start = 0.0, length = 4.0;
    int root = 0;          // pitch class
    std::vector<int> pcs;  // pitch classes in the chord (root included)
    int bass = 48;         // the bass note (MIDI)
};

const std::vector<std::string>& melodyStyleNames();        // Hook, Long tones, Arpeggio, Call & response
const std::vector<std::string>& counterChordStyleNames();  // High pad, Offbeat stabs, Arpeggio, 3rds under the melody

// Builds the harmonizer's view of a progression from roots and the chord notes
// sounding over each root.
std::vector<HarmonyChord> harmonyChords (const std::vector<Note>& roots, const std::vector<Note>& chordNotes);

// `seed` gives a different idea for the same settings.
std::vector<Note> counterMelody (const std::vector<HarmonyChord>& chords, const Key& key, int style, uint32_t seed,
                                 int lowPitch = 67, int highPitch = 88);

// For the "3rds under the melody" style, `melody` is harmonized (generated first if empty).
std::vector<Note> counterChords (const std::vector<HarmonyChord>& chords, const Key& key, int style, uint32_t seed,
                                 const std::vector<Note>& melody = {});

} // namespace rnm
