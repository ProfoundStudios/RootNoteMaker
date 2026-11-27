# RootNoteMaker

A VST3 instrument for FL Studio (and other hosts) that turns the **root notes**
you enter into **chord progressions**, following real music theory, with a
built-in piano so you hear the result straight away.

![RootNoteMaker](docs/screenshot.png)

## How to use it in FL Studio

1. Add **RootNoteMaker** to the Channel rack (it is an instrument).
2. Click root notes into the bottom grid (**ROOT NOTES**). The grid follows FL
   Studio's tempo and time signature; pick **Bars** (1 to 16) and the **Grid**
   (1/1, 1/2, 1/4 or 1/8 notes).
   *Or* draw the roots in this channel's piano roll in FL Studio, press
   **Capture MIDI** and play the song: the notes land on the grid as roots.
3. Chords appear on the top grid (**CHORDS**) as you go, with their names above.
   The scale is detected from your roots; **Scales your roots fit** lists every
   scale and mode that contains them (best match first). Click one to use it, or
   pick any scale from the **Scale** menu.
4. Pick a **chord style**. Each style shows the chords it would give for your
   roots, from simple to complex.
5. Edit the chords if you like: drag notes to move them, drag the right edge to
   change length, **shift-drag** to move a whole chord, right-click to delete.
   The chord names update as you edit. **Undo** / **Redo** (Ctrl+Z / Ctrl+Y).
6. Drag **Drag chords** (or **Drag roots** / **Drag both**) into FL Studio's
   piano roll or playlist, then load any instrument or preset on it.
   **Save MIDI...** saves a .mid file instead.

### Give one chord its own style

Click a chord name above the chord grid. The menu lists what every style would
play on that root (for example `F`, `Fadd9`, `Fmaj9(#11)`, `Faug`); pick one and
only that chord changes. *Follow the pattern's style* puts it back. Chords with
their own style are outlined. If you have edited the chords by hand, only that
chord's notes are replaced.

### Harmonizer (counter melodies and counter chords)

The **Harmonizer** tab writes parts over your progression, in its key:

* **Counter melody**: *Hook* (a repeated catchy motif), *Long tones* (a pad
  line), *Arpeggio* (8ths) or *Call & response* (answers in the second half of
  each bar). Chord tones land on strong beats, passing and neighbour scale tones
  fill the weak ones, the line moves against the bass and resolves home at the
  end.
* **Counter chords**: *High pad* (upper-structure voicings above the chords),
  *Offbeat stabs*, *Arpeggio* (16ths) or *3rds under the melody* (the classic
  doubled harmony line).

**New idea** gives another take. Both parts follow chord changes until you edit
them by hand. See and edit them with the **Counter melody** / **Counter
chords** buttons above the top grid; drag each out as its own MIDI clip.

![Harmonizer](docs/harmonizer.png)

### Song parts (intro, verse, pre-chorus, chorus, bridge, outro)

The **Song parts** tab turns your progression into a set of song sections:

| Part | How it is built |
| --- | --- |
| Verse | Your progression |
| Chorus | Re-ordered to start on the tonic (or a classic I-V-vi-IV / VI-III-VII-i shape) |
| Pre-chorus | ii-iii-IV-V (minor: iv-VI-VII-V with a major V), ending on the dominant |
| Bridge | Borrowed bVI-bVII-IV-V for contrast, or a visit to a sister key that returns on the home V |
| Intro | The first two chorus chords, held twice as long |
| Outro | The chorus with a IV-I ending |

Each part shows its chords in the current style. **Drag** a part straight into
FL Studio, or **Load into grid** (double-click) to edit, harmonize and hear it;
Undo goes back. Parts stay built from your original verse; *Use grid as the
verse* starts again from the grid.

**Re-using your MIDI**: drop a `.mid` file anywhere on the plugin (or *Load MIDI
file...*). The lowest note at each moment becomes a root, and if the file has
chords they are kept as the chord lane, so you can harmonize it or build song
parts from it right away. *Capture MIDI* still records from FL Studio's piano
roll.

![Song parts](docs/song-parts.png)

### Circle of fifths (sister keys)

The **Circle of 5ths** tab shows your key, its closely related keys (bright:
relative, IV and V and their relatives) and the parallel and two-step keys
(dim). Click a key to hear it and see how many notes it shares with yours and
which chords the two keys share (pivot chords for a smooth change). **Use for
the bridge** makes the Bridge song part move there; **Switch to this key**
changes the whole pattern's key.

![Circle of fifths](docs/circle-of-fifths.png)

When FL Studio plays, the pattern loops in sync with the song. With FL stopped,
**Play** (or the space bar) previews it at the project tempo. Click a chord name
to hear that chord; click the keyboard on the left to hear a note.

**MIDI out** also sends the pattern out of the plugin, so another channel can
play it live (route it in FL Studio's MIDI settings for the plugin).

### Plugin size and piano-roll zoom

- **Size** (top right) scales the whole plugin from 75% to 200%. You can also
  drag the bottom-right corner to make the window bigger.
- Each piano roll has its own **Zoom - / +** buttons. Zooming in makes the keys
  taller so notes are easier to hit. **Ctrl + mouse wheel** zooms the grid under
  the mouse, and the plain mouse wheel scrolls up and down.
- The size, scale, zoom and scroll position are remembered when you close and
  reopen the plugin window, and saved with your FL Studio project.

![Zoomed piano rolls](docs/zoom.png)

### Chord styles (simple to complex)

| Style | What you get |
| --- | --- |
| Triads | Major, minor and diminished triads from the scale |
| Suspended | Sus2 / sus4 colours, resolving to a triad at the end |
| Pop add9 | Triads with an added 9th, voice-led |
| Sevenths | maj7, m7, 7, m7b5 |
| Cinematic | Wide open add9 / sus2 voicings, Lydian #11 colour where the scale has it |
| Ninths | maj9, m9, 9 |
| Neo-soul | m9 / m11, maj9(#11), 13 and 9sus4 dominants, spread voicings |
| Elevenths | m11, 9sus4, maj9(#11) |
| Thirteenths | maj13, m13, 13 |
| Jazz (secondary dominants) | A dominant 7 on every root that resolves up a 4th or down a half step |
| Dark (diminished & augmented) | Leading-tone dim7s, augmented 7#5 dominants, m(maj7) tonic, half-diminished ii |
| Altered jazz | 7(#9), 7(b9,b13), 13(b9), m11, maj9(#11) |

**Voicing** (Close, Drop 2, Open, Spread, or each style's default) and **Root in
bass** change how the chords are laid out. Voices move as little as possible
from one chord to the next.

### Theory

* **71 scales and modes**: all modes of major, harmonic minor, melodic minor,
  harmonic major and double harmonic; major/minor and Japanese pentatonics;
  blues; bebop; whole tone, diminished (both), augmented, tritone; hexatonics;
  and exotic scales (Neapolitan, Hungarian, Persian, Enigmatic, Flamenco,
  Algerian and more). Built from standard theory, not copied from any product.
* **Chords from the scale**: stacked thirds on 7-note scales, the nearest chord
  tones on other scales. Avoid notes are left out (a natural 11 over a major
  3rd, b9 and b13 except on dominants).
* **Roots outside the scale** (borrowed chords such as bVII or bVI) get the
  chord quality that shares the most notes with the scale.
* **Scale detection** scores every scale on every tonic by how much of your
  roots it contains, how strongly the roots point at its tonic (first note,
  duration, tonic triad), and how common the scale is.

## Building

Requires CMake 3.22+ and a C++17 compiler (Visual Studio 2022 on Windows, Xcode
on macOS). JUCE 8 is downloaded automatically, or pass `-DJUCE_DIR=/path/to/JUCE`.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target RootNoteMaker_VST3
```

The plugin ends up in `build/RootNoteMaker_artefacts/Release/VST3/RootNoteMaker.vst3`.
Copy it to `C:\Program Files\Common Files\VST3` (Windows), then in FL Studio open
*Options > Manage plugins* and click *Find plugins*.

On Windows the C++ runtime is linked statically, so the plugin does not need the
Visual C++ Redistributable.

`.github/workflows/build.yml` builds and tests on every push. Run it by hand
(*Actions > Build > Run workflow*) with a version such as `v0.1.0` to publish
a Release with the Windows zip and the test results.

### Tests

* `RootNoteMakerCoreTests`: scale library, chord naming, diatonic and borrowed
  chords, every style, per-chord styles, voice leading, scale detection, the
  harmonizer, song parts, related keys, the looping sequencer, and the piano
  at 44.1, 48 and 96 kHz.
* `RootNoteMakerWorkflowTest`: runs the plugin in-process; clicks roots into the
  grid, checks detection and chords, switches style and scale, edits a chord
  note with the mouse, undo/redo, plays in sync with a host transport, captures
  roots from MIDI, exports MIDI, and saves/reloads; then per-chord styles,
  harmonizer parts, song parts and sister-key bridges, MIDI file import, and
  the circle of fifths.
* `RootNoteMakerHostTest`: loads the built `.vst3` like a DAW (scan as an
  instrument, parameters, editor, MIDI input, loading a project and playing it,
  save and reload).

## Licence

RootNoteMaker is built on JUCE 8, which is available under AGPLv3 or a
commercial JUCE licence (free "Starter" tier for small revenue). Choose one
before distributing the plugin.
