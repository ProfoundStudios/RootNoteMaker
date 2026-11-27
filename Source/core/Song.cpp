#include "Song.h"
#include "Generator.h"

#include <algorithm>
#include <set>

namespace rnm
{
bool isMinorKey (const Key& k)
{
    const auto& iv = k.def().intervals;
    const bool maj3 = std::find (iv.begin(), iv.end(), 4) != iv.end();
    const bool min3 = std::find (iv.begin(), iv.end(), 3) != iv.end();
    return min3 && ! maj3;
}

Key homeKey (const Key& k)
{
    return { k.tonic, findScale (isMinorKey (k) ? "Natural Minor (Aeolian)" : "Major (Ionian)") };
}

std::string shortKeyName (const Key& k)
{
    return pitchClassName (k.tonic) + (isMinorKey (k) ? "m" : "");
}

int circlePosition (int majorTonic)
{
    return pitchClass (majorTonic * 7); // C=0, G=1 (7*7=49 -> 1), D=2, ...
}

namespace
{
std::vector<std::string> diatonicTriads (const Key& k)
{
    std::vector<std::string> out;
    for (int pc : k.pitchClasses())
        out.push_back (diatonicChord (k, pc, Extension::triad).name());
    return out;
}
} // namespace

RelatedKey describeRelation (const Key& homeIn, const Key& otherIn)
{
    const Key home = homeKey (homeIn), other = homeKey (otherIn);
    RelatedKey r;
    r.key = other;
    const int homeMajor = isMinorKey (home) ? pitchClass (home.tonic + 3) : home.tonic;
    const int otherMajor = isMinorKey (other) ? pitchClass (other.tonic + 3) : other.tonic;
    const int steps = pitchClass (circlePosition (otherMajor) - circlePosition (homeMajor));
    const bool sameTonic = home.tonic == other.tonic;
    const bool homeMinor = isMinorKey (home), otherMinor = isMinorKey (other);

    if (sameTonic && homeMinor == otherMinor) r.relation = "Home key";
    else if (sameTonic) r.relation = otherMinor ? "Parallel minor (borrow its chords)" : "Parallel major (borrow its chords)";
    else if (steps == 0) r.relation = otherMinor ? "Relative minor" : "Relative major";
    else if (steps == 1) r.relation = otherMinor ? "Relative minor of the dominant" : "Dominant key (V), one sharp up";
    else if (steps == 11) r.relation = otherMinor ? "Relative minor of the subdominant" : "Subdominant key (IV), one flat down";
    else if (steps == 2) r.relation = "Two steps sharp (brighter lift)";
    else if (steps == 10) r.relation = "Two steps flat (darker turn)";
    else r.relation = std::to_string (std::min (steps, 12 - steps)) + " steps away on the circle";

    const auto a = home.pitchClasses(), b = other.pitchClasses();
    for (int pc : a)
        r.sharedNotes += std::find (b.begin(), b.end(), pc) != b.end() ? 1 : 0;
    const auto ta = diatonicTriads (home), tb = diatonicTriads (other);
    for (const auto& c : ta)
        if (std::find (tb.begin(), tb.end(), c) != tb.end())
            r.pivotChords.push_back (c);
    return r;
}

std::vector<RelatedKey> relatedKeys (const Key& keyIn)
{
    const Key home = homeKey (keyIn);
    const int maj = findScale ("Major (Ionian)"), min = findScale ("Natural Minor (Aeolian)");
    const int M = isMinorKey (home) ? pitchClass (home.tonic + 3) : home.tonic; // relative major
    std::vector<Key> keys {
        isMinorKey (home) ? Key { M, maj } : Key { pitchClass (M + 9), min }, // relative
        { pitchClass (M + 7), maj }, { pitchClass (M + 4), min },             // V and its relative
        { pitchClass (M + 5), maj }, { pitchClass (M + 2), min },             // IV and its relative
        { home.tonic, isMinorKey (home) ? maj : min },                       // parallel
        { pitchClass (M + 2), maj }, { pitchClass (M + 10), maj },           // two steps round
    };
    std::vector<RelatedKey> out;
    for (const auto& k : keys)
        out.push_back (describeRelation (home, k));
    return out;
}

double SongSection::lengthBeats() const
{
    double end = 0.0;
    for (const auto& r : roots)
        end = std::max (end, r.end());
    return end;
}

namespace
{
struct Chord0
{
    int offset;    // semitones above the section key's tonic
    double length;
};

std::vector<Note> place (const std::vector<Chord0>& prog, int tonic, int bassTonic)
{
    std::vector<Note> out;
    double t = 0.0;
    for (const auto& c : prog)
    {
        int p = bassTonic + pitchClass (tonic + c.offset - bassTonic);
        if (p > 52)
            p -= 12;
        out.push_back ({ p, t, c.length, 100 });
        t += c.length;
    }
    return out;
}

std::vector<Chord0> withLengths (const std::vector<int>& offsets, const std::vector<double>& lengths)
{
    std::vector<Chord0> out;
    for (size_t i = 0; i < offsets.size(); ++i)
        out.push_back ({ offsets[i], lengths[i % lengths.size()] });
    return out;
}
} // namespace

std::vector<SongSection> songSections (const std::vector<Note>& rootsIn, const Key& keyIn, std::optional<Key> bridgeKey)
{
    std::vector<SongSection> out;
    if (rootsIn.empty())
        return out;
    auto roots = rootsIn;
    std::sort (roots.begin(), roots.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    const Key home = homeKey (keyIn);
    const bool minor = isMinorKey (home);
    const int tonic = keyIn.tonic;
    // Bass register: the tonic between E1 and Eb2... C3, near the user's own roots.
    int bassTonic = 36 + pitchClass (tonic - 36 + 36);
    while (bassTonic < 38) bassTonic += 12;
    while (bassTonic > 49) bassTonic -= 12;

    std::vector<int> offsets;
    std::vector<double> lengths;
    for (const auto& r : roots)
    {
        offsets.push_back (pitchClass (r.pitch - tonic));
        lengths.push_back (r.length);
    }
    const double first = roots.front().start;
    const size_t n = roots.size();
    auto lens4 = [&lengths] {
        std::vector<double> l;
        for (size_t i = 0; i < 4; ++i)
            l.push_back (lengths[i % lengths.size()]);
        return l;
    };

    // Verse: the progression as entered.
    {
        SongSection s { "Verse", "Your progression as entered.", keyIn, {} };
        for (const auto& r : roots)
            s.roots.push_back ({ r.pitch, r.start - first, r.length, 100, r.style });
        out.push_back (s);
    }

    // Chorus: start on the tonic for a stronger, settled sound.
    std::vector<int> chorus;
    {
        const auto tonicAt = std::find (offsets.begin(), offsets.end(), 0);
        if (tonicAt != offsets.end() && tonicAt != offsets.begin() && n >= 3)
        {
            for (size_t i = 0; i < n; ++i)
                chorus.push_back (offsets[((size_t) (tonicAt - offsets.begin()) + i) % n]);
        }
        else
        {
            // Already starts on the tonic: use a classic chorus shape that differs from the verse.
            const std::vector<std::vector<int>> shapes = minor ? std::vector<std::vector<int>> { { 8, 3, 10, 0 }, { 0, 8, 3, 10 }, { 0, 5, 8, 7 } }
                                                               : std::vector<std::vector<int>> { { 0, 7, 9, 5 }, { 5, 0, 7, 9 }, { 0, 5, 9, 7 } };
            chorus = shapes.front();
            for (const auto& sh : shapes)
                if (sh != offsets)
                {
                    chorus = sh;
                    break;
                }
        }
        SongSection s { "Chorus", minor ? "The lift and payoff: a fresh order of the key's strongest chords (VI - III - VII - i family)."
                                        : "The lift and payoff: starts on the tonic (I - V - vi - IV family).",
                        keyIn, place (withLengths (chorus, chorus.size() == n ? lengths : lens4()), tonic, bassTonic) };
        out.push_back (s);
    }

    // Pre-chorus: rise from the subdominant and end on the dominant, to set up the chorus.
    {
        const std::vector<int> pre = minor ? std::vector<int> { 5, 8, 10, 7 } : std::vector<int> { 2, 4, 5, 7 };
        auto l = lens4();
        // In minor, borrow the harmonic minor's major V for a real pull into the chorus.
        const Key preKey = minor ? Key { tonic, findScale ("Harmonic Minor") } : keyIn;
        SongSection s { "Pre-chorus", minor ? "Builds tension: iv - VI - VII - V, ending on a major V (harmonic minor) to launch the chorus."
                                            : "Builds tension: ii - iii - IV - V, ending on the dominant to launch the chorus.",
                        preKey, place (withLengths (pre, l), tonic, bassTonic) };
        out.push_back (s);
    }

    // Bridge: contrast. Either borrowed chords, or a visit to a sister key that returns on V.
    {
        SongSection s;
        s.name = "Bridge";
        auto l = lens4();
        if (bridgeKey && (bridgeKey->tonic != home.tonic || isMinorKey (*bridgeKey) != minor))
        {
            const Key bk = homeKey (*bridgeKey);
            const bool bMinor = isMinorKey (bk);
            const std::vector<int> prog = bMinor ? std::vector<int> { 0, 8, 5, 0 } : std::vector<int> { 9, 5, 7, 0 }; // last chord becomes the home V
            auto ch = withLengths (prog, l);
            auto r = place (ch, bk.tonic, bassTonic);
            // Last chord: the home key's V, to lead back.
            int v = bassTonic + pitchClass (tonic + 7 - bassTonic);
            if (v > 52) v -= 12;
            r.back().pitch = v;
            s.roots = r;
            s.key = bk;
            s.description = "Moves to " + shortKeyName (bk) + " (" + describeRelation (home, bk).relation + "), then the home V leads back.";
        }
        else
        {
            const std::vector<int> prog = minor ? std::vector<int> { 8, 10, 3, 7 } : std::vector<int> { 8, 10, 5, 7 };
            s.roots = place (withLengths (prog, l), tonic, bassTonic);
            s.key = keyIn;
            s.description = minor ? "Contrast: VI - VII - III - V, avoiding the tonic until the return."
                                  : "Contrast: bVI - bVII - IV - V, chords borrowed from the parallel minor.";
        }
        out.push_back (s);
    }

    // Intro: the first two chorus chords, twice as long, to set the mood.
    {
        std::vector<Chord0> intro;
        for (size_t i = 0; i < 2 && i < chorus.size(); ++i)
            intro.push_back ({ chorus[i], lengths[i % lengths.size()] * 2.0 });
        SongSection s { "Intro", "The first two chorus chords, held twice as long.", keyIn, place (intro, tonic, bassTonic) };
        out.push_back (s);
    }

    // Outro: the chorus with a plagal (IV - I) ending.
    {
        auto o = chorus;
        if (o.size() >= 2)
        {
            o[o.size() - 2] = 5;
            o.back() = 0;
        }
        auto ch = withLengths (o, o.size() == n ? lengths : lens4());
        ch.back().length *= 2.0;
        SongSection s { "Outro", minor ? "The chorus with a iv - i ending that settles home." : "The chorus with a IV - I (\"amen\") ending that settles home.",
                        keyIn, place (ch, tonic, bassTonic) };
        out.push_back (s);
    }
    return out;
}

} // namespace rnm
