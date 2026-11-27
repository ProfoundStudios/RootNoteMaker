#include "Harmonizer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rnm
{
const std::vector<std::string>& melodyStyleNames()
{
    static const std::vector<std::string> s { "Hook (catchy motif)", "Long tones (pad line)", "Arpeggio (8ths)", "Call & response" };
    return s;
}

const std::vector<std::string>& counterChordStyleNames()
{
    static const std::vector<std::string> s { "High pad (upper structure)", "Offbeat stabs", "Arpeggio (16ths)", "3rds under the melody" };
    return s;
}

namespace
{
struct Rng
{
    uint32_t state;
    explicit Rng (uint32_t seed) : state (seed * 2654435761u + 12345u) {}
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    double uniform() { return (double) (next() % 10000) / 10000.0; }
    int pick (int n) { return n > 0 ? (int) (next() % (uint32_t) n) : 0; }
};

struct Step
{
    double pos, len;
    bool strong;
};

// Rhythm cells for one 4-beat bar.
std::vector<std::vector<Step>> rhythmCells (int style)
{
    switch (style)
    {
        case 0: // hook
            return { { { 0.0, 1.5, true }, { 1.5, 0.5, false }, { 2.0, 1.0, true }, { 3.0, 1.0, false } },
                     { { 0.5, 0.5, false }, { 1.0, 1.0, true }, { 2.0, 0.5, true }, { 2.5, 1.5, false } },
                     { { 0.0, 0.5, true }, { 0.5, 0.5, false }, { 1.0, 1.0, false }, { 2.5, 0.5, false }, { 3.0, 1.0, true } },
                     { { 0.0, 0.75, true }, { 0.75, 0.75, false }, { 1.5, 1.0, false }, { 3.0, 0.5, true }, { 3.5, 0.5, false } } };
        case 1: // long tones
            return { { { 0.0, 2.0, true }, { 2.0, 2.0, true } }, { { 0.0, 3.0, true }, { 3.0, 1.0, false } }, { { 0.0, 4.0, true } } };
        case 2: // arpeggio 8ths
        {
            std::vector<Step> c;
            for (int k = 0; k < 8; ++k)
                c.push_back ({ k * 0.5, 0.5, k % 2 == 0 });
            return { c };
        }
        default: // call & response: answer in the second half of the bar
            return { { { 2.0, 0.5, true }, { 2.5, 0.5, false }, { 3.0, 0.5, false }, { 3.5, 0.5, true } },
                     { { 2.5, 0.5, false }, { 3.0, 1.0, true } },
                     { { 2.0, 0.75, true }, { 2.75, 0.75, false }, { 3.5, 0.5, true } } };
    }
}

bool inSet (const std::vector<int>& pcs, int pitch)
{
    return std::find (pcs.begin(), pcs.end(), pitchClass (pitch)) != pcs.end();
}

// Next scale tone above (dir > 0) or below a pitch.
int scaleStep (const Key& key, int pitch, int dir)
{
    for (int k = 1; k <= 4; ++k)
    {
        const int p = pitch + dir * k;
        if (key.contains (p))
            return p;
    }
    return pitch + dir * 2;
}

// Close voicing of the colour tones (3rd, 5th, 7th, extensions) in a register,
// moving as little as possible from the previous voicing.
std::vector<int> upperVoicing (const HarmonyChord& c, int lo, int hi, const std::vector<int>& prev, int maxNotes)
{
    std::vector<int> pcs;
    for (int pc : c.pcs)
        if (pc != c.root || c.pcs.size() <= 3)
            pcs.push_back (pc);
    if (pcs.empty())
        pcs = c.pcs;
    if ((int) pcs.size() > maxNotes)
    {
        // Keep the 3rd and 7th-ish tones: drop the 5th first.
        auto fifth = std::find (pcs.begin(), pcs.end(), pitchClass (c.root + 7));
        if (fifth != pcs.end())
            pcs.erase (fifth);
        while ((int) pcs.size() > maxNotes)
            pcs.pop_back();
    }
    std::sort (pcs.begin(), pcs.end());

    std::vector<int> best;
    double bestCost = std::numeric_limits<double>::max();
    for (size_t rot = 0; rot < pcs.size(); ++rot)
        for (int base = lo; base < lo + 12; ++base)
        {
            if (pitchClass (base) != pcs[rot])
                continue;
            std::vector<int> v { base };
            for (size_t k = 1; k < pcs.size(); ++k)
            {
                int n = v.back() + 1;
                while (pitchClass (n) != pcs[(rot + k) % pcs.size()])
                    ++n;
                v.push_back (n);
            }
            for (int oct = 0; oct < 3; ++oct)
            {
                std::vector<int> cand;
                for (int x : v)
                    cand.push_back (x + 12 * oct);
                if (cand.front() < lo || cand.back() > hi)
                    continue;
                double cost = 0.0;
                if (prev.empty())
                {
                    double mean = 0.0;
                    for (int x : cand)
                        mean += x;
                    cost = std::abs (mean / (double) cand.size() - (lo + hi) * 0.5);
                }
                else
                    for (int x : cand)
                    {
                        int d = 99;
                        for (int p : prev)
                            d = std::min (d, std::abs (x - p));
                        cost += d;
                    }
                if (cost < bestCost)
                {
                    bestCost = cost;
                    best = cand;
                }
            }
        }
    return best;
}
} // namespace

std::vector<HarmonyChord> harmonyChords (const std::vector<Note>& rootsIn, const std::vector<Note>& chordNotes)
{
    auto roots = rootsIn;
    std::sort (roots.begin(), roots.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    std::vector<HarmonyChord> out;
    for (const auto& r : roots)
    {
        HarmonyChord c;
        c.start = r.start;
        c.length = r.length;
        c.root = pitchClass (r.pitch);
        c.bass = r.pitch;
        c.pcs.push_back (c.root);
        const double probe = r.start + std::min (r.length * 0.5, 0.25);
        for (const auto& n : chordNotes)
            if (n.start <= probe && n.end() > probe && ! inSet (c.pcs, n.pitch))
                c.pcs.push_back (pitchClass (n.pitch));
        if (c.pcs.size() == 1)
        {
            c.pcs.push_back (pitchClass (c.root + 4));
            c.pcs.push_back (pitchClass (c.root + 7));
        }
        out.push_back (c);
    }
    return out;
}

std::vector<Note> counterMelody (const std::vector<HarmonyChord>& chords, const Key& key, int style, uint32_t seed, int lo, int hi)
{
    std::vector<Note> out;
    if (chords.empty())
        return out;
    Rng rng (seed + 1u);
    const auto cells = rhythmCells (style);
    // One motif for the whole progression (repetition is what makes a hook), with
    // a variation on every other bar for longer progressions.
    const int motif = rng.pick ((int) cells.size());
    const int variation = rng.pick ((int) cells.size());
    const int centre = (lo + hi) / 2;
    int prev = centre;
    int prevBass = chords.front().bass;
    int arpDir = 1;
    int repeatCount = 0;
    int barCounter = 0;

    for (size_t ci = 0; ci < chords.size(); ++ci)
    {
        const auto& c = chords[ci];
        const bool lastChord = ci + 1 == chords.size();
        const int bassMove = c.bass - prevBass;
        prevBass = c.bass;

        for (double barStart = 0.0; barStart < c.length - 1e-9; barStart += 4.0, ++barCounter)
        {
            const auto& cell = cells[(size_t) ((barCounter % 2 == 1 && cells.size() > 1) ? variation : motif)];
            const bool finalBar = lastChord && barStart + 4.0 >= c.length - 1e-9;
            for (size_t si = 0; si < cell.size(); ++si)
            {
                const auto& st = cell[si];
                const double pos = barStart + st.pos;
                if (pos >= c.length - 1e-9)
                    break;
                const double len = std::min (st.len, c.length - pos);
                int pitch = prev;

                const bool resolve = finalBar && si + 1 == cell.size() && style != 2;
                if (resolve)
                {
                    // End on the tonic or the 3rd of the key, nearest to where we are.
                    int best = prev, bestD = 99;
                    for (int p = lo; p <= hi; ++p)
                        if ((pitchClass (p - key.tonic) == 0 || (key.contains (p) && (pitchClass (p - key.tonic) == 3 || pitchClass (p - key.tonic) == 4)))
                            && inSet (c.pcs, p) && std::abs (p - prev) < bestD)
                        {
                            bestD = std::abs (p - prev);
                            best = p;
                        }
                    if (bestD == 99)
                        for (int p = lo; p <= hi; ++p)
                            if (inSet (c.pcs, p) && std::abs (p - prev) < bestD)
                            {
                                bestD = std::abs (p - prev);
                                best = p;
                            }
                    pitch = best;
                }
                else if (st.strong || style == 2)
                {
                    // Chord tone, preferring colour tones, small steps, contrary motion to the bass.
                    double bestCost = 1e9;
                    for (int p = lo; p <= hi; ++p)
                    {
                        if (! inSet (c.pcs, p))
                            continue;
                        const int d = p - prev;
                        double cost = std::abs (d) * 1.0;
                        if (pitchClass (p) == c.root) cost += 2.5;
                        if (std::abs (d) > 7) cost += 4.0;
                        if (d == 0) cost += repeatCount >= 1 ? 3.0 : 0.8;
                        if (bassMove > 0 && d < 0) cost -= 1.2;
                        if (bassMove < 0 && d > 0) cost -= 1.2;
                        if (style == 2)
                        {
                            if (d == 0) cost += 6.0;
                            if ((d > 0) != (arpDir > 0)) cost += 5.0;
                        }
                        cost += std::abs (p - centre) * 0.12 + rng.uniform() * 1.6;
                        if (cost < bestCost)
                        {
                            bestCost = cost;
                            pitch = p;
                        }
                    }
                    if (style == 2 && (pitch >= hi - 2 || pitch <= lo + 2))
                        arpDir = -arpDir;
                }
                else
                {
                    // Weak beat: a passing or neighbour scale tone.
                    int dir = rng.uniform() < 0.5 ? 1 : -1;
                    if (prev > centre + 5) dir = -1;
                    if (prev < centre - 5) dir = 1;
                    pitch = scaleStep (key, prev, dir);
                    if (rng.uniform() < 0.3)
                        pitch = scaleStep (key, pitch, dir); // skip a step now and then
                    pitch = std::clamp (pitch, lo, hi);
                    if (! key.contains (pitch))
                        pitch = prev;
                }
                repeatCount = pitch == prev ? repeatCount + 1 : 0;
                prev = pitch;
                out.push_back ({ pitch, c.start + pos, len, st.strong ? 100 : 86 });
            }
        }
    }
    return out;
}

std::vector<Note> counterChords (const std::vector<HarmonyChord>& chords, const Key& key, int style, uint32_t seed,
                                 const std::vector<Note>& melodyIn)
{
    std::vector<Note> out;
    if (chords.empty())
        return out;

    if (style == 3)
    {
        // Diatonic 3rds under the melody (the classic doubled vocal / lead harmony),
        // switching to the chord tone below where a 3rd would clash with the chord.
        const auto melody = melodyIn.empty() ? counterMelody (chords, key, 0, seed) : melodyIn;
        for (const auto& m : melody)
        {
            const HarmonyChord* c = &chords.front();
            for (const auto& ch : chords)
                if (ch.start <= m.start + 1e-9 && ch.start + ch.length > m.start + 1e-9)
                    c = &ch;
            int h = scaleStep (key, scaleStep (key, m.pitch, -1), -1);
            const bool strong = std::fmod (m.start - c->start + 1e-9, 1.0) < 1e-6;
            if (strong && ! inSet (c->pcs, h))
            {
                // nearest chord tone below the melody, at least a minor 3rd away
                for (int p = m.pitch - 3; p > m.pitch - 10; --p)
                    if (inSet (c->pcs, p))
                    {
                        h = p;
                        break;
                    }
            }
            out.push_back ({ h, m.start, m.length, std::max (1, m.velocity - 12) });
        }
        return out;
    }

    std::vector<int> prev;
    Rng rng (seed + 7u);
    const bool stabsOnBeat = style == 1 && rng.uniform() < 0.25;
    for (const auto& c : chords)
    {
        const auto v = upperVoicing (c, style == 2 ? 60 : 67, style == 2 ? 84 : 91, prev, 4);
        if (v.empty())
            continue;
        prev = v;
        if (style == 0)
        {
            for (int p : v)
                out.push_back ({ p, c.start, c.length, 72 });
        }
        else if (style == 1)
        {
            // Offbeat stabs: short chords on the "and" of each beat.
            for (double b = stabsOnBeat ? 0.0 : 0.5; b < c.length - 1e-9; b += 1.0)
                for (int p : v)
                    out.push_back ({ p, c.start + b, std::min (0.25, c.length - b), 92 });
        }
        else
        {
            // 16th arpeggio up through the voicing and an octave above.
            std::vector<int> seq = v;
            for (int p : v)
                if (p + 12 <= 96)
                    seq.push_back (p + 12);
            std::sort (seq.begin(), seq.end());
            const int pattern = (int) (seed % 2);
            int k = 0;
            for (double b = 0.0; b < c.length - 1e-9; b += 0.25, ++k)
            {
                int idx;
                if (pattern == 0)
                    idx = k % (int) seq.size(); // up
                else
                {
                    const int period = std::max (1, 2 * (int) seq.size() - 2);
                    const int ph = k % period;
                    idx = ph < (int) seq.size() ? ph : period - ph; // up-down
                }
                out.push_back ({ seq[(size_t) idx], c.start + b, std::min (0.25, c.length - b), k % 4 == 0 ? 96 : 78 });
            }
        }
    }
    return out;
}

} // namespace rnm
