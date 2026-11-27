// Tests for the theory core, the generator, the pattern player and the piano.
#include "../Source/core/Generator.h"
#include "../Source/core/Harmonizer.h"
#include "../Source/core/Song.h"
#include "../Source/core/PatternPlayer.h"
#include "../Source/core/PianoSynth.h"

#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace rnm;

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.c_str());
    if (! ok)
        ++failures;
}

static std::vector<Note> roots (std::initializer_list<int> pitches, double len = 4.0)
{
    std::vector<Note> r;
    double t = 0.0;
    for (int p : pitches)
    {
        r.push_back ({ p, t, len, 100 });
        t += len;
    }
    return r;
}

static std::string names (const Progression& p) { return p.summary(); }

static Key key (int tonic, const char* scale) { return { tonic, findScale (scale) }; }

static void scaleLibraryTests()
{
    std::printf ("Scale library\n");
    const auto& lib = scaleLibrary();
    check (lib.size() >= 65, std::to_string (lib.size()) + " scales and modes");
    std::set<std::vector<int>> unique;
    std::set<std::string> namesSeen;
    bool valid = true;
    for (const auto& s : lib)
    {
        unique.insert (s.intervals);
        namesSeen.insert (s.name);
        valid = valid && ! s.intervals.empty() && s.intervals[0] == 0 && std::is_sorted (s.intervals.begin(), s.intervals.end())
             && s.intervals.back() < 12;
    }
    check (valid, "every scale starts on the tonic and ascends within an octave");
    check (unique.size() == lib.size(), "no duplicate interval sets (" + std::to_string (unique.size()) + " unique)");
    check (namesSeen.size() == lib.size(), "no duplicate names");
    check (lib[(size_t) findScale ("Dorian")].intervals == std::vector<int> ({ 0, 2, 3, 5, 7, 9, 10 }), "Dorian = 1 2 b3 4 5 6 b7");
    check (lib[(size_t) findScale ("Phrygian Dominant")].intervals == std::vector<int> ({ 0, 1, 4, 5, 7, 8, 10 }), "Phrygian dominant = 1 b2 3 4 5 b6 b7");
    check (lib[(size_t) findScale ("Altered")].intervals == std::vector<int> ({ 0, 1, 3, 4, 6, 8, 10 }), "Altered = 1 b2 #2 3 b5 b6 b7");
    check (lib[(size_t) findScale ("Hungarian Minor")].intervals == std::vector<int> ({ 0, 2, 3, 6, 7, 8, 11 }), "Hungarian minor = 1 2 b3 #4 5 b6 7");
    check (lib[(size_t) findScale ("Minor Pentatonic")].intervals == std::vector<int> ({ 0, 3, 5, 7, 10 }), "Minor pentatonic");
    check (lib[(size_t) findScale ("Lydian Dominant")].intervals == std::vector<int> ({ 0, 2, 4, 6, 7, 9, 10 }), "Lydian dominant");
}

static void namingTests()
{
    std::printf ("Chord names\n");
    struct T { std::vector<int> iv; const char* name; } cases[] {
        { { 0, 4, 7 }, "" }, { { 0, 3, 7 }, "m" }, { { 0, 3, 6 }, "dim" }, { { 0, 4, 8 }, "aug" },
        { { 0, 5, 7 }, "sus4" }, { { 0, 2, 7 }, "sus2" }, { { 0, 4, 7, 11 }, "maj7" }, { { 0, 4, 7, 10 }, "7" },
        { { 0, 3, 7, 10 }, "m7" }, { { 0, 3, 6, 10 }, "m7b5" }, { { 0, 3, 6, 9 }, "dim7" }, { { 0, 3, 7, 11 }, "m(maj7)" },
        { { 0, 4, 8, 10 }, "7#5" }, { { 0, 4, 7, 11, 14 }, "maj9" }, { { 0, 3, 7, 10, 14 }, "m9" }, { { 0, 4, 7, 10, 14 }, "9" },
        { { 0, 3, 7, 10, 14, 17 }, "m11" }, { { 0, 4, 7, 10, 14, 21 }, "13" }, { { 0, 4, 7, 11, 14, 21 }, "maj13" },
        { { 0, 4, 7, 10, 13 }, "7(b9)" }, { { 0, 4, 10, 15 }, "7(#9)" }, { { 0, 4, 7, 11, 14, 18 }, "maj9(#11)" },
        { { 0, 5, 7, 10, 14 }, "9sus4" }, { { 0, 5, 7, 10 }, "7sus4" }, { { 0, 4, 7, 14 }, "add9" }, { { 0, 3, 7, 14 }, "madd9" },
        { { 0, 4, 7, 9 }, "6" }, { { 0, 3, 7, 9 }, "m6" }, { { 0, 4, 7, 9, 14 }, "6/9" }, { { 0, 4, 10, 13, 20 }, "7(b9,b13)" },
        { { 0, 4, 10, 13, 21 }, "13(b9)" }, { { 0, 3, 6, 10, 14 }, "m9b5" }, { { 0, 4, 6, 10 }, "7b5" },
    };
    for (const auto& c : cases)
    {
        const auto got = chordSuffix (c.iv);
        check (got == c.name, "C" + std::string (c.name) + " named \"C" + got + "\"");
    }
    check (identifyChord ({ 52, 55, 60 }) == "C/E", "E G C = " + identifyChord ({ 52, 55, 60 }));
    check (identifyChord ({ 45, 60, 64, 67 }) == "Am7", "A C E G = " + identifyChord ({ 45, 60, 64, 67 }));
    check (identifyChord ({ 45, 60, 64, 67, 70 }, 9) == "Am7(b9)", "A C E G Bb over A = " + identifyChord ({ 45, 60, 64, 67, 70 }, 9));
    check (identifyChord ({ 50, 64, 67, 71, 74 }) == "Em7/D" || identifyChord ({ 50, 64, 67, 71, 74 }) == "G6/D", "D E G B D = " + identifyChord ({ 50, 64, 67, 71, 74 }));
    check (identifyChord ({ 43, 59, 62, 65, 69 }, 7) == "G9", "G B D F A = " + identifyChord ({ 43, 59, 62, 65, 69 }, 7));
}

static void diatonicTests()
{
    std::printf ("Diatonic chords\n");
    const auto r = roots ({ 48, 50, 52, 53, 55, 57, 59 });
    const Key cMaj = key (0, "Major (Ionian)");
    check (names (generate (r, cMaj, 0)) == "C  Dm  Em  F  G  Am  Bdim", "C major triads: " + names (generate (r, cMaj, 0)));
    check (names (generate (r, cMaj, 3)) == "Cmaj7  Dm7  Em7  Fmaj7  G7  Am7  Bm7b5", "C major 7ths: " + names (generate (r, cMaj, 3)));
    const auto n9 = names (generate (r, cMaj, 5));
    check (n9 == "Cmaj9  Dm9  Em7  Fmaj9  G9  Am9  Bm7b5", "C major 9ths (b9 avoided on iii and vii): " + n9);
    const auto n13 = names (generate (r, cMaj, 8));
    check (n13.find ("G13") != std::string::npos && n13.find ("Dm13") != std::string::npos, "13ths: " + n13);

    const Key aMin = key (9, "Natural Minor (Aeolian)");
    const auto am = names (generate (roots ({ 45, 50, 52, 41, 43 }), aMin, 0));
    check (am == "Am  Dm  Em  F  G", "A minor triads: " + am);
    const Key aHarm = key (9, "Harmonic Minor");
    const auto ah = names (generate (roots ({ 45, 50, 52, 45 }), aHarm, 3));
    check (ah == "Am(maj7)  Dm7  E7  Am(maj7)", "A harmonic minor 7ths: " + ah);

    // Borrowed chord: Bb in C major gets a major triad (bVII).
    const auto bor = names (generate (roots ({ 48, 58, 53, 48 }), cMaj, 0));
    check (bor == "C  Bb  F  C", "borrowed bVII: " + bor);

    // Pentatonic scale: still gives full triads where it can.
    const auto pent = names (generate (roots ({ 45, 48, 50, 52 }), key (9, "Minor Pentatonic"), 0));
    std::printf ("    A minor pentatonic triads: %s\n", pent.c_str());
    check (pent.rfind ("Am", 0) == 0, "A minor pentatonic starts on Am");
}

static void styleTests()
{
    std::printf ("Styles\n");
    const Key cMaj = key (0, "Major (Ionian)");
    const auto r = roots ({ 57, 50, 55, 48 }); // A D G C
    const auto all = generateAll (r, cMaj);
    check (all.size() == styleLibrary().size() && all.size() >= 10, std::to_string (all.size()) + " styles");
    for (size_t s = 0; s < all.size(); ++s)
        std::printf ("    %-30s %s\n", styleLibrary()[s].name.c_str(), all[s].summary().c_str());

    const auto jazz = all[9].summary();
    check (jazz.rfind ("A7(b9)  D9  G9", 0) == 0, "jazz: secondary dominants around the cycle: " + jazz);
    const auto dark = all[10].summary();
    check (dark.find ("dim") != std::string::npos || dark.find ("#5") != std::string::npos || dark.find ("aug") != std::string::npos,
           "dark style uses dim/aug: " + dark);
    const auto darkLeading = generate (roots ({ 48, 56, 57, 50 }), cMaj, 10).summary(); // C G# A D
    check (darkLeading.find ("Abdim7") != std::string::npos, "dark: G#/Ab leading into A is dim7: " + darkLeading);
    const auto sus = all[1].summary();
    check (sus.find ("sus") != std::string::npos, "suspended style: " + sus);

    // Every style: chord notes are in a sane range, sit above the bass, and each chord has 3+ notes.
    bool sane = true;
    for (const auto& p : all)
        for (const auto& c : p.chords)
        {
            sane = sane && c.pitches.size() >= 3 && c.pitches.front() == c.rootPitch;
            for (size_t k = 1; k < c.pitches.size(); ++k)
                sane = sane && c.pitches[k] > c.rootPitch && c.pitches[k] >= 40 && c.pitches[k] <= 92;
        }
    check (sane, "all voicings: bass = root, 3+ notes, upper notes above the bass in range");

    // Voice leading: close-voiced 7ths move little between chords.
    const auto p = generate (roots ({ 50, 55, 48, 57 }), cMaj, 3, { Voicing::close, true });
    int maxJump = 0;
    for (size_t i = 1; i < p.chords.size(); ++i)
    {
        const auto& a = p.chords[i - 1].pitches;
        const auto& b = p.chords[i].pitches;
        for (size_t k = 1; k < b.size(); ++k)
        {
            int best = 99;
            for (size_t j = 1; j < a.size(); ++j)
                best = std::min (best, std::abs (b[k] - a[j]));
            maxJump = std::max (maxJump, best);
        }
    }
    check (maxJump <= 3, "ii-V-I-vi close voicing: every voice moves <= 3 semitones (max " + std::to_string (maxJump) + ")");

    // No bass option: the root is in the upper voicing.
    const auto nb = generate (roots ({ 48 }), cMaj, 0, { Voicing::close, false });
    check (nb.notes.size() == 3, "no-bass triad has 3 notes");
    check (generate ({}, cMaj, 4).notes.empty(), "no roots, no chords");
}

static void detectionTests()
{
    std::printf ("Scale detection\n");
    auto top = detectScales (roots ({ 48, 53, 55, 48 }));
    check (! top.empty() && top[0].fitsAll && top[0].key.name() == "C Major (Ionian)", "C F G C -> " + (top.empty() ? "" : top[0].key.name()));
    top = detectScales (roots ({ 45, 50, 52, 45 }));
    check (! top.empty() && top[0].key.tonic == 9, "A D E A -> " + (top.empty() ? "" : top[0].key.name()));
    top = detectScales (roots ({ 45, 41, 48, 43 })); // A F C G
    check (! top.empty() && (top[0].key.name() == "A Natural Minor (Aeolian)" || top[0].key.name() == "C Major (Ionian)"),
           "A F C G -> " + (top.empty() ? "" : top[0].key.name()));
    int fits = 0;
    for (const auto& m : detectScales (roots ({ 45, 41, 48, 43 }), 200))
        fits += m.fitsAll ? 1 : 0;
    check (fits >= 10, "A F C G fits " + std::to_string (fits) + " scales");
    top = detectScales (roots ({ 45, 50, 52, 44, 45 })); // A D E G# A
    check (! top.empty() && top[0].key.tonic == 9 && top[0].fitsAll && top[0].key.contains (8),
           "A D E G# A -> " + (top.empty() ? "" : top[0].key.name()));
    top = detectScales (roots ({ 48, 49, 50, 51, 52, 53, 54, 55 }));
    check (! top.empty() && ! top[0].fitsAll && top[0].coverage > 0.5, "chromatic run: nothing fits, best partial match ranked first");
}

static void playerTests()
{
    std::printf ("Pattern player\n");
    std::vector<Note> pat { { 60, 0.0, 1.0, 100 }, { 64, 1.0, 1.0, 90 }, { 67, 3.5, 1.0, 80 } }; // last one crosses the loop end
    PatternPlayer pl;
    std::vector<PlayEvent> ev;
    int ons = 0, offs = 0;
    double t = 0.0;
    const double step = 0.1;
    std::vector<std::pair<double, int>> onTimes;
    while (t < 8.0 - 1e-9)
    {
        ev.clear();
        pl.process (pat, 4.0, true, t, t + step, ev);
        for (auto& e : ev)
        {
            (e.velocity > 0 ? ons : offs)++;
            if (e.velocity > 0)
                onTimes.push_back ({ t + e.beatOffset, e.pitch });
        }
        t += step;
    }
    check (ons == 6, "two loops: 6 note-ons (" + std::to_string (ons) + ")");
    check (offs == 6, "every note is released (" + std::to_string (offs) + " offs, the last note is cut at the loop end)");
    check (onTimes.size() == 6 && std::abs (onTimes[1].first - 1.0) < 1e-6 && std::abs (onTimes[3].first - 4.0) < 1e-6,
           "note-ons on the beat and on the loop restart");

    // Jump into the middle of a note: it is chased.
    pl.reset();
    ev.clear();
    pl.process (pat, 4.0, true, 1.5, 1.6, ev);
    check (ev.size() == 1 && ev[0].pitch == 64 && ev[0].velocity > 0, "starting mid-note chases it");
    ev.clear();
    pl.process (pat, 4.0, false, 1.6, 1.7, ev);
    check (ev.size() == 1 && ev[0].velocity == 0, "stopping releases held notes");
}

static void pianoTests()
{
    std::printf ("Piano\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        PianoSynth p;
        p.prepare (rate);
        std::vector<float> l ((size_t) rate * 3), r ((size_t) rate * 3);
        p.noteOn (48, 100);
        p.noteOn (60, 100);
        p.noteOn (64, 90);
        p.noteOn (67, 90);
        p.render (l.data(), r.data(), (int) rate);
        p.noteOff (48); p.noteOff (60); p.noteOff (64); p.noteOff (67);
        p.render (l.data() + (size_t) rate, r.data() + (size_t) rate, (int) rate * 2);
        double peak = 0.0, early = 0.0, late = 0.0;
        bool finite = true;
        for (size_t i = 0; i < l.size(); ++i)
        {
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            peak = std::max (peak, (double) std::abs (l[i]));
            if (i < (size_t) (rate * 0.3)) early += l[i] * l[i];
            if (i > (size_t) (rate * 2.0)) late += l[i] * l[i];
        }
        check (finite && peak > 0.05 && peak < 0.95,
               std::to_string ((int) rate) + " Hz: C major chord peaks at " + std::to_string (peak));
        check (late < early * 1e-3, std::to_string ((int) rate) + " Hz: dampers stop the notes after release");
        check (p.activeVoices() == 0, "voices retire after decaying");
    }
    PianoSynth p;
    p.prepare (44100.0);
    for (int i = 0; i < 100; ++i)
        p.noteOn (30 + i % 60, 100);
    check (p.activeVoices() == PianoSynth::maxVoices, "voice stealing caps polyphony");
}

static void perChordStyleTests()
{
    std::printf ("Per-chord styles\n");
    const Key cMaj = key (0, "Major (Ionian)");
    auto r = roots ({ 57, 53, 48, 55 }); // A F C G
    check (names (generate (r, cMaj, 0)) == "Am  F  C  G", "all triads: " + names (generate (r, cMaj, 0)));
    r[1].style = 5; // Ninths on the F only
    r[3].style = 3; // Sevenths on the G only
    const auto p = generate (r, cMaj, 0);
    check (names (p) == "Am  Fmaj9  C  G7", "F has its own style, G its own, the rest follow the pattern: " + names (p));
    check (p.chords[1].style == 5 && p.chords[0].style == 0, "chord events record the style used");
}

static void harmonizerTests()
{
    std::printf ("Harmonizer\n");
    const Key cMaj = key (0, "Major (Ionian)");
    const auto r = roots ({ 57, 53, 48, 55 });
    const auto prog = generate (r, cMaj, 3);
    const auto hc = harmonyChords (r, prog.notes);
    check (hc.size() == 4 && hc[0].pcs.size() == 4, "harmony view: 4 chords, Am7 has 4 pitch classes");
    for (int style = 0; style < (int) melodyStyleNames().size(); ++style)
    {
        const auto m = counterMelody (hc, cMaj, style, 1);
        bool inKey = ! m.empty(), inRange = true, strongOnChord = true, ordered = true;
        int maxLeap = 0;
        for (size_t i = 0; i < m.size(); ++i)
        {
            inKey = inKey && cMaj.contains (m[i].pitch);
            inRange = inRange && m[i].pitch >= 67 && m[i].pitch <= 88;
            if (i > 0)
            {
                maxLeap = std::max (maxLeap, std::abs (m[i].pitch - m[i - 1].pitch));
                ordered = ordered && m[i].start >= m[i - 1].start - 1e-9 && m[i - 1].end() <= m[i].start + 1e-9;
            }
            if (std::fmod (m[i].start, 1.0) < 1e-9 && m[i].velocity == 100)
            {
                const auto& c = hc[std::min<size_t> (3, (size_t) (m[i].start / 4.0))];
                strongOnChord = strongOnChord && std::find (c.pcs.begin(), c.pcs.end(), pitchClass (m[i].pitch)) != c.pcs.end();
            }
        }
        check (inKey && inRange && strongOnChord && ordered && maxLeap <= 12,
               melodyStyleNames()[(size_t) style] + ": " + std::to_string (m.size()) + " notes, in key and range, chord tones on strong beats, one line, max leap " + std::to_string (maxLeap));
    }
    const auto m1 = counterMelody (hc, cMaj, 0, 1), m2 = counterMelody (hc, cMaj, 0, 2);
    check (! (m1 == m2), "a new seed gives a different idea");
    std::string line;
    for (size_t i = 0; i < std::min<size_t> (10, m1.size()); ++i)
        line += midiNoteName (m1[i].pitch) + " ";
    std::printf ("    hook: %s...\n", line.c_str());

    for (int style = 0; style < (int) counterChordStyleNames().size(); ++style)
    {
        const auto c = counterChords (hc, cMaj, style, 1, m1);
        bool ok = ! c.empty();
        for (const auto& n : c)
            ok = ok && n.pitch >= 55 && n.pitch <= 96 && n.length > 0.0 && cMaj.contains (n.pitch);
        check (ok, counterChordStyleNames()[(size_t) style] + ": " + std::to_string (c.size()) + " notes, in key and register");
    }
    const auto thirds = counterChords (hc, cMaj, 3, 1, m1);
    check (thirds.size() == m1.size(), "3rds: one harmony note per melody note");
}

static void songTests()
{
    std::printf ("Song parts and related keys\n");
    const Key cMaj = key (0, "Major (Ionian)");
    const auto secs = songSections (roots ({ 57, 53, 48, 55 }), cMaj);
    check (secs.size() == 6, std::to_string (secs.size()) + " song parts");
    for (const auto& s : secs)
        std::printf ("    %-11s %-38s %s\n", s.name.c_str(), generate (s.roots, s.key, 0).summary().c_str(), s.description.c_str());
    check (generate (secs[1].roots, secs[1].key, 0).summary() == "C  G  Am  F", "chorus starts on the tonic: " + generate (secs[1].roots, secs[1].key, 0).summary());
    check (generate (secs[2].roots, secs[2].key, 0).summary() == "Dm  Em  F  G", "pre-chorus ends on V");
    check (generate (secs[3].roots, secs[3].key, 0).summary() == "Ab  Bb  F  G", "bridge borrows bVI and bVII");
    check (secs[4].roots.size() == 2 && secs[4].roots[0].length == 8.0, "intro: two long chords");
    check (generate (secs[5].roots, secs[5].key, 0).summary() == "C  G  F  C", "outro ends IV - I");
    bool bass = true;
    for (size_t i = 1; i < secs.size(); ++i)
        for (const auto& n : secs[i].roots)
            bass = bass && n.pitch >= 38 && n.pitch <= 52;
    check (bass, "section roots sit in the bass register");

    const auto bridged = songSections (roots ({ 57, 53, 48, 55 }), cMaj, Key { 7, findScale ("Major (Ionian)") });
    const auto& b = bridged[3];
    check (b.key.tonic == 7 && generate (b.roots, b.key, 0).summary() == "Em  C  D  G", "bridge in G (dominant key): " + generate (b.roots, b.key, 0).summary() + " - " + b.description);

    const auto rel = relatedKeys (cMaj);
    std::string names;
    for (const auto& k : rel)
        names += shortKeyName (k.key) + " ";
    check (names == "Am G Em F Dm Cm D Bb ", "C major's related keys: " + names);
    check (rel[1].sharedNotes == 6 && rel[0].sharedNotes == 7, "G shares 6 notes with C, Am all 7");
    std::string piv;
    for (const auto& c : rel[1].pivotChords)
        piv += c + " ";
    check (piv == "C Em G Am ", "pivot chords C -> G: " + piv);
    check (relatedKeys (key (9, "Natural Minor (Aeolian)"))[0].key.tonic == 0, "A minor's relative is C major");
    check (circlePosition (7) == 1 && circlePosition (5) == 11, "circle positions");
}

int main()
{
    perChordStyleTests();
    harmonizerTests();
    songTests();
    scaleLibraryTests();
    namingTests();
    diatonicTests();
    styleTests();
    detectionTests();
    playerTests();
    pianoTests();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
