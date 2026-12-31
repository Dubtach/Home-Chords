# Home-Chords

A MIDI chord generator / songwriting plugin — part of the Dubtach "Home"
series alongside Home-Disto and Home-Sidechain.

Pick a Key and Scale, and the 7 diatonic chords are laid out on your
computer keyboard (**A S D F G H J**, **1-7** or the **numpad**), your
mouse, or an external MIDI keyboard's white keys. Play live, or drag the
chord cards onto the timeline to build a progression, with rhythm,
arpeggiator and bass settings (all chords or just the selected ones), borrowed chords, 27 presets, and MIDI export.

> **This is still a work in progress**, built incrementally and tested
> through real CI feedback plus a local compile-and-test review pass. See
> [`STATUS.md`](STATUS.md) for exactly what's built, what's a deliberate
> scope simplification, what's untouched, and — importantly — which parts
> of the latest pass carry more risk than others and deserve extra
> listening before you trust them.

## Quick start

```bash
git submodule add https://github.com/juce-framework/JUCE.git JUCE   # if not already present
git -C JUCE checkout develop

cmake -B Builds -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build Builds
```

Run the Standalone build first — it's the fastest way to hear it without
a DAW. Select **C Major**, click into the plugin window, and press `A`.

## Install (release builds)

Every tagged release (`v1.0.0`, ...) on GitHub has:

- **`Home-Chords-<version>-Windows-Setup.exe`**: the installer. Choose the **VST3 plugin**, the **Standalone app**, or both. The VST3 goes to `C:\Program Files\Common Files\VST3`, so every DAW finds it; the Standalone goes to `C:\Program Files\Dubtach\Home-Chords` with a Start-menu entry (and an optional desktop shortcut). Uninstall from Windows *Apps*.
- **`Home-Chords-<version>-Windows.zip`**: the raw build output, for manual installs.

The installer script is `packaging/installer.iss` (Inno Setup 6.3+); CI builds it. The icons are in `packaging/` (`icon.svg` is the source, a piano keyboard with a lit chord in the plugin colours; `logo.svg` is the Home series logo; `icon.ico` and the PNGs are generated from `icon.svg`, and `ICON_BIG`/`ICON_SMALL` in `CMakeLists.txt` use them for the Standalone app).

## Layout

```
.github/workflows/       CI: build_and_test.yml (Windows,
                          ctest, pluginval), adapted from Home-Disto's.
source/
  PluginProcessor.*      Audio processor: parameters, the keyboard
                          engine, the sequencer, the preview synth.
  Groove/                 The groove rewriter (pure functions).
  Drums/                  Drum synth, 16 patterns, metronome + drum engine.
  PluginEditor.*          The UI: chord row, transport, timeline,
                          selected-event toolbar, footer.
  MusicTheory/
    Scale.h/Chord.h        Zero-JUCE-dependency real-time-safe core:
                          scale tables, chord stacking, naming.
    MusicTheoryEngine.h     The juce::String-bearing display layer.
    Voicing.h               Shared note-placement/voice-leading math,
                          used by both live play and the sequencer.
    Presets.h               The 5 named scale-aware progression presets.
    ColorChords.h/.cpp      Borrowed/colour chord sets by key mode.
    Suggestions.h/.cpp      Functional-harmony "what next" suggestions.
  Midi/
    ChordKeyboardEngine.h   Live play: keyboard/mouse/MIDI -> real,
                          stuck-note-safe MIDI, with Auto Inversion.
    MidiExport.h/.cpp       Offline render of the timeline to a .mid file.
    NoteLedger.h            Shared per-note reference counting, so live
                          play and the sequencer can't step on each
                          other's notes.
  Progression/
    ChordEvent.h / ProgressionModel.h   The timeline's data model
                          (position, length, quality, rhythm, arp, bass).
    ProgressionActions.h    juce::UndoableAction wrappers for undo/redo.
  Timeline/
    SequencePlayer.h        The audio-thread sequencer: Play/Stop/Loop,
                          rhythm/arpeggio scheduling.
    TimelineComponent.h      The timeline UI: drag, resize, select.
    TimelineLayout.h         Gap-free layout rules (pack, reorder, insert, resize).
  Shared/
    HomeSeriesUI.h           The shared Home-series look (colours,
                          card/well painters, controls, ChordCard).
    MidiDragTile.h           "DRAG MIDI" tile for dragging out a .mid.
tests/                    Catch2 unit tests.
```

## Controls

- **Key / Scale** — steppers in the header; **Export** and **DRAG MIDI** sit beside them.
  Every selector is a stepper: click `<` / `>` to step, click the name for the list.
- **Play chords** — **A S D F G H J**, **1-7**, the **numpad 1-7** (which
  keys are active is the KEYBOARD_MODE parameter, default both), the mouse, or an external **MIDI
  keyboard**: the white keys C D E F G A B play chords 1-7 in any octave.
- **Right-click a chord card** — Quality, Extension, and **Borrowed chord**
  (bIII, iv, bVI, bVII, V/V ... for the key). The card changes to that
  chord; "Reset to diatonic" undoes it. Overridden cards show a dot.
- **Drag a chord card onto the timeline** — where you let go decides what
  happens. Drop on the **middle** of a chord to **replace** it (it keeps its
  length and playback style; a REPLACE tag shows). Drop near a chord's **edge**,
  or in the empty space after the last chord, to **insert** it there (an INSERT
  ghost opens a slot and the later chords make room). Hold **Shift** to always
  insert. Double-click a card to append it.
- **Timeline** — a gap-free track: chords sit back to back from the start,
  never overlap, and the loop always spans exactly the chords (so deleting
  or adding never needs a manual loop fix). Click a block to select;
  shift/ctrl/cmd-click to add to the selection; drag on empty space to
  rubber-band select; drag blocks sideways to reorder (a block lands in the gap its *left edge*
  is nearest, so even a long chord reaches the start with no extra travel), the right edge to
  resize (later chords shift along); drag blocks out of the strip and
  release to delete (the gap closes); right-click for Delete / Duplicate /
  Copy / Paste.
- **Rhythm / Bass / Arp / Rate / Gate** (the row under the timeline) — they
  apply to the **selected chords**, or to **every chord when nothing is
  selected** (the label on the left says which; the boxes show "Mixed" when
  the chords differ). Arp direction, rate and gate only appear while the
  scope uses the Arpeggio rhythm. New chords pick up the last global choice.
- **Play / Restart / Loop / Tempo** — centred in the footer; the tempo box is
  typeable (double-click) and draggable.
  **Host sync** follows the host's transport and position instead.
- **Groove** — style row, between the arpeggio controls and the preset box. Pick
  a groove, press the wand: the timeline is rewritten (chopped, repeated, with
  rests and different bass / arp per slice). Ctrl+Z undoes it. ▾ = amount
  (Subtle / Medium / Wild), "only selected chords", "New variation".
- **Metronome** — the metronome icon inside the tempo box (▾): sound, volume,
  count-in. **Drum loop** — the DRUMS box in the footer: on/off, pattern, and ▾
  for kit / swing / volume / fill / MIDI out. Both play with the timeline.
- **Time signature** — the metronome chip in the timeline's top-right corner.
  **Grid snap** — right-click the timeline > Grid snap (faint lines show the
  current grid on the ruler).
- **Voicing group (footer)** — Spread (Close/Open/Wide/Piano), Bass note and
  Smooth voicing sit together, since all three shape how a chord is voiced.
  (Bass follows the same selection-or-all rule as Rhythm.)
- **Presets** — 27 progressions in Pop, Jazz, Chill, Minor and Basics,
  filtered to the ones that suit the current scale.
- **Export / DRAG MIDI** (header) — save the timeline as a .mid, or drag it into a DAW track.
- **Hints** — dashed outlines mark likely next chords; "NEXT" is the top
  pick, hover for the reason. On by default; the "Next-Chord Hints" parameter
  turns them off.
- **Humanize / Velocity / Tempo / Preview / Octave / Smooth voicing** — footer.
- **Shortcuts**: Space play/stop, Home restart, L loop,
  Ctrl/Cmd+Z undo, +Shift+Z or Y redo (there are no undo buttons), +A select
  all, +C/X/V copy/cut/paste, +D duplicate, Delete remove, Left/Right move
  the selection one place, Up/Down octave, Esc deselect.

Full detail, architectural reasoning, and an honest list of what isn't
built yet (or is a deliberate simplification): [`STATUS.md`](STATUS.md).

## v8 notes
Shift+click a chord card to add it to the timeline. In the timeline: Shift+click toggles selection, Shift+drag duplicates, double-click removes a chord. Dragging a card onto a chord's middle replaces it (shown in red); near an edge it inserts.

## v11
- Same note in neighbouring chords is played as separate notes
- Arpeggio options live under a ▾ panel
- Groove applies automatically; wand = New variation
- Oct, Spread, Vel, Hum, Var are per chord (selection) or global (no selection); grooves set them per slice
- Eye button: chord names ⇄ notes view
- No host sync button: host BPM is detected once at open, your changes are remembered
- Better drum / metronome sounds

## v12
- Play button exactly centred; record button (Space stops) captures chords you play onto the timeline
- Groove wand now always makes a new variation, also on Medium
- Save preset lives in the dice ▾ menu
- Click the ruler to set where playing starts (Home resets)

## v13
- Rest blocks (button or right-click) for real silence
- Layer lane: a second voice above the chords, own options and New variation
- Notes view on by default; Presets and Groove boxes same size

## v13b
- Layer button under the rest button; layer notes use the drum lane
- Grooves / variations / presets use real rests
- Ruler click sets a remembered start marker (Ctrl+Space = from the top)

### v15
Layer = melody generator (Octave, Busy, Repeat, Leaps, Length, Velocity, New variation). Chord blocks shorter; Layer lane same height as the drum lane.

## Licence

Home-Chords is free software under the **GNU Affero General Public License v3** (`LICENSE`). It is built with JUCE under its AGPLv3 option; see `THIRD_PARTY_NOTICES.md`. Releases are Windows-only (VST3 + Standalone).
