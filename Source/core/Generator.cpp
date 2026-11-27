#include "Generator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rnm
{
const std::vector<std::string>& voicingNames()
{
    static const std::vector<std::string> v { "Style default", "Close", "Drop 2", "Open", "Spread" };
    return v;
}

namespace
{
enum StyleId
{
    triads,
    suspended,
    popAdd9,
    sevenths,
    cinematic,
    ninths,
    neoSoul,
    elevenths,
    thirteenths,
    jazz,
    dark,
    altered,
    numStyles
};
} // namespace

const std::vector<StyleDef>& styleLibrary()
{
    static const std::vector<StyleDef> s {
        { "Triads", "Plain major, minor and diminished triads from the scale.", (int) Voicing::close },
        { "Suspended", "Sus2 and sus4 colours, resolving to a plain triad at the end.", (int) Voicing::close },
        { "Pop add9", "Triads with an added 9th, voice-led for a smooth modern pop sound.", (int) Voicing::close },
        { "Sevenths", "Diatonic 7th chords: maj7, m7, 7 and m7b5.", (int) Voicing::close },
        { "Cinematic", "Wide open add9 and sus chords, Lydian #11 colour where the scale has it.", (int) Voicing::spread },
        { "Ninths", "Diatonic 9th chords: maj9, m9, 9.", (int) Voicing::drop2 },
        { "Neo-soul", "m9, m11, maj9 and 13 / 9sus4 dominants in rootless, spread voicings.", (int) Voicing::spread },
        { "Elevenths", "11th chords: m11, 9sus4 on dominants, maj9(#11) where the scale allows.", (int) Voicing::open },
        { "Thirteenths", "Full extended harmony: maj13, m13, 13.", (int) Voicing::open },
        { "Jazz (secondary dominants)", "7ths and 9ths, with a dominant 7 on every root that resolves up a 4th or down a half step.", (int) Voicing::drop2 },
        { "Dark (diminished & augmented)", "Leading-tone dim7s, augmented dominants, m(maj7) tonic and half-diminished chords.", (int) Voicing::close },
        { "Altered jazz", "Altered dominants (7#9, 7b9b13, 13b9), m11 and maj9(#11): the most complex style.", (int) Voicing::drop2 },
    };
    return s;
}

namespace
{
bool has (const std::vector<int>& iv, int x) { return std::find (iv.begin(), iv.end(), x) != iv.end(); }
bool isMinor (const Chord& c) { return has (c.intervals, 3) && ! has (c.intervals, 4); }
bool isMajor (const Chord& c) { return has (c.intervals, 4); }
bool isDim (const Chord& c) { return isMinor (c) && has (c.intervals, 6) && ! has (c.intervals, 7); }
bool isDominant (const Chord& c) { return has (c.intervals, 4) && has (c.intervals, 10); }

int nextInterval (const std::vector<Note>& roots, size_t i)
{
    if (roots.size() < 2)
        return -1;
    const auto& next = roots[(i + 1) % roots.size()];
    if (i + 1 >= roots.size() && roots.size() < 3)
        return -1;
    return pitchClass (next.pitch - roots[i].pitch);
}

bool isLast (const std::vector<Note>& roots, size_t i) { return i + 1 == roots.size(); }

Chord withIntervals (int root, std::vector<int> iv)
{
    std::sort (iv.begin(), iv.end());
    return { pitchClass (root), iv };
}

} // namespace

Chord styleChord (int style, const std::vector<Note>& roots, size_t i, const Key& key)
{
    const int r = pitchClass (roots[i].pitch);
    const int next = nextInterval (roots, i);
    const bool resolvesUpFourth = next == 5;
    const bool resolvesDownHalf = next == 11;
    const bool leadsUpHalf = next == 1;
    const bool inKey = key.contains (r);

    const Chord tri = diatonicChord (key, r, Extension::triad);
    const Chord sev = diatonicChord (key, r, Extension::seventh);

    switch (style)
    {
        case triads:
            return tri;

        case suspended:
        {
            if (isLast (roots, i) || isDim (tri))
                return tri;
            if (key.contains (r + 5) && (isMajor (tri) || (i % 2 == 0 && ! key.contains (r + 2))))
                return withIntervals (r, { 0, 5, 7 });
            if (key.contains (r + 2) && key.contains (r + 7))
                return withIntervals (r, { 0, 2, 7 });
            return tri;
        }

        case popAdd9:
        {
            Chord c = tri;
            if (! isDim (c) && key.contains (r + 2))
                c.intervals.push_back (14);
            if (! inKey && ! isDim (c))
                c.intervals.push_back (14); // borrowed chord: add9 for colour
            std::sort (c.intervals.begin(), c.intervals.end());
            c.intervals.erase (std::unique (c.intervals.begin(), c.intervals.end()), c.intervals.end());
            return c;
        }

        case sevenths:
            return sev;

        case cinematic:
        {
            if (isDim (tri))
                return withIntervals (r, { 0, 3, 6, 10 });
            Chord c = tri;
            const bool tonicChord = r == key.tonic || isLast (roots, i);
            if (isMajor (tri) && ! tonicChord && key.contains (r + 2))
                c = withIntervals (r, { 0, 2, 7, 14 - 12 + 12 }); // sus2 (with the 9th on top)
            else if (key.contains (r + 2) || ! inKey)
                c.intervals.push_back (14);
            else if (key.contains (r + 5))
                c = withIntervals (r, { 0, 5, 7, 10 });
            if (isMajor (tri) && key.contains (r + 6))
                c.intervals.push_back (18); // Lydian colour
            std::sort (c.intervals.begin(), c.intervals.end());
            c.intervals.erase (std::unique (c.intervals.begin(), c.intervals.end()), c.intervals.end());
            return c;
        }

        case ninths:
            return diatonicChord (key, r, Extension::ninth);

        case neoSoul:
        {
            if (isDim (tri))
                return diatonicChord (key, r, Extension::ninth);
            if (isMinor (sev))
            {
                Chord c = withIntervals (r, { 0, 3, 7, 10, 14 });
                if (key.contains (r + 5) && inKey)
                    c.intervals.push_back (17);
                return c;
            }
            if (isDominant (sev) || (! inKey && isMajor (tri)))
                return i % 2 == 0 ? withIntervals (r, { 0, 4, 10, 14, 21 }) : withIntervals (r, { 0, 5, 7, 10, 14 });
            Chord c = withIntervals (r, { 0, 4, 7, 11, 14 });
            if (key.contains (r + 6))
                c.intervals.push_back (18);
            return c;
        }

        case elevenths:
        {
            Chord c = diatonicChord (key, r, Extension::eleventh);
            if (isDominant (c))
                return withIntervals (r, { 0, 5, 7, 10, 14 }); // 9sus4 / "11"
            if (isMajor (c) && ! has (c.intervals, 18) && has (c.intervals, 11) && key.contains (r + 6))
                c.intervals.push_back (18);
            return c;
        }

        case thirteenths:
            return diatonicChord (key, r, Extension::thirteenth);

        case jazz:
        {
            if (! isLast (roots, i) || roots.size() >= 3)
            {
                if (resolvesUpFourth || resolvesDownHalf)
                {
                    const auto& target = roots[(i + 1) % roots.size()];
                    const Chord t = diatonicChord (key, target.pitch, Extension::triad);
                    return isMinor (t) ? withIntervals (r, { 0, 4, 7, 10, 13 }) : withIntervals (r, { 0, 4, 7, 10, 14 });
                }
            }
            Chord c = diatonicChord (key, r, Extension::ninth);
            return c.intervals.size() >= 4 ? c : sev;
        }

        case dark:
        {
            if (leadsUpHalf && ! isLast (roots, i))
                return withIntervals (r, { 0, 3, 6, 9 });          // leading-tone dim7
            if (resolvesUpFourth && (! isLast (roots, i) || roots.size() >= 3))
            {
                const bool toTonic = pitchClass (roots[(i + 1) % roots.size()].pitch) == key.tonic;
                if (isMinor (tri) && ! toTonic && i % 2 == 0)
                    return withIntervals (r, { 0, 3, 6, 10 });     // half-diminished ii
                return withIntervals (r, { 0, 4, 8, 10 });         // augmented dominant 7#5
            }
            if (r == key.tonic && isMinor (tri))
                return withIntervals (r, { 0, 3, 7, 11 });         // m(maj7)
            if (isMinor (tri) && pitchClass (r - key.tonic) == 2)
                return withIntervals (r, { 0, 3, 6, 10 });         // ii half-diminished
            if (isMajor (tri) && ! isDominant (sev) && i % 2 == 1 && r != key.tonic && ! isLast (roots, i))
                return withIntervals (r, { 0, 4, 8 });             // augmented colour
            if (isDim (tri))
                return withIntervals (r, { 0, 3, 6, 9 });
            if (isDominant (sev))
                return withIntervals (r, { 0, 4, 7, 10, 13 });     // dark dominant 7(b9)
            return sev;
        }

        case altered:
        {
            const bool functionalDom = (resolvesUpFourth || resolvesDownHalf) && (! isLast (roots, i) || roots.size() >= 3);
            if (functionalDom || isDominant (sev))
            {
                const auto& target = roots[(i + 1) % roots.size()];
                const Chord t = diatonicChord (key, target.pitch, Extension::triad);
                if (isMinor (t))
                    return withIntervals (r, { 0, 4, 10, 13, 20 });   // 7(b9,b13)
                return i % 2 == 0 ? withIntervals (r, { 0, 4, 10, 15 }) // 7(#9)
                                  : withIntervals (r, { 0, 4, 10, 13, 21 }); // 13(b9)
            }
            if (isDim (tri))
                return withIntervals (r, { 0, 3, 6, 10, 14 });        // m9b5
            if (isMinor (tri))
                return withIntervals (r, { 0, 3, 7, 10, 14, 17 });    // m11
            return withIntervals (r, { 0, 4, 7, 11, 14, 18 });        // maj9(#11)
        }

        default:
            return tri;
    }
}

// ---- Voicing -------------------------------------------------------------------

namespace
{
double voiceLeadingCost (const std::vector<int>& a, const std::vector<int>& prev)
{
    double cost = 0.0;
    for (int n : a)
    {
        int best = 99;
        for (int p : prev)
            best = std::min (best, std::abs (n - p));
        cost += best;
    }
    for (int p : prev)
    {
        int best = 99;
        for (int n : a)
            best = std::min (best, std::abs (n - p));
        cost += 0.5 * best;
    }
    return cost;
}

std::vector<int> upperPitchClasses (const Chord& c, bool addBass)
{
    std::vector<int> iv = c.intervals;
    // Thin out: with a bass, 4+ note chords drop the root up top; 6+ notes drop the 5th too.
    if (addBass && iv.size() >= 4)
        iv.erase (std::remove (iv.begin(), iv.end(), 0), iv.end());
    if (iv.size() >= 6 && has (iv, 7))
        iv.erase (std::remove (iv.begin(), iv.end(), 7), iv.end());
    if (iv.size() >= 6 && has (iv, 17) && has (iv, 21))
        iv.erase (std::remove (iv.begin(), iv.end(), 14), iv.end());
    std::vector<int> pcs;
    for (int i : iv)
        pcs.push_back (pitchClass (c.root + i));
    std::sort (pcs.begin(), pcs.end());
    pcs.erase (std::unique (pcs.begin(), pcs.end()), pcs.end());
    return pcs;
}

std::vector<int> applyVoicing (std::vector<int> v, Voicing type, int floorPitch)
{
    std::sort (v.begin(), v.end());
    const size_t n = v.size();
    switch (type)
    {
        case Voicing::drop2:
            if (n >= 4)
                v[n - 2] -= 12;
            break;
        case Voicing::open:
            if (n >= 4)
            {
                v[n - 2] -= 12;
                if (n >= 5)
                    v[n - 4] -= 12;
            }
            else if (n == 3)
                v[1] += 12; // open triad: 1-5-3
            break;
        case Voicing::spread:
            for (size_t k = 1; k < n; k += 2)
                v[k] += 12;
            break;
        default:
            break;
    }
    std::sort (v.begin(), v.end());
    // Keep clear of the bass.
    while (! v.empty() && v.front() < floorPitch)
    {
        v.front() += 12;
        std::sort (v.begin(), v.end());
    }
    v.erase (std::unique (v.begin(), v.end()), v.end());
    return v;
}

std::vector<int> voiceChord (const Chord& c, int bassPitch, const std::vector<int>& prevClose, const GenOptions& opt,
                             Voicing type)
{
    const auto pcs = upperPitchClasses (c, opt.addBass);
    const int floorPitch = opt.addBass ? bassPitch + 3 : 0;
    const int lo = std::max (46, floorPitch);

    std::vector<int> best;
    double bestCost = std::numeric_limits<double>::max();
    for (size_t rot = 0; rot < pcs.size(); ++rot)
    {
        // Close position, starting from pcs[rot].
        std::vector<int> base;
        int prevNote = -1;
        for (size_t k = 0; k < pcs.size(); ++k)
        {
            int pc = pcs[(rot + k) % pcs.size()];
            int note = pc + 36;
            while (note <= prevNote)
                note += 12;
            base.push_back (note);
            prevNote = note;
        }
        for (int oct = 0; oct < 6; ++oct)
        {
            std::vector<int> cand;
            for (int b : base)
                cand.push_back (b + 12 * oct);
            if (cand.front() < lo || cand.back() > 88)
                continue;
            double mean = 0.0;
            for (int x : cand)
                mean += x;
            mean /= (double) cand.size();
            double cost = std::abs (mean - opt.centre) * (prevClose.empty() ? 2.0 : 0.6);
            if (! prevClose.empty())
                cost += voiceLeadingCost (cand, prevClose);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = cand;
            }
        }
    }
    if (best.empty())
    {
        int prevNote = lo - 1;
        for (int pc : pcs)
        {
            int note = pc;
            while (note <= prevNote)
                note += 12;
            best.push_back (note);
            prevNote = note;
        }
    }
    return type == Voicing::close ? best : applyVoicing (best, type, floorPitch);
}
} // namespace

std::string Progression::summary() const
{
    std::string s;
    for (size_t i = 0; i < chords.size(); ++i)
        s += (i ? "  " : "") + chords[i].chord.name();
    return s;
}

Progression generate (const std::vector<Note>& rootsIn, const Key& key, int style, const GenOptions& opt)
{
    Progression p;
    p.style = std::clamp (style, 0, (int) styleLibrary().size() - 1);
    std::vector<Note> roots = rootsIn;
    std::stable_sort (roots.begin(), roots.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });

    const int numStyles = (int) styleLibrary().size();
    std::vector<int> prevClose;
    for (size_t i = 0; i < roots.size(); ++i)
    {
        const int st = roots[i].style >= 0 && roots[i].style < numStyles ? roots[i].style : p.style;
        const Voicing type = opt.voicing == Voicing::styleDefault ? (Voicing) styleLibrary()[(size_t) st].defaultVoicing : opt.voicing;
        ChordEvent ev;
        ev.style = st;
        ev.chord = styleChord (st, roots, i, key);
        ev.start = roots[i].start;
        ev.length = roots[i].length;
        ev.rootPitch = roots[i].pitch;

        auto upperClose = voiceChord (ev.chord, roots[i].pitch, prevClose, opt, Voicing::close);
        auto upper = type == Voicing::close ? upperClose : voiceChord (ev.chord, roots[i].pitch, prevClose, opt, type);
        prevClose = upperClose;

        if (opt.addBass)
            ev.pitches.push_back (roots[i].pitch);
        for (int u : upper)
            if (u != roots[i].pitch)
                ev.pitches.push_back (u);

        for (size_t k = 0; k < ev.pitches.size(); ++k)
        {
            const bool bass = opt.addBass && k == 0;
            p.notes.push_back ({ ev.pitches[k], ev.start, ev.length, std::clamp (bass ? opt.velocity + 8 : opt.velocity, 1, 127) });
        }
        p.chords.push_back (std::move (ev));
    }
    return p;
}

std::vector<Progression> generateAll (const std::vector<Note>& roots, const Key& key, const GenOptions& opt)
{
    std::vector<Progression> all;
    for (int s = 0; s < (int) styleLibrary().size(); ++s)
        all.push_back (generate (roots, key, s, opt));
    return all;
}

} // namespace rnm
