#include "Theory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

namespace rnm
{
// ---- Notes -----------------------------------------------------------------

std::string pitchClassName (int pc)
{
    static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return names[pitchClass (pc)];
}

std::string midiNoteName (int midi)
{
    return pitchClassName (midi) + std::to_string (midi / 12 - 1);
}

// ---- Scale library ------------------------------------------------------------

namespace
{
struct ModeName
{
    const char* name;
    int commonness;
    const char* aka;
};

// Adds every rotation (mode) of a parent scale, named in order.
void addModes (std::vector<ScaleDef>& out, const char* family, std::vector<int> parent, std::initializer_list<ModeName> names)
{
    const size_t n = parent.size();
    size_t i = 0;
    for (const auto& m : names)
    {
        std::vector<int> iv;
        for (size_t k = 0; k < n; ++k)
            iv.push_back ((parent[(i + k) % n] - parent[i] + 12) % 12);
        out.push_back ({ m.name, family, iv, m.aka, m.commonness });
        ++i;
    }
}

std::vector<ScaleDef> buildLibrary()
{
    std::vector<ScaleDef> s;
    addModes (s, "Major modes", { 0, 2, 4, 5, 7, 9, 11 },
              { { "Major (Ionian)", 10, "Ionian" },
                { "Dorian", 8, "" },
                { "Phrygian", 6, "" },
                { "Lydian", 6, "" },
                { "Mixolydian", 7, "" },
                { "Natural Minor (Aeolian)", 10, "Aeolian, minor" },
                { "Locrian", 3, "" } });
    addModes (s, "Harmonic minor modes", { 0, 2, 3, 5, 7, 8, 11 },
              { { "Harmonic Minor", 7, "" },
                { "Locrian #6", 2, "Locrian natural 6" },
                { "Ionian #5", 2, "Ionian augmented" },
                { "Dorian #4", 3, "Ukrainian Dorian, Romanian minor" },
                { "Phrygian Dominant", 5, "Spanish Phrygian, Freygish, Ahava Raba" },
                { "Lydian #2", 2, "" },
                { "Altered Diminished", 1, "Super Locrian bb7, Ultralocrian" } });
    addModes (s, "Melodic minor modes", { 0, 2, 3, 5, 7, 9, 11 },
              { { "Melodic Minor", 6, "Jazz minor" },
                { "Dorian b2", 2, "Phrygian #6" },
                { "Lydian Augmented", 2, "" },
                { "Lydian Dominant", 4, "Overtone, Acoustic" },
                { "Mixolydian b6", 3, "Aeolian dominant, Hindu" },
                { "Locrian #2", 3, "Half-diminished" },
                { "Altered", 3, "Super Locrian" } });
    addModes (s, "Harmonic major modes", { 0, 2, 4, 5, 7, 8, 11 },
              { { "Harmonic Major", 3, "" },
                { "Dorian b5", 1, "" },
                { "Phrygian b4", 1, "" },
                { "Lydian b3", 1, "Lydian diminished" },
                { "Mixolydian b2", 1, "" },
                { "Lydian Augmented #2", 1, "" },
                { "Locrian bb7", 1, "" } });
    addModes (s, "Double harmonic modes", { 0, 1, 4, 5, 7, 8, 11 },
              { { "Double Harmonic Major", 3, "Arabic, Byzantine, Gypsy major" },
                { "Lydian #2 #6", 1, "" },
                { "Ultraphrygian", 1, "" },
                { "Hungarian Minor", 3, "Gypsy minor, Double harmonic minor" },
                { "Oriental", 1, "" },
                { "Ionian #2 #5", 1, "" },
                { "Locrian bb3 bb7", 1, "" } });
    addModes (s, "Pentatonic", { 0, 2, 4, 7, 9 },
              { { "Major Pentatonic", 6, "Gong, Mongolian" },
                { "Suspended Pentatonic", 3, "Egyptian, Shang" },
                { "Man Gong", 2, "Jue, Blues major pentatonic" },
                { "Ritusen", 3, "Yo, Zhi" },
                { "Minor Pentatonic", 6, "Yu" } });

    auto add = [&s] (const char* name, const char* family, std::vector<int> iv, int common, const char* aka = "") {
        s.push_back ({ name, family, std::move (iv), aka, common });
    };
    add ("Hirajoshi", "Pentatonic", { 0, 2, 3, 7, 8 }, 3, "Japanese");
    add ("In", "Pentatonic", { 0, 1, 5, 7, 8 }, 2, "Miyako-bushi, Sakura");
    add ("Insen", "Pentatonic", { 0, 1, 5, 7, 10 }, 2);
    add ("Iwato", "Pentatonic", { 0, 1, 5, 6, 10 }, 1);
    add ("Kumoi", "Pentatonic", { 0, 2, 3, 7, 9 }, 2);
    add ("Pelog", "Pentatonic", { 0, 1, 3, 7, 8 }, 1, "Balinese");
    add ("Chinese", "Pentatonic", { 0, 4, 6, 7, 11 }, 1);

    add ("Minor Blues", "Blues", { 0, 3, 5, 6, 7, 10 }, 5, "Blues");
    add ("Major Blues", "Blues", { 0, 2, 3, 4, 7, 9 }, 3);

    add ("Bebop Dominant", "Bebop", { 0, 2, 4, 5, 7, 9, 10, 11 }, 2);
    add ("Bebop Major", "Bebop", { 0, 2, 4, 5, 7, 8, 9, 11 }, 2);
    add ("Bebop Dorian", "Bebop", { 0, 2, 3, 4, 5, 7, 9, 10 }, 2, "Bebop minor");
    add ("Bebop Melodic Minor", "Bebop", { 0, 2, 3, 5, 7, 8, 9, 11 }, 1);

    add ("Whole Tone", "Symmetric", { 0, 2, 4, 6, 8, 10 }, 2);
    add ("Diminished (Whole-Half)", "Symmetric", { 0, 2, 3, 5, 6, 8, 9, 11 }, 2, "Octatonic");
    add ("Diminished (Half-Whole)", "Symmetric", { 0, 1, 3, 4, 6, 7, 9, 10 }, 2, "Dominant diminished");
    add ("Augmented", "Symmetric", { 0, 3, 4, 7, 8, 11 }, 1);
    add ("Tritone", "Symmetric", { 0, 1, 4, 6, 7, 10 }, 1, "Petrushka");

    add ("Major Hexatonic", "Hexatonic", { 0, 2, 4, 5, 7, 9 }, 2);
    add ("Minor Hexatonic", "Hexatonic", { 0, 2, 3, 5, 7, 10 }, 2);
    add ("Prometheus", "Hexatonic", { 0, 2, 4, 6, 9, 10 }, 1, "Mystic");

    add ("Neapolitan Major", "Exotic", { 0, 1, 3, 5, 7, 9, 11 }, 1);
    add ("Neapolitan Minor", "Exotic", { 0, 1, 3, 5, 7, 8, 11 }, 1);
    add ("Hungarian Major", "Exotic", { 0, 3, 4, 6, 7, 9, 10 }, 1);
    add ("Persian", "Exotic", { 0, 1, 4, 5, 6, 8, 11 }, 1);
    add ("Enigmatic", "Exotic", { 0, 1, 4, 6, 8, 10, 11 }, 1);
    add ("Leading Whole Tone", "Exotic", { 0, 2, 4, 6, 8, 10, 11 }, 1);
    add ("Major Locrian", "Exotic", { 0, 2, 4, 5, 6, 8, 10 }, 1, "Arabian");
    add ("Flamenco", "Exotic", { 0, 1, 3, 4, 5, 7, 8, 10 }, 2, "8-tone Phrygian");
    add ("Spanish 8-Tone", "Exotic", { 0, 1, 3, 4, 5, 6, 8, 10 }, 1);
    add ("Algerian", "Exotic", { 0, 2, 3, 5, 6, 7, 8, 11 }, 1);
    return s;
}

// 8-note bebop scales add a passing tone to a 7-note parent; chords come from the parent.
const char* harmonyParent (const std::string& name)
{
    if (name == "Bebop Dominant") return "Mixolydian";
    if (name == "Bebop Major") return "Major (Ionian)";
    if (name == "Bebop Dorian") return "Dorian";
    if (name == "Bebop Melodic Minor") return "Melodic Minor";
    return nullptr;
}
} // namespace

const std::vector<ScaleDef>& scaleLibrary()
{
    static const std::vector<ScaleDef> lib = buildLibrary();
    return lib;
}

int findScale (const std::string& name)
{
    const auto& lib = scaleLibrary();
    for (size_t i = 0; i < lib.size(); ++i)
        if (lib[i].name == name)
            return (int) i;
    return -1;
}

bool Key::contains (int pc) const
{
    const int rel = pitchClass (pc - tonic);
    const auto& iv = def().intervals;
    return std::find (iv.begin(), iv.end(), rel) != iv.end();
}

std::vector<int> Key::pitchClasses() const
{
    std::vector<int> out;
    for (int i : def().intervals)
        out.push_back (pitchClass (tonic + i));
    return out;
}

std::string Key::name() const
{
    return pitchClassName (tonic) + " " + def().name;
}

// ---- Chord naming ---------------------------------------------------------------

std::string chordSuffix (const std::vector<int>& intervals)
{
    std::set<int> pcs;
    for (int i : intervals)
        if (pitchClass (i) != 0)
            pcs.insert (pitchClass (i));
    auto has = [&pcs] (int pc) { return pcs.count (pc) > 0; };

    // Third
    const bool maj3 = has (4);
    const bool min3 = has (3) && ! maj3;
    const bool sus4 = ! maj3 && ! min3 && has (5);
    const bool sus2 = ! maj3 && ! min3 && ! sus4 && has (2);

    // Seventh
    const bool b7 = has (10);
    const bool maj7 = has (11);
    const bool hasSeventh = b7 || maj7;

    // Fifth
    const bool p5 = has (7);
    bool dim5 = has (6) && ! p5 && (min3 || (maj3 && ! hasSeventh) || (maj3 && hasSeventh && ! has (5)));
    if (maj3 && has (6) && ! p5 && hasSeventh)
        dim5 = true; // 7b5 rather than 7(#11, no 5)
    const bool aug5 = has (8) && ! p5 && maj3 && ! (has (1) || has (2) || has (3));
    const bool dim7 = min3 && dim5 && has (9) && ! hasSeventh;

    // Extensions
    const bool nat9 = has (2) && ! sus2;
    const bool flat9 = has (1);
    const bool sharp9 = has (3) && maj3;
    const bool nat11 = has (5) && ! sus4;
    const bool sharp11 = has (6) && ! dim5;
    const bool sixth = has (9) && ! dim7;
    const bool flat13 = has (8) && ! aug5;

    std::string s;
    std::vector<std::string> alts;

    if (dim7)
    {
        s = "dim7";
        if (nat9) alts.push_back ("9");
        if (nat11) alts.push_back ("11");
        if (flat13) alts.push_back ("b13");
        if (maj7) alts.push_back ("maj7");
    }
    else if (hasSeventh)
    {
        // Highest natural extension sets the number.
        int number = 7;
        if (sixth) number = 13;
        else if (nat11) number = 11;
        else if (nat9) number = 9;
        const std::string n = std::to_string (number);

        if (maj3)
            s = (maj7 ? "maj" + n : n) + (aug5 ? "#5" : "") + (dim5 ? "b5" : "");
        else if (min3)
            s = dim5 ? (maj7 ? "dim(maj" + n + ")" : "m" + n + "b5") : (maj7 ? "m(maj" + n + ")" : "m" + n);
        else if (sus4)
            s = (maj7 ? "maj" + n : n) + "sus4";
        else if (sus2)
            s = (maj7 ? "maj" + n : n) + "sus2";
        else
            s = (maj7 ? "maj" + n : n) + "(no3)";

        if (b7 && maj7) alts.push_back ("maj7");
        if (flat9) alts.push_back ("b9");
        if (sharp9) alts.push_back ("#9");
        if (nat11 && number < 11) alts.push_back ("11");
        if (sharp11) alts.push_back ("#11");
        if (flat13) alts.push_back ("b13");
        if (! (maj3 || min3) && (dim5 || aug5)) alts.push_back (dim5 ? "b5" : "#5");
    }
    else
    {
        if (maj3) s = aug5 ? "aug" : "";
        else if (min3) s = dim5 ? "dim" : "m";
        else if (sus4) s = "sus4";
        else if (sus2) s = "sus2";
        else if (p5 && pcs.size() == 1) return "5";
        else s = "(no3)";

        if (maj3 && dim5) alts.push_back ("b5");
        if (sixth && (sus4 || sus2))
            s = std::string (nat9 ? "6/9" : "6") + s;
        else if (sixth)
            s += nat9 ? "6/9" : "6";
        else if (nat9)
            s += "add9";
        if (nat11) s += "add11";
        if (flat9) alts.push_back ("b9");
        if (sharp9) alts.push_back ("#9");
        if (sharp11) alts.push_back ("#11");
        if (flat13) alts.push_back ("b13");
        if (! (maj3 || min3) && (dim5 || aug5)) alts.push_back (dim5 ? "b5" : "#5");
        if (s.empty() && ! alts.empty() && alts.size() == 1 && alts[0] == "b5")
            return "(b5)";
    }

    if (! alts.empty())
    {
        s += "(";
        for (size_t i = 0; i < alts.size(); ++i)
            s += (i ? "," : "") + alts[i];
        s += ")";
    }
    return s;
}

std::string Chord::suffix() const { return chordSuffix (intervals); }
std::string Chord::name() const { return pitchClassName (root) + suffix(); }

std::string identifyChord (const std::vector<int>& midiNotes, int preferredRoot)
{
    if (midiNotes.empty())
        return {};
    std::set<int> pcs;
    for (int m : midiNotes)
        pcs.insert (pitchClass (m));
    const int bass = pitchClass (*std::min_element (midiNotes.begin(), midiNotes.end()));
    if (pcs.size() == 1)
        return pitchClassName (bass);
    if (pcs.size() == 2)
    {
        const int iv = pitchClass (*std::next (pcs.begin()) - *pcs.begin());
        if (iv == 7 || iv == 5)
        {
            const int r = iv == 7 ? *pcs.begin() : *std::next (pcs.begin());
            return pitchClassName (r) + "5" + (r != bass ? "/" + pitchClassName (bass) : "");
        }
    }

    std::vector<int> candidates (pcs.begin(), pcs.end());
    if (preferredRoot >= 0 && ! pcs.count (pitchClass (preferredRoot)))
        candidates.push_back (pitchClass (preferredRoot)); // rootless voicing

    std::string best;
    double bestCost = 1e9;
    for (int r : candidates)
    {
        std::vector<int> iv;
        for (int pc : pcs)
            iv.push_back (pitchClass (pc - r));
        const auto suf = chordSuffix (iv);
        double cost = (double) suf.size();
        cost += 4.0 * (double) std::count (suf.begin(), suf.end(), '(');
        cost += 2.0 * (double) std::count (suf.begin(), suf.end(), ',');
        if (suf.find ("no3") != std::string::npos) cost += 8.0;
        if (! pcs.count (r)) cost += 3.0;
        if (r != bass) cost += 1.5;
        if (r != bass && preferredRoot >= 0 && bass == pitchClass (preferredRoot)) cost += 4.0; // the user's root is in the bass
        if (preferredRoot >= 0 && r == pitchClass (preferredRoot)) cost -= 4.0;
        if (cost < bestCost)
        {
            bestCost = cost;
            best = pitchClassName (r) + suf + (r != bass && pcs.count (r) ? "/" + pitchClassName (bass) : "");
        }
    }
    return best;
}

// ---- Chord building ---------------------------------------------------------------

int notesInKey (const Chord& c, const Key& key)
{
    int n = 0;
    for (int i : c.intervals)
        n += key.contains (c.root + i) ? 1 : 0;
    return n;
}

namespace
{
bool isDominantShape (const std::vector<int>& iv)
{
    auto has = [&iv] (int x) { return std::find (iv.begin(), iv.end(), x) != iv.end(); };
    return has (4) && has (10);
}

void removeAvoidNotes (std::vector<int>& iv)
{
    auto has = [&iv] (int x) { return std::find (iv.begin(), iv.end(), x) != iv.end(); };
    const bool dom = isDominantShape (iv);
    const bool maj3 = has (4);
    std::vector<int> out;
    std::set<int> seen;
    for (int i : iv)
    {
        if (i == 13 && ! dom) continue;              // b9 only on dominants
        if (i == 17 && maj3) continue;               // natural 11 clashes with the major 3rd
        if (i == 20 && ! dom) continue;              // b13 only on dominants
        if (i == 21 && has (9)) continue;            // 13 doubles the dim7
        if (! seen.insert (pitchClass (i)).second) continue;
        out.push_back (i);
    }
    iv = out;
}

struct Template
{
    std::vector<int> iv;
    double pref; // tie-break: common qualities first
};

// Qualities tried for a root outside the scale (borrowed / chromatic chords).
const std::vector<Template>& borrowedTemplates (Extension ext)
{
    static const std::vector<Template> triads { { { 0, 4, 7 }, 3 }, { { 0, 3, 7 }, 2.5 }, { { 0, 3, 6 }, 1 }, { { 0, 4, 8 }, 0.5 }, { { 0, 5, 7 }, 0.8 } };
    static const std::vector<Template> sevenths { { { 0, 4, 7, 10 }, 3 }, { { 0, 4, 7, 11 }, 2.8 }, { { 0, 3, 7, 10 }, 2.6 },
                                                  { { 0, 3, 6, 10 }, 1.5 }, { { 0, 3, 6, 9 }, 1 }, { { 0, 3, 7, 11 }, 0.6 } };
    static const std::vector<Template> ninths { { { 0, 4, 7, 10, 14 }, 3 }, { { 0, 4, 7, 11, 14 }, 2.8 }, { { 0, 3, 7, 10, 14 }, 2.6 },
                                                { { 0, 4, 7, 10, 13 }, 1.2 }, { { 0, 4, 7, 10, 15 }, 1.1 }, { { 0, 3, 6, 10, 14 }, 1 } };
    static const std::vector<Template> elevenths { { { 0, 3, 7, 10, 14, 17 }, 3 }, { { 0, 5, 7, 10, 14 }, 2.8 },
                                                   { { 0, 4, 7, 11, 14, 18 }, 2.6 }, { { 0, 4, 7, 10, 14, 18 }, 2 } };
    static const std::vector<Template> thirteenths { { { 0, 4, 7, 10, 14, 21 }, 3 }, { { 0, 3, 7, 10, 14, 17, 21 }, 2.6 },
                                                     { { 0, 4, 7, 11, 14, 21 }, 2.8 }, { { 0, 4, 7, 10, 13, 21 }, 1.2 } };
    switch (ext)
    {
        case Extension::triad: return triads;
        case Extension::seventh: return sevenths;
        case Extension::ninth: return ninths;
        case Extension::eleventh: return elevenths;
        case Extension::thirteenth: return thirteenths;
    }
    return triads;
}
} // namespace

Chord diatonicChord (const Key& keyIn, int rootPc, Extension ext)
{
    Key key = keyIn;
    if (auto* parent = harmonyParent (key.def().name))
        key.scale = findScale (parent);

    Chord c;
    c.root = pitchClass (rootPc);
    const int slots = (int) ext;
    const auto& S = key.def().intervals;
    const int rel = pitchClass (c.root - key.tonic);
    const auto pos = std::find (S.begin(), S.end(), rel);

    if (pos == S.end())
    {
        // Borrowed chord: first from the parallel key (modal interchange: bVI, bVII,
        // bIII from the parallel minor; II, III, VI from the parallel major) ...
        const bool maj3 = std::find (S.begin(), S.end(), 4) != S.end();
        const bool min3 = std::find (S.begin(), S.end(), 3) != S.end();
        const Key parallel { key.tonic, findScale (min3 && ! maj3 ? "Major (Ionian)" : "Natural Minor (Aeolian)") };
        if (parallel.contains (c.root))
            return diatonicChord (parallel, c.root, ext);

        // ... otherwise the quality with the most notes in the key.
        double best = -1e9;
        for (const auto& t : borrowedTemplates (ext))
        {
            Chord cand { c.root, t.iv };
            const double score = notesInKey (cand, keyIn) * 10.0 + t.pref;
            if (score > best)
            {
                best = score;
                c.intervals = t.iv;
            }
        }
        return c;
    }

    std::vector<int> iv { 0 };
    if (S.size() == 7)
    {
        const size_t idx = (size_t) (pos - S.begin());
        for (int k = 1; k < slots; ++k)
        {
            int d = pitchClass (S[(idx + 2 * (size_t) k) % 7] - rel);
            if (k >= 4)
                d += 12;
            iv.push_back (d);
        }
    }
    else
    {
        static const std::vector<std::vector<int>> targets {
            { 4, 3, 5, 2 }, { 7, 6, 8 }, { 10, 11, 9 }, { 14, 13, 15 }, { 17, 18 }, { 21, 20 }
        };
        auto hasIv = [&iv] (int x) { return std::find (iv.begin(), iv.end(), x) != iv.end(); };
        for (int k = 1; k < slots; ++k)
        {
            if (k == 2)
            {
                // Fifth: perfect if the scale has it; dim/aug only where they make a real triad;
                // otherwise a chromatic perfect 5th sounds better than a stray b6.
                if (key.contains (c.root + 7)) iv.push_back (7);
                else if (key.contains (c.root + 6) && hasIv (3)) iv.push_back (6);
                else if (key.contains (c.root + 8) && hasIv (4)) iv.push_back (8);
                else iv.push_back (7);
                continue;
            }
            for (int cand : targets[(size_t) k - 1])
                if (key.contains (c.root + cand))
                {
                    if (k == 3 && cand == 9 && ! hasIv (6))
                        continue; // a 6th is not a 7th unless the chord is diminished
                    iv.push_back (cand);
                    break;
                }
        }
    }
    removeAvoidNotes (iv);
    std::sort (iv.begin(), iv.end());
    c.intervals = iv;
    return c;
}

// ---- Scale detection -------------------------------------------------------------

std::vector<ScaleMatch> detectScales (const std::vector<Note>& roots, size_t maxResults)
{
    std::array<double, 12> w {};
    double total = 0.0;
    std::vector<Note> sorted = roots;
    std::sort (sorted.begin(), sorted.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    for (const auto& n : sorted)
    {
        w[(size_t) pitchClass (n.pitch)] += std::max (0.125, n.length);
        total += std::max (0.125, n.length);
    }
    if (sorted.empty() || total <= 0.0)
        return {};
    const int first = pitchClass (sorted.front().pitch);
    const int last = pitchClass (sorted.back().pitch);

    std::vector<ScaleMatch> all;
    const auto& lib = scaleLibrary();
    for (size_t s = 0; s < lib.size(); ++s)
    {
        for (int t = 0; t < 12; ++t)
        {
            ScaleMatch m;
            m.key = { t, (int) s };
            double in = 0.0;
            int usedInScale = 0;
            for (int pc = 0; pc < 12; ++pc)
            {
                if (w[(size_t) pc] <= 0.0)
                    continue;
                if (m.key.contains (pc))
                {
                    in += w[(size_t) pc];
                    ++usedInScale;
                }
                else
                    m.outside.push_back (pc);
            }
            m.coverage = in / total;
            m.fitsAll = m.outside.empty();

            // Tonic evidence: weight on the tonic, first/last note, and its triad tones.
            const Chord tonicChord = diatonicChord (m.key, t, Extension::triad);
            double triadSupport = 0.0;
            for (int i : tonicChord.intervals)
                if (i != 0 && w[(size_t) pitchClass (t + i)] > 0.0)
                    triadSupport += 3.0;

            m.score = m.coverage * 100.0 + lib[s].commonness * 2.0 + w[(size_t) t] / total * 15.0
                    + (first == t ? 6.0 : 0.0) + (last == t ? 4.0 : 0.0) + triadSupport
                    - 0.8 * (double) ((int) lib[s].intervals.size() - usedInScale);
            all.push_back (std::move (m));
        }
    }
    std::sort (all.begin(), all.end(), [] (const ScaleMatch& a, const ScaleMatch& b) {
        if (a.fitsAll != b.fitsAll)
            return a.fitsAll;
        return a.score > b.score;
    });
    if (all.size() > maxResults)
        all.resize (maxResults);
    return all;
}

} // namespace rnm
