// Song parts and related keys: turns one chord progression into intro, verse,
// pre-chorus, chorus, bridge and outro progressions, and finds the keys around
// a key on the circle of fifths (with the chords they share, for pivoting).
// Plain C++17, no JUCE.
#pragma once

#include "Theory.h"

#include <optional>

namespace rnm
{
// The plain major or natural minor key with the same tonic (major if the scale
// has a major 3rd).
Key homeKey (const Key& k);
bool isMinorKey (const Key& k);
std::string shortKeyName (const Key& k); // "C", "Am", "F#m"

// Position on the circle of fifths of a major key's tonic (C = 0, G = 1, ... F = 11).
int circlePosition (int majorTonic);

struct RelatedKey
{
    Key key;
    std::string relation;               // "Relative minor", "Dominant (V)", ...
    int sharedNotes = 0;                // out of 7
    std::vector<std::string> pivotChords; // triads both keys share
};

// The closely related keys (relative, IV, V and their relatives), the parallel
// key, and the keys two steps round the circle.
std::vector<RelatedKey> relatedKeys (const Key& key);
RelatedKey describeRelation (const Key& home, const Key& other);

struct SongSection
{
    std::string name;
    std::string description;
    Key key;                 // the key its chords use (a bridge can move to a sister key)
    std::vector<Note> roots; // starting at beat 0
    double lengthBeats() const;
};

// Song parts built from the progression with common songwriting moves.
// `bridgeKey`: a sister key for the bridge to visit (it returns home on the V).
std::vector<SongSection> songSections (const std::vector<Note>& roots, const Key& key, std::optional<Key> bridgeKey = {});

} // namespace rnm
