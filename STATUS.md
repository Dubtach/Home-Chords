# Home-Chords — Status

This document is the honest account of what's actually built, what's
scaffolded but inert, and what hasn't been started, per the original
spec's own rule: *"do not claim something works unless it has actually
been implemented and tested."* Read **Testing performed** before trusting
anything else here — it explains exactly what "tested" does and doesn't
mean, and which parts of this pass are higher-risk than others.

## v20 — Smooth voicing v2 (global, visible, overridable)

- The **Smooth** button now picks the **bass note (Root/3rd/5th/7th) and octave (-1/0/+1)** for every chord you have not set by hand. Chords it changed get a `*` after the name.
- Footer Bass row is Root / 3rd / 5th / 7th (no Auto/Inv button). The 7th is greyed out on chords without a 7th. What Smooth chose shows in **amber**; clicking a bass note or octave arrow makes the chord yours (the other value Smooth chose is kept).
- The Smooth button turns **amber** when Smooth is on and some chord is modified (by hand or by a groove). **Right-click** it: Smooth on / Re-smooth everything / Plain voicing (Smooth off).
- Smooth off: Smooth's own picks disappear; hand-set chords stay. Grooves are unchanged; groove-written chords count as modified. Live keyboard: nearest inversion plus a gentle octave move only when the chord would land far from the last one.
- Preset "Adapt" = the preset's own chord lengths only.
- Verified: 135 unit tests, scripted GUI run (ALL GUI CHECKS PASSED, footer screenshots). **Not verified**: by ear, in a real DAW, MSVC build, the right-click menu, live-keyboard octave behaviour.

## v20 — The timeline follows Key and Scale

- Changing the **Key** transposes every timeline chord by the same interval (qualities, lengths, voicing untouched).
- Changing the **Scale** moves each chord to the same degree of the new scale (Major -> Natural Minor: I IV V vi -> i iv v VI), taking that degree's quality unless you changed the quality yourself. Between scales with a different number of degrees (e.g. Major -> Pentatonic) chords are matched by their distance from the key note; colour/borrowed chords keep their distance and quality. Rests are untouched.
- One undo step ("Change key / scale"; undo restores the chords, not the Key/Scale setting). Loading a saved project does not re-map its chords.
- Verified: unit tests (key shift, wrap, major->minor, kept hand-made quality, colour chords, rests, custom bass) and the scripted GUI run (key stepper moves the real chords and back). Not verified by ear / in a DAW; chords of other scale pairs were only checked in the unit tests.

## v20 — fixes: Popular presets, stable Smooth register, Settings panel

- **Popular presets** could not be picked (their menu IDs were caught by the My-presets branch first): fixed.
- **Smooth voicing octave jumps**: Smooth now works inside one fixed home register. Chords still follow the last chord, but are also pulled back to the same anchor and the octave only moves as a last resort (muddy below E2-ish / too high). Tested over the whole preset library (<= 2% shifted). Live keyboard no longer moves the octave at all (root stays inside the fixed octave above the anchor; only the inversion adapts).
- **Settings panel**: Reset all = fresh start (confirm box, timeline cleared - Undo brings it back - and EVERY parameter to default, incl. key, scale, tempo, grooves, drums, melody, sounds). MIDI channel is a drop-down; the Melody channel drop-down only shows while "Melody on its own MIDI channel" is on. The Presets block is gone from the panel (the two options stay in the Presets menu).
- Verified: 137 tests; GUI run (reset-all check, settings panel screenshot). Not heard; not in a DAW; Windows CI error fixed (Reset-all confirm box now built with the version-independent AlertWindow); the confirm dialog and the Popular pick through a real menu click were not driven by the GUI script.

## v20 — Smooth never changes octave; dragged chords keep their live notes; smarter bass/inversion

- **Smooth voicing never moves a chord to another octave** (0 of the preset library over 6 keys, tested). It only chooses the bass note / inversion.
- **Better smoothing**: the inversion is chosen so every voice travels the least from the previous chord, the bass line takes the smallest steps, and the chord stays in one home register. Tested: over all presets in 6 keys, Smooth moves the chords and the bass less than plain voicing.
- **Dragging a chord from a card into the timeline keeps the notes you heard**: the card's last live root octave and bass note are copied onto the chord (it then counts as hand-set, so Smooth leaves it alone; Re-smooth everything brings it back to Smooth). Chords never played live behave as before. Verified in the GUI script (live notes == timeline notes for 8 plays, Smooth on and off).
- Not listened to; not in a DAW.

## v20 — One octave window (C3-B3): Smooth voicing, live keyboard and timeline play the same notes

- **Home window**: every chord lives in C3..B3 (MIDI 48..59). The key no longer changes the register.
  - Smooth off: root position, the root inside the window, the other notes stacked above it.
  - Smooth on: each chord tone is folded into the window once, so a chord ALWAYS has the same notes whatever is played before it (no more "V sounds different after ii or vii"). Example, C major: C E G / D F A / C F A / D G B / C E A; G7 = D F G B. Never changes octave; bass tone is simply the lowest note.
  - The `*` marks chords whose bass is not the root. Hand-set bass/octave (amber) still works: the chosen bass goes lowest and the rest stack above it.
- Live keyboard, timeline, presets, drag from a card, notes view and MIDI export all use this one rule, so a dragged-in chord has the notes you heard (the earlier copy-the-voicing trick is gone; it isn't needed).
- **Settings > General > HOME OCT** (C1..C6, default **C4**, i.e. window C4..B4): moves the whole window; the footer Octave control still moves it by octaves from there.
- Verified: 139 unit tests (new: exact notes of the C-major chords, same notes after ii/vii, window limits, octave shift), GUI run incl. HOME OCT C3->C4 moves live notes by 12. Not listened to; not in a DAW; Windows only through your CI.

## v20 — Default octave C4, more famous presets, Reset all without a question

- Default octave is now **C4** (window C4..B4); C3 sounded too deep. Still changeable in Settings (HOME OCT, C1..C6).
- **Presets**: ~115 now. New songs/progressions: Knockin' on Heaven's Door, Hotel California, House of the Rising Sun, Hallelujah, Imagine, Riptide, Viva la Vida, Louie Louie (now with its minor v), Fly Me to the Moon, The Girl from Ipanema, Blue Bossa, All of Me (standard). **Every preset now has a note in brackets**: famous songs that use it (Let It Be, Despacito, La Bamba, Stand By Me, Pachelbel's Canon, Zombie, All Along the Watchtower, Sweet Home Alabama, Wild Thing, Hit the Road Jack, Creep, Johnny B. Goode ...) or a short description of how it feels. Song matches are from common chord charts; please tell me any you hear differently.
- **Reset all** has no confirmation box any more: it resets straight away (timeline undoable).
- Verified: 140 unit tests, GUI run. Not listened to; not in a DAW; Windows only through your CI.

## v20 — Smooth off: roots climb from the key note

- Without Smooth, the chord roots now climb from the key note (the key note sits in the home window, the other roots above it), so scale degrees 6 and 7 go UP to the next octave instead of dropping back into C4-B4. Same on the live keyboard, in the timeline, in the notes view and in the MIDI export. Smooth on is unchanged (every chord folded into the window).
- Verified: 141 unit tests (roots strictly ascending in G, Smooth on still inside the window) and the GUI run (live keyboard in G major, degrees 1-7 strictly ascending). Not listened to; not in a DAW.

## What this pass covers

Three passes so far:
1. **Phase 1**: Key/Scale-driven algorithmic diatonic chords, A–J
   keyboard → real MIDI, a preview synth, a resizable UI, stuck-note-safe
   note handling. Confirmed working against a real screenshot (E Major,
   every one of the 7 chords correct).
2. **Voice-leading pass**: Auto Inversion (centroid-based voice-leading),
   per-slot quality/extension override (right-click a card), loudness
   compensation across chord sizes.
3. **This pass**: a reported octave bug found and fixed; the progression
   timeline (drag/resize/move/delete/duplicate, Play/Stop/Loop, its own
   internal transport); a rhythm engine (8 patterns); an arpeggiator (4
   modes); a bass system (4 modes + custom); 5 scale-aware presets;
   undo/redo for every timeline edit; numeric-key chord triggering with a
   Letters/Numbers/Both setting; a plugin-wide sharp/flat spelling
   preference; external MIDI keyboard input (white keys = scale degrees
   1–7).

This third pass is, by a wide margin, the largest and riskiest single
pass of the project. Said plainly: **this is the first time in this
project I'm shipping something I have real, specific reservations
about** — not from carelessness, but because sample-accurate sequencing
is genuinely hard to get right without a compiler, and this pass had to
build it anyway. The reservations are named specifically throughout this
document, in "Known scope limits" and "Testing performed," rather than
hidden behind a blanket disclaimer.

## The octave bug — found, fixed, verified

You reported: chords felt like they dropped an octave partway through
the row ("123 then 4567"). Confirmed exactly: the old placement logic
snapped each chord's root to *its own* nearest octave independently, so
in C Major, G/A/B's nearest-reference octave landed a full step below
C/D/E/F's, even though musically they're the *next* notes up the scale.

**Fixed** by placing every slot's root by its actual semitone distance
*above* a single shared anchor (slot 0's root — the scale tonic, which an
override never changes) rather than each slot snapping independently.
Verified in Python against both the original bug (reproduced exactly: C
D E F at MIDI 60/62/64/65, then G A B dropping to 55/57/59) and the fix
(C through B ascending smoothly, 60 through 71, checked in multiple
keys including enharmonically awkward ones like B major). See
`MusicTheory/Voicing.h`'s `placeRootAscending`, and
`VoicingAndPresetsTests.cpp` for the regression test encoding this exact
case so it can't silently come back.

## Built and working — Phase 1

- **Key**: all 12 chromatic roots. **Scale**: all 12 scales/modes from
  the spec (Major, Natural/Harmonic/Melodic Minor, the 5 other church
  modes, Major/Minor Pentatonic, Blues).
- **Algorithmic diatonic chord generation**: chords are derived from
  Key+Scale by actually stacking scale tones, not a lookup table.
  Verified against the spec's C Major/G Major/A Minor test vectors,
  including natural minor's v being genuinely minor, not forced major.
- **Enharmonic spelling**: flat-preferring keys (F, Bb, Eb, Ab, Db) spell
  with flats; everything else with sharps; modes follow their parent
  major's bias. (This pass adds a user override on top — see below.)
- **A–J keyboard → real MIDI**: real-time safe, edge-triggered from an
  atomic mask, per-note reference counting so two chords sharing a MIDI
  note can't cause a premature or duplicate Note Off.
- **Internal preview synth**: one clean voice (not the full 8-instrument
  picker from spec section 26), audible with nothing downstream.
- **Mouse click on a chord card** plays/stops the chord through the same
  path as the keyboard.
- **Visual feedback**: chord cards highlight/fade on press/release, a
  MIDI-out activity lamp. Colour follows chord quality.
- **Resizable editor** with proportional (not fixed-canvas) layout.
- **State persistence** via the standard APVTS XML pattern.
- **Stuck-note handling**: reference-counted note-offs, plus the editor
  releases every held slot on focus loss or close. The one gap: a host
  hard-killing the process mid-chord has no `MidiBuffer` available in
  `releaseResources()` for a final Note Off — a limitation shared by
  essentially every JUCE MIDI-generating plugin.

## Built and working — voice-leading pass

- **Auto Inversion**, on by default: a newly-pressed chord is re-voiced
  into whichever inversion's centroid lands closest to the last chord
  actually played, bounded so it never shifts a whole chord by an extra
  octave (can't wander into an extreme register over a long sequence).
  Not the full Auto Voicing engine from spec section 13 (no Open/Wide/
  Piano/Simple modes, no register controls).
- **Per-slot quality/extension override**: right-click (ctrl-click on
  macOS) a chord card to open a popup. Pick a quality (Major/Minor/
  Diminished/Augmented/Sus2/Sus4) and/or an extension (6/7/Maj7/Add9);
  the root never changes. An overridden card shows a small dot. Backed
  by 14 real APVTS parameters (`SLOT0_QUALITY` … `SLOT6_EXTENSION`), so
  overrides get host automation and state save/restore for free.
- **Consistent loudness across chord sizes**: velocity scaled by roughly
  `sqrt(3 / toneCount)` so a 4-note chord doesn't ring louder than a
  3-note one. Applies to the real MIDI sent out, not just the preview.

**Architecture carried forward from that pass**: the override system's
14 parameter IDs are built by two static helpers
(`PluginProcessor::qualityParamId`/`extensionParamId`) used both when
declaring the parameters and when caching raw pointers to them at
construction — one source of truth, so the two can't drift apart, and
`processBlock` never has to build a parameter-ID string (which would
allocate) just to read one of these every block. The edit popup is a
`juce::CallOutBox` holding `homeUI::ChordEditPanel`
(`Shared/ChordEditPanel.h`).

**A naming caveat carried forward**: `Extension::Sixth` (+9 semitones) is
used both for a plain 6th chord and, combined with Diminished quality,
for what's really a fully-diminished 7th — but it always displays as
"6" (e.g. "Cdim6"), never "dim7". Every quality+extension combination
follows a simple, consistent `root + quality suffix + extension suffix`
rule rather than full jazz-notation correctness (e.g. Diminished+
MajorSeventh has no single standard symbol and just gets the mechanical
concatenation). The actual notes are always correct; only the label can
look non-idiomatic on a few unusual combinations. See
`extensionSuffix`/`extensionLabel` in `MusicTheory/Scale.h`.

## Built and working — this pass

- **Progression timeline** (spec sections 8–11): drag a block to move
  it, drag its right edge to resize it, click to select, Delete/
  Duplicate buttons, snapped to a quarter-beat grid. Loop region with
  draggable start/end markers. Play/Stop/Restart transport, driven by
  **this plugin's own internal clock** (a Tempo knob, 20–300 BPM) — see
  "Known scope limits" for why this isn't synced to host transport.
  `Timeline/TimelineComponent` (UI) + `Timeline/SequencePlayer` (the
  audio-thread engine that actually triggers notes).
- **ADD mode** *(removed in v3 — chords are now dragged from the cards
  onto the timeline; see the v3 section)*.
- **Rhythm engine** (spec section 21), all 8 patterns: Sustained, Whole,
  Half, Quarter, Eighth, Sixteenth, Strum, Arpeggio. Stored per event but
  set globally since v3 (the "All chords" row).
- **Arpeggiator** (spec section 22): Up, Down, Up/Down, Random, with a
  selectable rate (1/4 to 1/32) — one of the rhythm patterns above,
  sharing its scheduling.
- **Bass system** (spec section 23): Root, Third, Fifth (both map onto
  existing chord inversions), Inversion (root position — the sequencer
  doesn't auto-invert between events, see below), Custom (an explicit
  slash-bass pitch class placed below the chord).
- **Presets** (spec section 19), the 5 named there (I-V-vi-IV, vi-IV-I-V,
  I-IV-V-I, I-iii-vi-IV, vi-V-IV-V), scale-aware — verified in C Major
  and D Major that the actual chords differ correctly, not transposed
  note names. Applying a preset clears and rebuilds the timeline as one
  grouped undo step.
- **Undo/redo** (spec section 32) for every timeline edit — add, remove,
  move, resize, rhythm/bass/arp changes, preset application — via
  `juce::UndoManager` and three `juce::UndoableAction` subclasses
  (`Progression/ProgressionActions.h`) wrapping the existing, already-
  tested `ProgressionModel` rather than rewriting its internals. A
  dedicated UndoManager, deliberately not shared with APVTS parameter
  changes — see "Key architectural decisions."
- **Numeric key input**: the number row (1–7, not the numpad) triggers
  the same 7 slots as A–J. A new setting (Letters / Numbers / Both,
  default Both) controls which are active.
- **Note spelling preference**: Auto (the existing per-key convention) /
  Sharps / Flats, plugin-wide. Applies to the chord row and the override
  popup's title; see "Known scope limits" for where it doesn't yet reach.
- **External MIDI keyboard input**: white keys, by pitch class
  (C,D,E,F,G,A,B → slots 1–7 by ordinal position, not absolute pitch),
  trigger the same slots as the computer keyboard — so "C major's white
  keys" always means "degrees 1–7 of whatever Key/Scale is selected,"
  matching how chord-pad controllers conventionally work. Black keys are
  ignored. Reuses the Velocity knob rather than real MIDI velocity — a
  deliberate simplification, see below.
- **Settings popup**: the header's small button opens a popup for the
  two preferences above (keyboard mode, note spelling).

## Known scope limits (deliberate, not oversights)

*(Older limits that the v2 pass below removed — host sync, sequenced
voice-leading, timeline spelling, editable quality/extension, snap grid,
MIDI export, colour chords, suggestions, humanize, voicing styles — have
been deleted from this list. What remains:)*

- **Rhythm/arpeggio pulses are block-quantized, not sample-accurate** —
  a deliberate trade-off. An event's *start and end* are placed at the
  exact interpolated sample within whichever block they fall in (so
  nothing drifts or gets stuck), but a repeating pulse *within* an event
  (a Quarter-note retrigger, an arp step) is only checked once per block
  and fires at that block's first sample if due. A few milliseconds of
  jitter at most, inaudible at typical block sizes — but a real,
  conscious simplification, made because precise event start/end (where
  a mistake means an actual stuck note) mattered far more than
  microsecond-precise internal subdivision in the single riskiest piece
  of this pass.
- **Loop wrap can drop up to one block's worth of time** (a few ms) right
  at the loop boundary rather than precisely splitting a block across the
  seam. Inaudible at normal block sizes; a named simplification.
- **External MIDI keyboard velocity is ignored** in favour of the
  Velocity knob, for consistency with computer-keyboard input (which has
  no real velocity) and to avoid threading a second, per-source velocity
  through `ChordKeyboardEngine`.
- **Sections** (spec section 30) are not implemented.
- **No "Simple" voicing mode** — voicing styles are Close / Open / Wide /
  Piano.
- **MIDI export is rendered, not copied**: the file is produced by running
  the real SequencePlayer offline (48 kHz, 512-sample blocks, 960 PPQ), so
  it matches playback, including humanize and voice-leading, but humanize
  jitter in the file is one deterministic take, not "live" randomness.

## Key architectural decisions (this pass)

- **`NoteLedger`** (`Midi/NoteLedger.h`): a single per-MIDI-note reference
  count, shared by `ChordKeyboardEngine` (live play) and `SequencePlayer`
  (the sequencer). This is what lets live and sequenced notes overlap on
  the same pitch without one cutting the other off early or double-
  releasing — the same reference-counting discipline Phase 1 established
  for overlapping live chords, now extended to a second, independent
  note source.
- **Undo is deliberately its own `UndoManager`**, separate from APVTS's.
  Sharing one would have made every parameter change — including every
  tick of a knob drag — a separate undo step, flooding the stack with
  noise unrelated to timeline editing. Key/Scale/Octave/Velocity/etc.
  have no undo in this plugin (the host's own automation covers them,
  same as Phase 1); only timeline edits go through `undoManager`.
- **Drag gestures produce exactly one undo step**, not one per
  `mouseDrag` callback: `TimelineComponent` applies move/resize live
  (bypassing undo, for responsive visual feedback), then on `mouseUp`
  reverts to the pre-drag state and re-applies the final result through
  a single `UpdateChordAction`. See the comment in
  `TimelineComponent::mouseUp` — getting this backwards (reading the
  "before" state *after* the live preview already changed it) would
  silently make undo a no-op, so the order matters.
- **White-key MIDI mapping uses ordinal position, not absolute pitch**:
  `whiteKeySlotForPitchClass` maps C/D/E/F/G/A/B to slots 1–7 by which
  white key it is, not by transposing — so playing "C major shape" on an
  external keyboard always triggers scale degrees I–VII of whatever Key/
  Scale is currently selected, matching the request and how chord-pad
  controllers conventionally work.
- **Three new `std::atomic` control fields on `SequencePlayer`** (playing,
  tempo, loop range, position) exist because this is a real thread-safety
  requirement: set from the message thread (UI), read every block from
  the audio thread inside `advanceAndRender`. Caught and fixed during
  development, before reaching you as a bug.
- **`ChordEvent` grew rhythm/arp/bass fields directly** rather than a
  separate properties object, since every property is 1:1 with a
  specific timeline event and the existing serialization already handles
  adding fields cleanly.
- **API verification this pass**: `juce::UndoManager`/`UndoableAction`
  (`perform`/`undo`/`redo`/`canUndo`/`canRedo`/`beginNewTransaction`),
  `juce::ComboBox`'s `getSelectedItemIndex`/`setSelectedItemIndex` (and
  its default-notification behaviour, which mattered for avoiding a
  spurious update loop when syncing the selected-event toolbar),
  `juce::Button::setButtonText`/`getButtonText` as base-class methods,
  and `juce::CallOutBox::launchAsynchronously`'s exact signature were all
  checked against current docs.juce.com/master before use. This continues
  the practice the voice-leading pass adopted after the
  `Font::getStringWidth` mistake in Phase 1 (see the CI run log below).

## Review & fix pass (Run 4)

A compiler-and-test-driven review of the third pass, done against real JUCE
(both the 8.0.8 tag and current `develop`), with every source file
syntax-checked under clang and the unit tests built and run (also under
ASan + UBSan). What it found and fixed:

**CI break (Run 4 failure)**
- `TimelineComponent.h` used `timeline::SequencePlayer` without including
  `SequencePlayer.h`. The ~20 other errors in the log (`setWantsKeyboardFocus`,
  `repaint`, `getWidth`, ...) were all cascades of that one missing type.
- `paint()` called `removeFromBottom` on a `const` rectangle and called
  `drawCardText` without its `homeUI::` prefix.

**Real bugs found by review / the new tests**
- *Undo*: nothing called `beginNewTransaction()`, so `juce::UndoManager`
  merged every timeline edit into a single undo step. Every user gesture now
  starts its own transaction (a preset is still one step, deliberately).
- *Selection*: "nothing selected" was `juce::Uuid()`, which is a fresh random
  id, not null -- so clicking empty timeline space never hid the toolbar. Now
  `juce::Uuid::null()`. A selection deleted by undo/restore is cleared too.
- *Data race*: the audio thread iterated the progression while the UI edited
  it. `ProgressionModel` now has a spin lock (mutators take it; the sequencer
  *try*-locks and skips a block rather than waiting) and a revision counter.
- *State*: `getStateInformation` appended a new `PROGRESSION` child each save
  without removing the one a previous load left behind, so load -> save ->
  load restored the oldest progression. Undo history is also cleared on load.
- *Stuck/silent notes*: the shared `NoteLedger` was never reset in
  `prepareToPlay`/`releaseResources`, so stale counts could suppress later
  Note Ons. A chord held with the mouse stayed on if the editor closed.
- *Preview synth*: a host block larger than the prepared size produced
  silence; it now renders in chunks.
- *Loop timing*: a block crossing the loop end discarded its remainder, so
  every pass ran up to one block long (measured 256-3000 samples). Blocks now
  split at the loop end and carry on from the loop start; the period is exact
  for any block size. Rhythm/arp pulses now land on their exact sample (they
  used to be block-quantised) and can't fire at/after their event's end.

**Test-only fixes**: the F-major test asked for sharps while expecting flats;
the multi-action undo test relied on the (buggy) lack of transactions.

**New tests (51 total, was 38)**: `SequencePlayerTests.cpp` (exact start/end
samples at six block sizes, exact loop period at five, no stuck notes on
wrap/delete/shrunk loop, arpeggio order, release-only-own-notes), plus
revision/copy/round-trip tests for the model and a transaction-grouping test.

**Still not covered by any automated test**: the editor wiring and the
mouse-driven timeline gestures (they need a real UI), `Arpeggio`'s `arpGate`
field (stored and saved but not yet applied -- each step is held until the
next), and the Windows/macOS-specific CI steps (pluginval, packaging).

## v2 pass — features added

Added on top of the passing CI build:

- **Host-transport sync** (`Host sync` checkbox, `SYNC_HOST`): when on,
  the sequencer follows the host's play state and PPQ position
  (`SequencePlayer::syncToHost`); the internal Play/Restart/Loop/Tempo are
  disabled. Turning it off stops the sequencer and releases notes.
- **MIDI export and drag-out**: `Midi/MidiExport.*` renders the timeline to
  a format-1 `.mid`. *Export* opens an async file chooser; the *DRAG MIDI*
  tile writes a temp file and starts an external drag.
- **Borrowed / colour chords** (`MusicTheory/ColorChords.*`, `Colour`
  button): 9 chords for major-sounding keys (bIII, iv, bVI, bVII, bII, V/V,
  V/vi, V/ii, I7) and 7 for minor-sounding ones; flat-labelled chords are
  spelled with flats. Adds to the timeline as their own events.
- **Chord suggestions** (`MusicTheory/Suggestions.*`, `Hints` toggle):
  after the last chord, up to 3 likely next chords get a dashed outline,
  the top one a "NEXT" tag, and a tooltip with the reason.
- **Humanize**: timing (0–30 ms) and velocity (0–30 %) knobs; deterministic
  RNG, applied in the sequencer and in exports.
- **Voicing styles** (Close/Open/Wide/Piano) and **sequenced voice-leading**
  (Bass=Inversion events auto-invert between consecutive timeline chords).
- **Snap grid** (1/16, 1/8, 1/4, 1/2, Bar), **timeline spelling** that
  follows the sharps/flats preference, **editable quality/extension** on
  placed events, and a per-event **arp gate**.
- Fixes made along the way: see the first pass notes (TimelineComponent
  compile errors, model locking, undo transactions, etc.).

### v2 testing

- 76 Catch2 cases / 20,389 assertions pass (built locally with g++ against
  JUCE modules); new suites cover voice-leading, colour chords,
  suggestions and export (including auto-inversion).
- All sources compile with `clang -fsyntax-only` against JUCE develop with
  no warnings, and a link-level symbol check found no undefined project
  symbols.
- **Not run here**: the GUI itself. The editor wiring, drag-out, file
  chooser, host sync against a real host, and tooltip/hint visuals are
  compile-checked only. Click through them and check the CI run.

## v3 pass — redesign and new interaction model

Requested after trying v2; all of it is in this build.

- **Add mode removed.** Chords reach the timeline by **dragging a chord
  card onto it** (drop position snapped, never overlapping another chord;
  a ghost block previews the landing spot) or by double-clicking a card
  or choosing "Add to timeline" from its menu.
- **Right-click a chord card** now holds everything per-chord: Quality,
  Extension, **Borrowed chord** (replaces the old Colour button — the card
  itself becomes the borrowed chord, root and all) and Reset. A borrowed
  chord persists per slot (`SLOT<n>_COLOUR` parameters), is played from the
  audio thread through a real-time-safe lookup
  (`colorChordShape`), and carries the card's roman numeral (bVII, V/V...).
  The timeline's Quality/Extension toolbar is gone.
- **Global Rhythm / Bass / Arp mode / Arp rate / Gate** (new APVTS params
  `RHYTHM`, `BASS_MODE`, `ARP_MODE`, `ARP_RATE`, `GATE`). Changing one
  stamps it on every chord of the timeline as one undo step; new chords
  pick up the current values. Per-event fields still exist underneath, so
  the sequencer and MIDI export are unchanged. Sessions saved before v3
  adopt the first chord's style as the global one. "Custom" bass needs a
  pitch, so the global Bass list is Root / Third / Fifth / Inversion.
- **Timeline** rewritten and made short (about 85 px at the default
  size): multi-select (shift/ctrl/cmd-click, rubber band, Ctrl/Cmd+A),
  move/resize all selected, **drag out of the strip to delete**, copy /
  cut / paste / duplicate / nudge, right-click menu, bar ruler following
  the time signature, pixel scale frozen during drags, and a loop end that
  grows to cover new chords.
- **27 presets** in Pop, Jazz, Chill, Minor and Basics (jazz/chill ones
  carry 7th / maj7 / add9 extensions; the 12-bar blues uses dominant 7ths),
  shown only when they suit the current scale. A longer preset stretches the
  loop so nothing is cut off.
- **Compact UI**: 820 × 346 default (min 780 × 322, resizable), one-line
  brand, smaller combo/button text, tools row, global playback row,
  five-knob footer. Press **?** for the shortcut sheet.
- **Input**: numpad 1-7 now plays chords (in the Numbers modes); Ctrl/Cmd/
  Alt combos never sound chords; shortcuts for undo/redo, play/stop,
  restart, loop, select all, copy/cut/paste, duplicate, delete, nudge,
  octave. The **MIDI keyboard white keys C D E F G A B = chords 1-7** (any
  octave) mapping was already in v2 and is unchanged.

### v3 testing

- 83 Catch2 cases / 35,033 assertions pass. New: preset library (valid in
  every key/scale where offered, grouped, side filtering, jazz extensions),
  real-time colour-chord lookup equals the display palette, global
  playback settings, `findFreeStart`.
- **A scripted GUI test** (built here against JUCE develop, run under
  Xvfb, screenshots reviewed) drives the real editor: card drops (incl.
  onto an occupied spot), borrowed chords and overrides, global style +
  undo, rubber-band select, Ctrl+A, nudge, duplicate, drag-out delete,
  Ctrl+Z / Delete via the keyboard, preset stretching the loop, and a
  resize.
- **Still not exercised here**: real OS drag-and-drop (the drop is invoked
  directly), popup menus on screen, the DRAG MIDI external drag, file
  chooser, host sync, and running inside an actual DAW. Check these in the
  Standalone build and in your host.

## v4 pass — smarter timeline and controls

- **Magnetic timeline.** Chords always sit back to back from beat 0:
  no overlap, no gaps. Dropping a card inserts it (later chords make room);
  dragging sideways reorders; the right edge resizes and pushes later chords;
  deleting (key, menu or dragging out) closes the gap. The loop always spans
  exactly the chords (0 .. end of last chord) and follows every edit, undo
  and preset, so the manual loop markers were removed. All of it lives in
  `Progression/TimelineLayout.h` (pure functions, unit-tested); every gesture
  is one `SetEventsAction` undo step; drags are previewed without touching
  the model. Old sessions are packed on load.
- **Playback controls scoped to the selection.** Rhythm / Bass / Arp mode /
  Rate / Gate change the selected chords, or all chords when none is
  selected. The boxes show the scope's common value ("Mixed" otherwise); the
  Arp mode / rate / gate boxes are shown only when the scope contains an
  Arpeggio rhythm. These boxes are no longer parameter attachments, so a
  selection-only change doesn't touch the parameters.
- **UI:** Undo/Redo buttons removed (shortcuts remain); footer knobs
  redrawn as compact dials with caption and value beside them; arrow keys
  move the selection one place.
- 91 Catch2 cases pass (new: layout, undo action, playback fields). The
  scripted Xvfb GUI test was rewritten for the new behaviour (drops, mid
  insert, delete + loop refit, reorder, resize, drag-out delete,
  selection-scoped style, hide/show of arp boxes, shortcuts, presets).
- Windows CI: switched to MSVC `cl` (the runner's LLVM 20 is too old for
  VS 18's STL) and fixed lambda-capture / shadowing issues MSVC reported.
- **Still not exercised here:** real OS drag-and-drop, on-screen popup
  menus, DRAG MIDI external drag, host sync, a real DAW, MSVC build.

## v5 pass — layout tidy

- Time signature moved into a metronome chip in the timeline's top-right
  corner (the ruler leaves that corner clear). Grid snap moved to the
  timeline's right-click menu. The hidden combo boxes still own the
  TIME_SIG / SNAP parameters through their attachments.
- Ruler: bold bar numbers, beat ticks with beat numbers when there is room,
  faint snap-grid lines, bar lines through the grid.
- Default window height raised to 402 (min 362) so the timeline blocks are
  tall enough; footer is 74 px with Spread / Bass / Smooth voicing grouped.
- Hints toggle moved to the settings panel.

## v6 pass — steppers, click-free audio, drag previews

- **Steppers.** Every selector (Key, Scale, Spread, Bass, Rhythm, Arp mode /
  rate, Gate) is a `homeUI::StepperBox`: a real ComboBox drawn as `< value >`.
  Arrows step (wrapping); clicking the value opens the list; mouse wheel still
  works. Attachments and onChange are unchanged.
- **Audio clicks (PreviewSynth).** Causes found: (1) a note retriggered while
  still sounding/releasing restarted its phase at zero (waveform jump) --
  restarts on restart, fast chords and fast arps; (2) when all voices were busy
  a voice was cut off instantly; (3) note events were applied at the start of
  the block, not at their sample position; (4) the mix could hard-clip and the
  preview volume stepped. Fixes: same-note retrigger keeps the voice and phase
  (envelope attacks from its current level, velocity glides); stolen voices
  fade out in a "ghost" over 128 samples; events are applied sample-accurately
  (render up to each event); tanh soft clip; smoothed volume; 32 voices;
  release 0.45 s. New `[clicks]` Catch2 tests measure the largest
  sample-to-sample step (they fail against the old phase-reset behaviour).
- **Timeline previews.** Dragging blocks: the others close up around an open
  dashed slot (the landing place) and the dragged blocks float under the
  pointer (red + faded when outside = will delete). Card drops show the real
  chord (not a default C) in a dashed ghost slot.
- **Removed:** the "..." settings popup and the "?" shortcut popup (and
  their files). KEYBOARD_MODE, NOTE_SPELLING and Next-Chord Hints remain as
  host-automatable parameters with their defaults (letters+numbers, auto,
  hints on) -- there is no longer a UI for them.
- **Moved:** Export and DRAG MIDI to the header beside Key/Scale; Presets
  to the right end of the tools row.

## v7 pass — drag and drop

- **Reorder by left edge.** The dragged block lands in the gap its left edge is
  nearest (`slotForLeftEdge`), not where the pointer is, so a long chord needs
  no extra travel to reach the start; the floating block keeps the grab point
  under the pointer.
- **Card drops: replace or insert.** `dropTargetAt`: the middle half of a chord
  replaces it (keeps id, position, length and playback style; takes the new
  chord's degree/root/quality/extension); the outer quarters insert before /
  after it; past the last chord appends; Shift forces insert. Previews: REPLACE
  tag on the target, or a dashed INSERT ghost with the later chords moved.
- Bug found by the GUI test while building this: `commit()` skipped edits that
  left the layout unchanged, which silently ignored a replace; it now also
  compares chord identity.
- Arp rate stepper was too narrow (58 px: the value was clipped to nothing
  between the arrows); widened to 104 px with "Rate 1/8" style labels.
- 100 Catch2 cases pass; scripted GUI test covers replace, insert, append,
  left-edge reorder and the arp rate.

## v9 pass — unified layout

A restyle plus a few new features. Chord cards, timeline blocks and every v1-v8
behaviour are unchanged.

- **Window is wider and shorter**: default 880 x 392 (min 820 x 348); the
  transport row is gone from under the timeline.
- **Boxes with flat controls**: header (Key | Scale, Export | Drag MIDI), style
  row (scope + Rhythm + arp steppers, preset | save | dice), footer (Voicing,
  tempo + transport, Output, Feel). One border/gradient, one label style, one
  text style, gray stepper arrows, accent only on active states.
- **Footer**: Voicing box = octave stepper + 4 spread glyph buttons, Bass
  segments + Smooth wave toggle. Centre = typeable **tempo box** (drag, wheel,
  double-click to type, Shift = fine) + back to start + big play/stop + loop +
  host sync. Output (Velocity, Preview) and Feel (Humanize, Vel Var) dials.
- **Key list shows each key's signature** (for the current scale/mode).
- **Rhythm**: Sustained | Arpeggio | Strum segments; a small arrow after them opens
  all eight rhythms and shows the name when one of the other five is active.
- **Timeline**: bolder ruler, loop-range line, empty-timeline hint, "drop a
  chord here" spot after the last chord, time-signature chip with a menu, new
  right-click chord menu (Duplicate, Delete, Copy, Replace with..., Length,
  Playback style, Grid snap, Paste, Select all, Clear timeline).
- **New features (not just restyle)**: preset stepper (arrows step through the
  presets for the key/scale; edited-dot), **save as your own preset** (stored
  in the user app-data folder, `Dubtach/Home-Chords/Presets/*.hcpreset`,
  transposed to the current key when loaded), **dice** (random preset for the
  key/scale; the arrow picks which kind), Length and Replace in the right-click
  menu, tempo typing.
- **Follow-up**: rhythm segments are Sustained | Strum | Arpeggio only (the other five rhythms are no longer offered in the UI or the right-click menu; chords that already use them keep them); footer group titles removed (footer 74 px, window 880 x 392, min 820 x 348); spread glyphs redrawn as note dashes; Smooth is an icon-only toggle; a clear (bin) button under the time-signature chip clears the timeline (undoable).
- **Not extended**: time signature still offers 4/4, 3/4, 6/8 only.
- Testing: 100 Catch2 cases pass; the scripted GUI test (Xvfb) covers the new
  steppers, segments, spread glyphs, tempo drag/typing, preset step/dice/save/
  reload, Length and Replace. Not tested in real hosts: OS drag and drop, DAW
  sync, MSVC build, audio by ear.

## v10 pass — groove, metronome, drum loop, compact footer

New features (all built; see "Not verified" below):

- **Groove** (style row: `‹ name ›`, wand, ▾). Nine grooves — Lazy Lo-fi, Bossa
  Sway, Pop Pump, Piano Ballad, House Offbeat, Trap Chop, Funk Skank, Reggae
  Skank, Slow Rise. The wand *rewrites the timeline*: each chord is cut into
  slices following the groove (same chord repeated with its own length, rhythm,
  arp, bass note and velocity; some slices are rests, i.e. disabled events). It
  is one undo step (Ctrl+Z). Amount (▾ panel): Subtle (few slices change),
  Medium (the groove as written), Wild (plus random extra bass swaps / arps /
  softer hits). "New variation" re-rolls with a new seed (deterministic per
  seed). Applying again to an untouched grooved timeline starts from the chords
  as they were before, so chops never stack. "Only selected chords" limits it to
  the selection. Code: `Groove/GrooveEngine.*`.
- **Metronome** (icon + ▾ inside the tempo box). Sounds: Click, Wood block,
  Cowbell, Beep, Hi-hat; volume; count-in Off / 1 bar / 2 bars; louder first
  beat; sounds only while the timeline plays (and during the count-in). Plays
  through the preview output.
- **Drum loop** (footer DRUMS box). 16 built-in patterns (Hip-hop: Boom Bap,
  Lo-fi, Trap, Half-time; Dance: 4-on-the-floor, Deep House, Breakbeat, DnB;
  Pop/Rock: Pop, Rock, Ballad, Disco; Latin/World: Bossa, Reggaeton, Afrobeat,
  Reggae), 5 kits (Dusty, 808, Acoustic, Electro, Brush), swing, volume, fill on
  every 4th bar, optional MIDI out (GM drum notes, channel 10). The hits are
  drawn in a lane under the chords. Drums are synthesised (no samples), locked
  to the timeline playhead (loops/host sync included) and play through the
  preview output, with a soft limiter on the combined mix.
- **Footer**: Output + Feel merged into one compact 2×2 dial box (Vel / Hum /
  Prev / Var); the voicing box is unchanged; the transport stays centred.

Deliberate limits (honest list):

- Drums and metronome are **not** part of the MIDI export / Drag MIDI file
  (only the chords are). The optional channel-10 MIDI send is live only.
- The count-in hands over to the timeline at a block boundary (up to one audio
  block of lateness, ~10 ms), not sample-exact.
- Patterns are 16 steps; a 3-beat bar (3/4, 6/8) plays the first 12 steps.
- The metronome clicks once per beat (no subdivision option yet).
- The groove "chop" slices are separate chord events on the timeline, so a
  groove on a long progression produces many small blocks.
- Rest slices are disabled events (they are silent in playback and export).

Tests: `tests/GrooveAndDrumsTests.cpp` (groove length/order/determinism/rests/
selection, pattern tables, block-size independence of the drum render, metronome
accent, MIDI-out channel 10) plus new scripted-GUI checks (groove stepper, wand,
undo, no-stacking, selection scope, drums toggle/pattern, audible drums and
metronome, count-in length, the three option panels).

Not verified: listening by ear (the sounds were checked by level/timing, not
judged musically), a real DAW host, OS drag-and-drop, the MSVC/Windows build.

## Testing performed

**Read this before trusting anything new in this pass.** (This section is the
original third-pass account, written without a compiler; the "Review & fix
pass" above supersedes its risk claims for `SequencePlayer`, which now has
real tests.) Same sandbox
limits as every prior pass — no compiler, nothing here has been built —
but this pass additionally has a real *risk gradient* worth being
explicit about, because not all of the new code is equally trustworthy:

**Lower risk — independently verified, same discipline as the Phase 1
music-theory engine:**
- The octave-bug fix (`placeRootAscending`) — reproduced the bug and
  verified the fix in Python (see above).
- `Voicing.h`'s functions (`anchorMidiNote`, `placeRootAscending`,
  `voiceShape`, `compensateVelocityForToneCount`, `chooseInversionNearest`)
  — real unit tests (`VoicingAndPresetsTests.cpp`), including specific
  dominant-7th/m7/minor-major-7th voicings and triad/7th-chord
  inversions, cross-checked in Python first.
- Presets — unit tested; scale-awareness confirmed in two different keys.
- `ProgressionModel`/`ChordEvent` extensions and the three undo actions
  — real unit tests (`ProgressionActionsTests.cpp`), including that
  `UpdateChordAction` restores the *exact* pre-change state (quality,
  position, and length together) on undo.
- Every include was traced by hand against each file's own include chain
  (not "compiles somewhere in the project"), the same process that caught
  two real bugs in the voice-leading pass. This pass added explicit
  `<cmath>` to `PluginEditor.cpp` and `<functional>` to
  `ChordEditPanel.h` after finding they relied on one-level transitive
  includes rather than stating their own dependencies directly.

**Higher risk — reasoned through carefully, but genuinely not testable
without a compiler and a running transport:**
- **`SequencePlayer`** — no automated tests at all. Its correctness
  depends on floating-point beat/sample arithmetic, several interacting
  state machines (per-event runtime, loop wrapping, rhythm pulsing, arp
  stepping), and timing behaviour that's awkward to unit-test
  meaningfully without simulating a sequence of real `processBlock`
  calls. This is the single piece of this pass to listen to most
  carefully: specifically test a Strum event, an Arpeggio event, and a
  loop that wraps mid-event, and listen for anything that doesn't stop
  cleanly.
- **The whole `PluginEditor` wiring for this pass** (transport buttons,
  selected-event toolbar, settings popup, preset application) — correct
  by my own code-tracing, never run.
- **`TimelineComponent`'s mouse-drag-to-undo logic** — reasoned through
  carefully (see "Key architectural decisions") but not tested against an
  actual mouse.

Given that risk gradient, if the next build throws errors, I'd bet on
`SequencePlayer.cpp` or the `PluginEditor`/`TimelineComponent` wiring
before the music-theory or undo-action layers.

### Real CI run log

- **Run 1 (Windows, clang-cl)**: got past MSVC toolchain setup, JUCE
  configure, `juceaide` build, and CPM fetching Catch2@3.7.1. Failed at
  `tests/CMakeLists.txt:63-64`: `include(Catch)` couldn't find
  `Catch.cmake`, so `catch_discover_tests` was an unknown command.
  **Root cause**: CPM fetches Catch2 from source rather than via
  `find_package`, and only `find_package` wires up `CMAKE_MODULE_PATH`
  automatically — confirmed against Catch2's own docs and a CPM.cmake
  GitHub issue hitting this exact error with this exact setup. **Fixed**:
  added `list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")`
  right after the `CPMAddPackage` call.
- **Run 2 (Windows, clang-cl)**: configure succeeded; compilation reached
  `PluginProcessor.cpp`/`PluginEditor.cpp` and failed on both with the
  same 4 errors, all in `Shared/HomeSeriesUI.h`: `no member named
  'getStringWidth' in 'juce::Font'`. **Root cause**: this project builds
  against JUCE's `develop` branch, where `Font::getStringWidth()` has
  been removed outright (not deprecated) — confirmed against JUCE's own
  `BREAKING_CHANGES.md` and the current docs.juce.com reference. Worth
  noting: this exact line used to call `GlyphArrangement::getStringWidthInt()`,
  which an earlier pass changed to `Font::getStringWidth()` in the name
  of using a "more certain" API — that change was wrong; the compiler is
  the actual ground truth, not a guess about API stability. **Fixed**:
  switched all 4 call sites to `juce::TextLayout::getStringWidth (font,
  text)`, the replacement JUCE's own breaking-changes doc names
  explicitly, which also returns `float` directly.
- **Run 3 (Windows, clang-cl)**: confirmed the Run 2 fix held —
  `PluginProcessor.cpp`/`PluginEditor.cpp` no longer showed the
  `getStringWidth` errors. New failure: `Chord.cpp:80`, `use of
  undeclared identifier 'noteName'`. **Root cause**: a genuine missing
  include — `chordToneNames()`'s implementation in `Chord.cpp` calls
  `noteName()`, declared in `Scale.h`, but `Chord.cpp` only included
  `Chord.h` (which doesn't itself include `Scale.h`). It worked when
  called from `MusicTheoryEngine.cpp` only because that file happens to
  include both headers. **Fixed**: added `#include "Scale.h"` to
  `Chord.cpp` directly. This run also confirmed `ChordEvent.cpp` and
  `ProgressionModel.cpp` compile cleanly. **Additional hardening** done
  at the same time (requested explicitly: "fix all other bugs"): traced
  every non-trivial symbol in every `.cpp` file against that file's own
  include chain, the same class of check that would have caught both
  bugs above; found and closed two places relying on `std::move` being
  transitively available via `<vector>`/`<algorithm>` rather than
  `<utility>` directly (`MusicTheoryEngine.cpp`, `ProgressionModel.cpp`)
  — both had already compiled fine, so this was hardening, not an active
  fix. Also read JUCE's full `BREAKING_CHANGES.md` (6.1.0 through 8.0.13)
  end to end and checked every other non-trivial JUCE API used in the
  codebase against it — nothing else matched, and two choices already
  made (the `Attributes`-based parameter constructors, calling
  `setResizable(true, true)` before `setResizeLimits`) turned out to
  already match what current JUCE requires.
- **Run 4 (Windows, clang-cl)**: failed compiling `TimelineComponent.cpp` (missing `SequencePlayer.h` include plus the const/qualification errors) -- fixed in the "Review & fix pass" above. Beyond that, everything described in "this
  pass" above — the octave-bug fix, the timeline, rhythm engine,
  arpeggiator, bass system, presets, undo/redo, numeric/MIDI input, note
  spelling — is new since Run 3 and has not been compiled at all.

**First thing to do with this**: build it, and expect real errors — this
pass is roughly the size of the previous two combined, built without a
compiler throughout. That's not a reason to distrust the design; it's the
reason this document names its risk areas specifically instead of
claiming uniform confidence.

## Build instructions

```bash
# If starting from a fresh checkout without JUCE yet:
git submodule add https://github.com/juce-framework/JUCE.git JUCE
git -C JUCE checkout develop

cmake -B Builds -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build Builds

# Tests (needs network at configure time, to fetch CPM.cmake then Catch2):
ctest --test-dir Builds --verbose --output-on-failure
```

The Standalone build is the fastest way to sanity-check sound and
keyboard/timeline behaviour without a DAW in the loop.

## Suggested next steps

1. Build it, fix compiler errors — expect more than usual this time, see
   above.
2. Run the tests.
3. Listen specifically for: the octave bug being gone (a smooth ascending
   row in several different keys); a Strum and an Arpeggio event playing
   and stopping cleanly; a loop that wraps mid-event leaving nothing
   stuck; Undo/Redo actually restoring state after a drag, a delete, and
   a preset application; numeric keys and MIDI keyboard white keys both
   triggering the right chords.
4. Push to GitHub and check the Actions tab.
5. After that: sections (spec 30), per-source MIDI keyboard velocity, a
   Simple voicing mode, and sample-accurate internal pulses are the
   natural next pieces.

## v8 pass — drag feedback, transport icons, footer
- Card drops now use the same preview as reordering: the card floats under the pointer, the others slide aside around a soft slot. No dashed ghost, no INSERT/REPLACE tags. When a drop would replace a chord, that chord is tinted red.
- Blocks ease smoothly to their new positions (card drops, reorders, deletes, undo).
- Shift+click on a chord card adds it to the timeline (replaces double-click). On the timeline: Shift+click toggles selection, Shift+drag duplicates the selected chords (drag outside to cancel), double-click a chord removes it. Ctrl/Cmd+click still toggles.
- Play/Stop, Back to start, Loop and Host sync are icon buttons centred under the timeline. The chord-style row (scope label, Rhythm, arp controls, Presets) moved up under the chord cards.
- Footer: dark panel, light captions, separate VOICING section (Spread, Bass, Smooth voicing), Octave on the left, five knobs on the right.
- Not exercised in real environments: OS-level drag and drop, DAW host sync, MSVC build, listening tests.

## v11 pass — shared-note fix, arp panel, auto groove, per-chord voicing, notes view, no host sync

Done
- Neighbouring chords that share a note now play it as two separate notes (NoteLedger retrigger: note-off + note-on at the same sample). Unit test added (block sizes 64/512/4096).
- Arpeggio direction / speed / gate moved into a ▾ panel next to the rhythm strip.
- Groove applies as soon as the groove or Amount changes; the wand is now "New variation". One Ctrl+Z returns to the original.
- Octave, Spread (voicing), Velocity, Humanize time and Humanize var are per chord. With chords selected the controls edit the selection; with none selected they stay global. Grooves now write per-slice octave / spread / humanize.
- Eye button beside the clear button switches the timeline between chord names and a mini piano roll (not the drum lane).
- Host sync button and SYNC_HOST parameter removed. Host BPM is read once when the plugin opens; later changes by the user are kept and saved with the session. Footer transport stays centred.
- Drum / metronome synth reworked (kick click + sub body, snare body + filtered noise, 808-style metallic hats, 4-burst clap, etc.). Output stays under the limiter (GUI test peak 0.58).

Checked
- Catch2: 109 test cases pass. Scripted GUI test under Xvfb passes (auto groove, wand variation, undo, eye toggle, per-chord octave + undo, no sync parameter, 3 transport icons). Screenshots 25/26.

Not checked / limits
- Not listened to by ear (drum sound quality only measured by level), no real DAW (host BPM detection untested), no MSVC build.
- Prev and Smooth stay global. With mixed selections a knob shows the first selected chord's value. A per-chord override is cleared only by editing it again.
- Old sessions' SYNC_HOST value is ignored. Drums / metronome are not in the exported MIDI. Count-in is block-accurate.

## v12 pass — centred play, record, Medium groove fix, save under dice ▾, ruler seek

Done
- Footer: the play button sits exactly on the centre line (tempo + restart on its left, loop + record on its right). Voicing box is ~28 px narrower than v11 to make room.
- Record button (red dot, right of loop): plays the metronome (and count-in, if on) and puts every chord you play (keys, MIDI, pad clicks) on the timeline at the nearest beat; each chord lasts until the next one. Space (or the red button / play button) stops. The first chord starts at beat 1; the last is at least 1 beat. The recording replaces the timeline as one undo step; stopping with nothing played leaves the timeline alone. The old timeline is not played while recording.
- Groove Medium: it had no randomness, so "New variation" gave the identical result. Medium now varies with the variation seed (where each chord starts in the pattern, some velocities and bass notes). The first apply (seed 1) is still the groove exactly as written. Unit test added for every groove.
- "Save this progression as a preset…" moved into the dice ▾ menu; the save button is gone.
- Click or drag on the ruler (the bar numbers strip) to move the play position (snapped to a beat). Playing starts from there. Home / the restart button goes back to the start. While stopped a cyan flag + line shows where playing will start.

Checked
- Catch2: 110 test cases pass. GUI test: play centre == window centre, ruler seek = 2.0 beats and plays from there, Home resets, recording 3 chords (4+4+2 beats) with Space, one undo restores, no-op record leaves the timeline, no save button. Screenshots 27-29.

Not checked / limits
- Recording timing is quantised to whole beats and only reads the chord's start (not how long the key was held). It is not played by hand into a real DAW here; no listening test; no MSVC build.
- Ruler seek does not move loop points; when the loop wraps it returns to the loop start, not the clicked place.

## v13 pass — rests, Layer lane, notes view on by default, equal preset boxes

Done
- Presets and Groove boxes are now exactly the same size (both 197 px); the empty save slot is gone.
- Rest blocks: a silent block that takes up time. Add one with the rest button (left of the eye), or right-click > "Insert rest after / at end". Right-click a chord > "Turn into rest" (and "Turn back into chord"). Rests are dim and hatched, can be dragged / resized / deleted like chords, and are saved with the session. Everything (chords, layer, drums keep running) stays gap-free and magnetic.
- Notes view (the eye) is on by default.
- Layer lane under the chords: click "+ LAYER" to turn it on. It plays a second voice above the chords (chord tones just above each chord's top note) and follows chord changes. ▾ opens options (on/off, style: Top note / Arp up / Arp down / Ping-pong / Random / Stabs; speed 1/4, 1/8, 1/16, 1/8T; octave above the chord; gate; density = how many steps play, for gaps; velocity; "New variation"). The wand next to the chip is the Layer's own "New variation". The Layer is generated, not hand-edited. It is skipped over rests and muted chords, is saved in the session, plays on the same MIDI channel as the chords and is included in Export / Drag MIDI (same track).
- Fix found on the way: edits that only changed enabled/rest were ignored by the timeline's commit; now they apply.

Checked
- Catch2: 113 test cases pass (new: layer notes above chord / skip rests / seed + density, layer played in time and balanced for blocks 64/512/4096, rest round-trip). GUI test: rest insert/turn into rest/undo, layer on/off, new variation changes notes, chord edits rebuild the layer, layer notes appear in processBlock output, export has more notes with the layer on, notes view default on. Screenshots 30-32.

Not checked / limits
- Not listened to by ear; no real DAW; no MSVC build. Layer and chords share one MIDI channel (no separate channel yet). Layer is not played while recording. A layer note that would start before the playhead after a seek is not played.

## v13b — Layer button, remembered start marker, rests used by grooves/presets

Done
- The "+ LAYER" strip is gone. A Layer button (stacked-layers icon) sits under rest / eye / trash; when on, a wand (Layer new variation) and ▾ (options) appear to its left. The Layer's notes are drawn in the same lane the drum pattern uses: Layer on = layer notes (even if drums are on), Layer off = drum pattern.
- New icons: "add rest" = dashed empty slot with a plus; Layer = stacked layers.
- Rests are used by: Groove (silent slices are now real rest blocks, not muted chords), new variations and Wild (they add occasional rests), and a new "Rests" preset category (5 presets: stabs, off-beat, breathing, gaps; -1 in a preset = rest).
- Start marker (like Ableton's insert marker): click / drag the ruler to set it; Play always starts from it, also after Stop (stopping returns to the marker). Restart (back to start) and Ctrl+Space clear it; Ctrl+Space also plays from the very beginning. The marker is saved with the session. With no marker, Stop/Play still pauses and resumes where it was, as before.
- Fix: the Windows test project was missing source/Layer/LayerEngine.cpp (CMake list), which stopped the build at link time.

Checked
- Catch2: 115 test cases pass (new: groove rests are real rests, rest presets). GUI test: marker remembered across stop/play, Ctrl+Space, Home reset, Layer button, lane, export.

Limits
- Not listened to by ear; no DAW; no MSVC build here (your CI log is the MSVC check). Dice can pick the new "Rests" presets.

## v15 — melody Layer, shorter chords, everything coordinated

- Chord blocks are shorter (max 86 px = the height they have at the default 880x392 window with a lane showing), so they no longer grow with a big window and do not change size when the Layer/drum lane toggles. The Layer lane is now the same height as the drum lane (24 px) and sits right under the chords.
- Layer is now only a **melody generator** (all arp styles/rates removed). Controls: OCTAVE (register above chords), BUSY (default 30 = sparse), REPEAT (motif return/answer), LEAPS, LENGTH (Short/Mixed/Long), VELOCITY, New variation. Two-bar phrases with a contour, mostly stepwise in the key, chord tones on strong beats and long notes, phrase ends on a long root/third, mixed note lengths, rests, beat/phrase-shaped velocities. Deterministic per seed. Shares the chords' MIDI channel. Not editable in the lane.
- Coordination: the melody follows key, scale, time signature (bar length), chords, rests/muted chords, voicing/octave, grooves (rest slices stay silent) and presets; it regenerates when any of them change. "Rests" presets are now a fraction of the bar (follow the time signature). Dice keeps the current groove (new variation) when the timeline was grooved.
- Tests: 118 Catch2 cases pass, incl. an all-together test (presets x scales x 3/4,4/4,5/4,6/4 x grooves x amounts x Layer). GUI script passes.
- Not done / honest limits: not listened to by ear, no real DAW, no MSVC build here (only your CI log can confirm Windows). Humanize dials (Hum/Var) do not yet apply to the Layer notes.

## v15b
- Chord blocks use the free lane space when no Layer/drum lane is on (max 110 px = the default-window look); with a lane on they shrink to 86.
- Layer: "Keep playing over rests" (default on; the melody borrows the nearest sounding chord), "Variation also moves the dials" (opt-in) with Subtle/Medium/Wild amount, and "Reset to default". Tests: 118 pass; GUI script passes.

## v16
- "Layer" is now **Melody** (name in UI/tooltips/param names; internal ids unchanged so old sessions load). Its controls moved out of the timeline corner into a second row in the Drums box: MELODY button, ‹ Variation N › stepper (arrows step through variations, click rolls a new one), velocity knob, options ▾.
- To make room the default window is 940 px wide (min 900), dials box 140 px. Chord block height unchanged.
- Verified: syntax build, 118 Catch2 tests, scripted GUI run. Not verified: by ear, in a DAW, or an MSVC build.

## v17
- Top bar: gear (Settings: keyboard mode, note spelling, next-chord hints) and a Sound button (Chords / Melody / Bass, each with its own sound + "Reset to Soft Piano").
- Preview synth now has 9 sounds (Soft Piano, E-Piano, Organ, Pad, Pluck, Strings, Bell, Synth, Sub). Default for all three is Soft Piano, so nothing sounds different until you pick. Bass = lowest note of each chord; melody notes are tagged by the sequencer. These are simple additive voices, not samples.
- Tests: 121 Catch2 cases pass (new: every sound audible/finite/click-free, sounds differ, note roles). GUI script passes. Not checked by ear / DAW / MSVC.

## v18
- Sound panel: per sound (Chords / Melody / Bass) a picker, **M**ute, **S**olo and a volume fader (-inf..+6 dB). They change what you hear from the plugin only; MIDI sent is unchanged.
- Settings (gear) is now a real settings panel: General (keyboard, spelling, snap, next-chord hints, auto inversion), Sound (preview on/off, preview volume), MIDI (output channel 1-16 for everything the plugin sends + export, drums-as-MIDI), Display (tooltips on/off), Reset all settings.
- Melody row: the variation stepper is gone. Now [MELODY] [new-variation wand] [Subtle | Medium | Wild icons] [velocity knob] [options]. A lit amount icon = a new variation also moves Busy/Repeat/Leaps by that amount; click the lit icon again = dials stay fixed. The Melody options panel still has the same controls (checkbox, amount, New variation, Reset).
- Tests: 122 Catch2 cases pass; GUI script passes. Not checked by ear / DAW / MSVC.

## v19
- Preview sound: the old hard `tanh` clip on the summed notes is replaced by a gentle per-note-count gain-down plus a soft-knee limiter (linear below 0.6, ceiling 1.0). Big stacks (chord + melody + bass) no longer overload. Tests: any stack of 14 loud notes in every sound stays <= full scale. I could not listen, so if you still hear clicks tell me when (note start, note end, loop wrap, drums, metronome).
- Melody MIDI: "Send on its own MIDI channel" (off by default; in Melody options and in Settings > MIDI) + channel (default 2). Melody notes then go out (and export) on that channel with their own note bookkeeping so no hanging notes. Off = shares the chords' channel as before.
- Groove: shows "Groove" (muted) until one is picked, exactly like "Presets". New last choice **None** (also at the top of the groove menu): takes the groove off and restores the chords as they were (only while the timeline is still the untouched groove result). Older sessions keep the groove they saved.
- Tests: 124 Catch2 cases pass; GUI script passes (incl. None round trip).

## v20 — Mood presets, key-aware progressions, Legato & Glide

- **Presets reworked.** ~110 progressions in 17 moods: Happy, Hopeful, Romantic, Nostalgic, Sad, Bittersweet, Dreamy, Relaxing, Mysterious, Dark, Tense, Epic, Energetic, Soulful, Jazzy, Basics, Rests. Every preset has a popularity (1–100) and a complexity (1–5). Inside a mood the most popular and simplest come first; rare / advanced ones sink to the bottom (menu shows Easy / Medium / Advanced). All earlier presets and their names are kept (Pop/Jazz/Chill/Minor/Basics were redistributed into moods). Preset menu = one submenu per mood, "My presets" submenu, Clear timeline, and a **Match my key and scale** tick at the bottom (also in Settings > Presets). Param `PRESET_KEY_AWARE`, default ON.
- **Smarter key/scale understanding.** Presets are written as real chords (roman numerals → semitones above the tonic + quality + 7th/9th), not "degree n of whatever scale". A preset is offered when it is written for the scale (e.g. Dorian vamp, Phrygian, Lydian, harmonic-minor cadence, borrowed chords for major) or when *every chord tone is a note of the scale* (so Mixolydian shows I–bVII–IV, Dorian shows i–IV, Locrian shows its own handful, pentatonics follow their parent key, blues shows blues progressions). Borrowed chords carry no scale degree (no wrong hints). Tick off = everything is shown. Dice and the arrows follow the same rule.
- **Sound panel: Legato and Glide / portamento** (Melody and Bass lines; chords unchanged). Each shows its amount slider only while on (Overlap %, Glide time 30–800 ms); the call-out grows/shrinks. Legato: a following note takes over the voice without a new attack (note-offs are held back a short, amount-controlled moment) and tails ring longer. Glide: the pitch slides from the previous note. Params SOUND_LEGATO(_AMT), SOUND_GLIDE(_AMT); "Reset sounds" resets them.
- Tests: 130 Catch2 cases pass (mood ordering, key-awareness per scale, built chords, glide pitch slide, legato no re-attack, click-free); GUI script passes (panel grows/shrinks, preset menu).
- Not verified: by ear, in a DAW, or with MSVC here.

### v20b — "Popular in <key> <scale>"
First entry of the preset menu (above the moods): up to 10 progressions that are written for exactly the current scale and widely used (popularity ≥ 40, Rests excluded), best first; progressions that merely fit the scale follow. Named with the live key, e.g. "Popular in C Major". Always about the current key, whatever the match tick says. 131 tests pass.

### v20c
- **Arrows**: step through the Popular-in-<key> list first, then each mood in menu order, then My presets. Picking a preset from a mood continues through that mood and on to the next; picking from Popular continues through Popular. Nothing picked = start at Popular.
- **My presets**: right-click an entry → "Delete preset". (Left click loads as before.)
- **Presets adapt voicing** (new tick in the preset menu and Settings > Presets, `PRESET_ADAPT`, default on): each chord's octave is chosen so the progression keeps one level and stays in a good register; a bass note (Third/Fifth = inversion) is set only on chords that need it for smooth voice leading; preset chord lengths are used (ii–V turnarounds, passing chords are half length). Off = plain chords, all full length, as before.
- **Basics and Rests presets removed** (all other presets untouched).
- **Smooth voicing**: the timeline now redraws as soon as Smooth voicing / Octave / voicing style changes (before it only redrew when you clicked a chord); and a chord is only inverted when another inversion is clearly (> 1 semitone) closer to the previous chord, otherwise it stays in root position.
- 132 Catch2 cases pass; GUI script passes. Right-click delete menu is not exercised by the GUI script (checked by compile only). Not listened to / no DAW / no MSVC build here.

## v20 — Groove menu + options panel
- **17 grooves** (original 9 unchanged and in the same order; 8 new: Sunny Strum, Disco Pulse, Samba Bounce, Neo-Soul Sway, Cinematic Swell, Boom-Bap Stabs, Folk Pick, Waltz Roll [3/4]). Each has a category, a short note, popularity 1-5 and easy/advanced (`groove::info`).
- **Groove menu** (arrow of the Groove box): None (plain chords) · "Popular in N/4 (count)" · 8 category submenus (Happy/Pop, Chill/Lo-fi, Hip-hop/Trap, Dance/House, Latin/Bossa, Funk/Soul, Reggae, Ballad/Cinematic), every item shows `(note, easy|advanced)` · tick "Match my time signature".
- **Groove options panel** (small arrow beside the wand): AMOUNT % (replaces Subtle/Medium/Wild; 50% = the groove as written), SWING, HUMANIZE, BASS (groove's own / root / 3rd / 5th), FILL (every 2/4/8 bars: quick run before the bar line), Only the selected chords, New variation, Plain chords. Everything applies as it moves (one undo step). New params: GROOVE_MIX, GROOVE_SWING, GROOVE_HUMAN, GROOVE_BASS, GROOVE_FILL, GROOVE_MATCH (old GROOVE_AMOUNT kept for old projects, no longer used by the UI).
- Slicing is unchanged (option A: each chord is cut into slices).
- Old projects: "None" used to be choice 9; on load of a project without the `grooveLib` marker, 9 is moved to the new None index.
- Tests: 145 cases pass. Scripted GUI run passes (opening the panel changes nothing; new params at defaults).
- Not verified: by ear; the popup menu by real click (only the options panel was screenshotted); Rhythm step grid NOT built (not requested).

## v20 update: time signatures, grooves, drums
- 11 time signatures (4/4, 3/4, 6/8, 2/4, 5/4, 6/4, 7/4, 12/8, 9/8, 7/8, 5/8). Fractional bars supported (timeline, engine, metronome clicks per feel, MIDI export meta event).
- Grooves: 48 (11 categories). Arrows walk Popular -> categories -> My grooves like presets. "Save as my groove..." / right-click delete (*.hcgroove in Dubtach/Home-Chords/Grooves). "Match my time signature" option. GROOVE_STYLE has 64 slots, None at index 64 (state marker grooveLib=3 migrates old saves).
- Drums: 111 patterns (all 11 signatures, popularity-ordered), 12 rewritten kits (PolyBLEP hats, 2-stage kick, two-tone snare, choke, saturation), new settings Humanize, Density, Fill every 2/4/8 bars, Match drums to groove. Changing time signature switches to the most popular pattern of that signature if needed.
- Verification: 150 unit test cases pass; syntax checks pass. NOT verified: listening by ear, real DAW, GUI run (workspace reset removed GUI toolchain), MSVC (user's CI only).

## v20 follow-up
- Time signatures listed in order 2/4, 3/4, 4/4, 5/4, 6/4, 7/4, 5/8, 6/8, 7/8, 9/8, 12/8; 4/4 default. Old projects remapped via "timeSigLib" marker (timesig::fromLegacyIndex; tested).
- Groove and drum-pattern menus: "Popular in..." and "Other time signatures" submenus now carry the tick like categories.
- New preset (or dice/My preset) resets the groove to None and its label; dice keeps the groove when the timeline was grooved.
- Selection: unselected chords dim to ~34% while something is selected; selection auto-clears after 7 s of no use (clicks, drags, edits, groove apply restart it). Settings > DISPLAY: "Keep chords selected" toggle (off by default) and "Deselect after" 2-30 s dropdown.
- Not run in a GUI (no toolchain); 150 unit tests + syntax checks pass.

## v20 follow-up 2
- Changing preset (arrows, menu, My presets) keeps the groove over the new chords, like the dice (dice also takes a fresh variation). Replaces the earlier "reset to None".
- Dimming of unselected chords now uses a transparency layer (Graphics::setOpacity only affects the current fill, so the first version showed nothing).
- Settings: "Deselect after" row has a wider label; SOUND section gained a DRUMS block (on, kit, volume, humanize, density, match with groove).
- Not run in a GUI.

## v20 follow-up 3
- Sound panel: DRUMS row like Chords/Melody/Bass (kit picker, M, S, volume = DRUM_VOL). New params SOUND_DRUMS_MUTE/SOLO; solo logic spans all four; mute only silences the audio (drum MIDI out unaffected). Drums block removed from Settings. "Reset sounds" includes drums.
- Settings > Display: "DIM OTHERS" slider (SELECT_DIM, 0-90 %, default 50 %).
- MIDI export/drag: one file, separate tracks: Chords, Melody (when on its own channel), Drums (channel 10, when drums are on; rendered offline from the same engine). New unit test (151 cases pass).

## v20 follow-up 4
- Dimming default 15 %. Changing the bass note (Root/3rd/5th/7th/Auto) or using the chord right-click menu restarts the auto-deselect countdown.
- "Mixed" (corrected): not a rhythm but an indicator, first button in the rhythm strip. It lights when the chords in scope (selection, or all) use more than one rhythm, e.g. after a groove; clicking it does nothing, picking Sustained/Strum/Arpeggio gives them all that rhythm. Chord right-click Rhythm menu also offers Pulse (chord every beat) and Chop (every half beat). New grooves: Strum Then Arp, Hold Strum Arp, Pulse and Pad (51 total). (The earlier "Mixed rhythm" engine code was removed.)
- Arpeggio direction has no "Off" any more (Up, Down, Up/Down, Random; Off always played as Up). Param renamed ARP_DIR; chord files write "arpDir", older "arpMode" is read as (value-1, min Up). Old projects lose only the arp-direction default stored in the param.
- Footer Melody knob now edits the melody volume (SOUND_MELODY_VOL), the same fader as the Sound panel's MELODY row, like the Drums knob (DRUM_VOL). Melody velocity stays in the Melody panel.
- 153 unit-test cases pass; not run in a GUI.

## v20 follow-up 5
- Pulse/Chop menu items and the "Pulse and Pad" groove removed (50 grooves).
- Mixed button: clicking it restores the per-chord rhythms (and arp direction/speed/gate) the chords had before one rhythm was applied over a mixed set (HomeChordsAudioProcessor::restoreMixedRhythm; one backup, message thread, keyed by chord id; undoable).
- Footer Melody: the "new variation" wand is gone; Subtle/Medium/Wild are trigger buttons (set amount, make a new variation, flash green ~0.3 s). LAYER_VARY is switched on by a click.
- Not run in a GUI; the Mixed restore and trigger buttons have no automated test (processor/editor level).

## v20 follow-up 6
- Groove source fix: the groove now keeps the original progression as long as the timeline still holds the groove's own chords (same ids, starts, lengths). Changing rhythm/bass/voicing/arp afterwards no longer turns the grooved chords into the "original": another groove starts from the real original, and None brings it back (undo step is separate if edits were made). Shape check: grooveShapeMatches(). Moving/resizing/adding/deleting chords still ends the link.
- Melody flash 0.2 s.
- Melody generator: strong beats from the time signature (3/4 beat 1; 4/4 1+3; 5/4 3+2; 7/4 4+3; 12/8, 9/8, 7/8, 5/8, 6/8 grouped), ready-made rhythm figures for 4- and 3-beat bars, new chords start on one of their own tones, phrases: first of a pair may end open (5th/3rd), the last phrase ends on the root. New Settings.pulse; TIME_SIG added to the melody cache key. Test over all 11 bar lengths x 25 seeds. Not heard.

## v20 follow-up 7
- Groove None restores the original chords with rhythm Sustained (and sets the RHYTHM default to Sustained), so a rhythm clicked in during the groove does not stay.

## v20 follow-up 8 (UI)
- Arrows (stepper chevrons, drop-down arrows, chevron buttons, chip caret) dimmer at rest (42 %), brighter on hover.
- Play/stop: disc smaller (box 44, glow 6 px) so the glow no longer ends in a square edge.
- Time signature: its own column right of the timeline (timelineColumn, drawn in the editor): a square-cornered cell in the ruler band (no metronome icon), the rest / notes / clear buttons as a slim strip under it. The timeline is 72 px narrower and no longer overlaps; ruler numbers use the full width.
- Settings panel regrouped: PLAYING (segmented Keyboard/Spelling, drop-downs Snap/Home oct, switches), SELECTION, SOUND, MIDI OUT, DISPLAY; switch-style toggles (SettingsPanel::Switch, only here), red Reset all. New SettingsPanel::addChoiceDropdownRow, addButtonRow tint.
- Not run in a GUI: all of this is layout/paint code only checked for compile errors; look at it first.

## v20 follow-up 9 (UI corrections)
- Play/stop back to a 40 px disc (button box 48, glow 3 px so it stays inside the box).
- Time-signature column removed: the timeline has its full width again. The signature is a floating square-cornered cell (90x22) at the top right with rest / notes / clear (28x22 each) in a row under it, matching width; ruler numbers stop before it (cornerWidth 92).
- Settings panel list style (SettingsPanel::setSwitchStyle): sentence-case labels, controls aligned right, hairlines between rows, compact rows (24 px, gap 3), no note text so "Reset all" (red) stays on screen. Other panels unchanged.
- Still not run in a GUI.

## v20 follow-up 10 (UI)
- rest / notes / clear buttons have square corners (GlyphButton::setSquare), matching the time-signature cell.
- Settings: "Reset all" (red) is back at the bottom (it had been cut out by my earlier panel rewrite). Melody-channel row no longer overlaps the row below when it shows (collapsible height uses the real row height).

## Final: hard Reset all + audit
- `Reset all` now calls `HomeChordsAudioProcessor::resetToFactory()`: stops play/record, empties the timeline, clears undo history, groove memory (`grooveSource`/shape), Mixed backup, start marker and melody seed, puts every parameter at its default (two passes, because listeners can nudge others), re-syncs key/scale, loop and melody; the editor forgets groove/preset names, groups, dice category and refreshes every box (including the groove and drum boxes, which were not refreshed before). Saved My presets / My grooves files are kept.
- Fix: a very old project with no TIME_SIG value no longer gets mapped through the legacy order (came up as 6/8).
- Tests: 153 cases pass. Not verified here: GUI, DAW, MSVC.

## Generate progression
- New `Progression/Variation.h` (`varyProgression`), param `GENERATE_ON`, `ChordEvent::generated` flag (saved), `HomeChordsAudioProcessor::generateProgression/removeGenerated/hasGenerated`.
- Timeline corner: "Generate" checkbox under rest/notes/clear; ticked -> Subtle / Mid / Wild strip (purple, four-block icons, different from the melody bars). Each click replaces the single generated copy placed after the last chord (one undo step); unticking removes it. Works on the whole timeline whatever is selected.
- Subtle = 1 chord changed (close relatives), Mid = about half (some 7ths/9ths), Wild = every chord, 7ths/9ths, borrowed chords; no same-root neighbours.
- Tests: `tests/VariationTests.cpp`; 157 cases pass. Not verified here: look/feel of the new controls, listening.

## Sound fixes (old chord bleeding into the new one)
- A chord that is edited while it sounds (key / scale / preset / groove / octave / rhythm / arp / bass) is now released at once and struck again on the same grid (`SequencePlayer::soundSignature`, `restartSounding`). Before, its old notes rang to the end of the chord. Moving / resizing a chord does not re-strike it.
- A timeline replaced while playing (preset, groove, undo, load) strikes the chord that covers the playhead immediately instead of staying silent until the next chord.
- Melody: when it is regenerated, notes that are no longer part of it stop (notes still in the new melody keep ringing).
- MIDI channel change: proper Note Offs on the old channel (live keys + sequencer) and the built-in sound is silenced; before, its voices could stay stuck.
- Safety net: when no MIDI note is sounding (chords, bass, melody) any voice of the built-in sound still held is released (`PreviewSynth::releaseHeld`).
- Tests: 5 new "[edit]" cases in SequencePlayerTests.cpp; 162 cases pass. Not verified here: listening, DAW, GUI, MSVC.

## Generate progression, round 2
- Hide / show: unticking keeps the copy (also saved with the project); ticking brings the same one back. A preset / dice change makes the copy again from the new chords in the same amount (hidden copy: dropped, a new one is made when ticked).
- Grooves: the groove stays on when a copy is made / hidden / shown (`rebuildWithCopy` re-applies it to chords + copy together; None gives the plain chords and the plain copy back). The copy is grooved, voiced and retuned like any other chord.
- Editing the copy by hand (move, resize, delete, change a chord, add) asks first (`editTouchesGenerated`, small in-plugin confirm); "Edit anyway" turns the whole copy into normal chords (one undo step brings it back). Rhythm / bass / voicing / groove changes do not count as edits.
- Look: purple wash + dashed edge + GEN tag on generated blocks, a purple divider with a "Generated" label in the ruler. Icons: one / two / three dots.
- Reset all also resets the chords/notes view and the window size.
- Tests: 164 cases pass (guard + groove-with-copy tests added). Not verified here: the look of the new marks and the confirm popup, listening, DAW, MSVC.
- Look tweak: no purple wash on generated blocks (dashed edge stays); GEN is quiet text instead of a filled pill; the "Generated" label now sits on the generated side of the divider.
- Key 0 / numpad 0 turns the selected chords into rests (nothing selected: nothing happens). Generated marks are dark purple (dashed edge, GEN box, "Generated" box + divider). 0 toggles rest<->chord.
- Generated look: no GEN / "Generated" boxes; the whole generated stretch of the timeline is washed dark purple (dashed dark-purple block edges + thin divider stay). Subtle / Mid / Wild icons are now a gentle wave, a bigger wave and a zigzag. Clear timeline also sets the groove back to None (`forgetGroove`).
- The purple generated wash now also covers the ruler (bar numbers); the thin cyan loop bracket above the bar numbers is removed.
- The empty strip above the ruler (the old loop bracket's space) is removed; the window is 6 px shorter (default 940x386, min height 342). The generated wash starts at the top of the ruler.
- Tooltips now wait 1.5 s before appearing (was 0.5 s).
- Sound: no envelope is faster than 6 ms attack / 150 ms release (removes the click at the start and the chopped ending; before, Bell/Pluck/E-piano attacked in 1-4 ms and Organ released in 80 ms); a stolen voice now fades over ~23 ms (was ~3 ms). Not listened to here.
- The Sound button turns amber (icon, label, outline) while any Solo (chords / melody / bass / drums) is on; the "MIDI OUT" text is gone, only the green dot next to the Sound button stays (tooltip: MIDI out).
- Tooltips wait 1.5 s (no setting).
- Tempo drag is slower (0.6 BPM per pixel, Shift 0.06). Record button while recording: red square box + white dot (it also never lit before because the button does not auto-toggle; fixed). Preview volume default 0 dB (was -6; range -48..+6; saved projects keep their value). Ticking Generate for the first time makes a Mid copy (an existing hidden copy comes back instead); "Edit anyway" unticks the box.
- Second Smooth voicing button: a slim vertical "Smooth" tab at the left of the chord cards (`SmoothTab`, same `AUTO_INVERSION` parameter as the footer wave button; cards are 34 px narrower in total).
- Tempo drag now moves in whole BPM; hold Shift for 0.1 steps (or double-click and type a value). Switching Shift mid-drag does not jump.
- Record button while recording: solid red square with a white dot.
- Record reworked: after the count-in it waits for keys/MIDI. A chord lasts as long as its key is held (whole beats, minimum 1); the next press starts where the last chord ended; holding 0 / numpad 0 records a rest. Timeline playhead sits at the write position. Space stops. (0 no longer toggles selected rests while recording.)
- Record: a new key press while another chord (or a rest) is still held ends the old one at that moment and starts the new one. Recording is now obvious: pulsing red frame round the window + a "REC" (or "COUNT-IN") tag next to the Sound button. R or F5 turns Record on / off.
- Smooth tab is now its own setting (`KEYS_SMOOTH`, default on): it only controls the chords played with keys / MIDI / pad clicks. The footer Smooth voicing button (`AUTO_INVERSION`) keeps everything else (timeline, playback, export). Tab is green (on) or grey (off), never amber, sits 3 px from the first card and is as tall as the cards. Projects saved before this copy the footer value into `KEYS_SMOOTH` on load so old sessions sound the same.
- A chord dropped from a card onto the timeline stays selected for 0.4 s, then is deselected (unless something else was picked).
- Smooth tab moved 3 px to the left (cards unchanged). Recording indicator changed: the window frame / header tag are gone; while recording the timeline gets a red wash + red edge and a floating "REC" tag in its bottom-left corner. R / F5 still toggle Record.
- Chords dropped from the cards are no longer selected (the 0.4 s selection was removed).
- Stop (button or Space) now returns the playhead to the start marker, or to the beginning of the timeline when there is no marker, so the next Play starts from there.
- With the Smooth tab OFF, chords created by dragging a card onto the timeline or by Record get bass = Root (root position), so they sound as played; the footer Smooth voicing button turns amber (chords set by hand). Right-click the footer button -> smooth all to hand them back to Smooth voicing.
- Record tint is drawn behind the chords (timeline background only); the REC tag is now a transparent red outline with red text.
- Smooth tab (on) is calmer: lighter fill, softer border/icon/text, and the word 'Smooth' no longer clips. Record: dark-red tint below the ruler only; REC tag has a dark background, red outline and bigger text.
- Export / drag MIDI file name is now like "HC D-Major 4341 (12-45am 7-12-26)": key-scale, the scale degree of each chord on the timeline (rests skipped, x = outside the scale), then export time and date (day-month-year).
- Groove arrows: the groove menu items now carry which list they were picked from (Popular or a category), so a groove that is in both continues from the list you chose; only that list shows the tick.
- Sound fixes: (1) a pitch played by two parts at once (chord + bass, or melody on a chord tone) no longer ends when the FIRST of them ends -- the preview synth now counts held notes per pitch (this was a cause of sudden cut-offs); (2) more preview voices (96) and ghosts (32) with a longer 46 ms steal fade, so long tails are not chopped when many chords stack; (3) drums: silent hits take no voice, a stolen drum voice prefers one that is already fading, 64 drum voices, and drum tails fade out (15 ms) the moment the drums are muted/soloed away. New tests in PreviewSynthTests.
- Groove menu: the current groove is ticked in every list it appears in again (like presets and drums); the arrows still continue from the list it was picked from.
- Release packaging (v1.0.0): Home series logo as the app icon (`packaging/`: logo.svg, icon.ico/.icns, PNGs; `ICON_BIG`/`ICON_SMALL` in CMake), Inno Setup installer `packaging/installer.iss` with VST3 / Standalone choices (full, VST3 only, Standalone only, custom), CI builds and uploads `Home-Chords-<version>-Windows-Setup.exe`, the tagged release now includes it and is no longer marked pre-release. VERSION and the CMake project version are 1.0.0. NOT verified here: the installer has never been run (no Windows / Inno Setup in this workspace); the first CI run is its first test.
- Sound (cut-offs / clicks on solo), found by simulating the real path (sequencer -> parts -> synth -> solo) offline: (1) a pitch struck again with a different sound/part reused the old voice and SNAPPED its level, waveform and gain (a click of up to the full note amplitude, or a sudden drop when that part was soloed away) -- now the old voice fades out as a ghost and a new voice starts, and a reused voice's part level glides; (2) note releases follow a smooth S-curve instead of a straight ramp (a straight ramp ends in a corner that is heard as a cut); (3) part solo/mute glide is a little slower (~20 ms); (4) drums: mute/solo is a master level that glides over ~20 ms and also fades the ringing tails (the metronome is not part of it), replacing the 15 ms damp. New tests: SoundPathTests (diagnostic), PreviewSynthTests (role/timbre changes), GrooveAndDrumsTests (drum mute).
- Preview volume knob has a cyan border + faint fill in the footer's four-knob box.
- New app icon: a piano keyboard with the 1-3-5 chord lit in cyan / violet / magenta, filling the tile (packaging/icon.svg and generated icon.ico / .icns / PNGs).
- **Preview sounds rebuilt + Guitar + per-part octave + PREV frame fix.** (1) The PREV knob's cyan frame is now drawn in `paintOverChildren`, 2 px inside the knob's cell, so the neighbouring knobs and the box edge can no longer clip it. (2) `PreviewSynth` has a new engine; the 3-sine blend is gone. Soft Piano = harmonic stack with a detuned second string and a brightness that mellows as it rings; E-Piano = 2-op FM with a decaying "bark" plus a short tine tick; Organ = drawbar harmonics + sub + light rotary shimmer; Pad / Strings / Synth = PolyBLEP detuned saws through a moving low-pass (Strings: delayed vibrato); Pluck = saws + snapping resonant filter; Bell = inharmonic partials with their own decays; Sub = sine + soft harmonics through tanh; **Guitar (new, index 9) = Karplus-Strong plucked string** (pick-position comb, velocity-dependent softness, damped when the key is let go). All ten are level-matched (within ~1 dB, test-enforced). Existing timbre indices are unchanged, Guitar is appended. A struck-again pitch now always ghosts the old voice and starts a fresh one; legato only joins a voice of the same sound. Voices/ghosts live in std::vector (each voice carries a 16 kB string buffer). Master tone filter 4.2 kHz -> 6.5 kHz. (3) Sound panel: an **octave** stepper (-2..+2) under the M / S / volume line of Chords, Melody and Bass (`SOUND_<ROLE>_OCT`); it moves only the built-in sound, never the MIDI, and applies to notes that start after the change; included in "Reset sounds". Tests: new `SoundQualityTests.cpp` (loudness balance, bounded/finite/click-free over the range, guitar pitch + decay, octave shift); click thresholds in `PreviewSynthTests.cpp` re-scaled for the richer, louder tones (a real click is still several times larger). Not listened to by ear: tone choices are by construction and measurement only.
- **Keyboard-card sound bug fixed.** Root cause: the built-in sound chose each note's part (chord / bass / melody) from `SequencePlayer::pitchRole`, a table only the timeline refreshed. A pitch last used by the bass or melody line kept that part when a card played it from the keys, so with Legato on the notes joined into one voice (only one note sounded), and a muted/soloed-away or very quiet part could hide them; putting the chord on the timeline reset the table, which is why that "fixed" it. Notes from the keyboard engine are now always chord notes (`setPitchRole(note, 0)` right after `renderBlockStart`). Not reproducible in the offline tests (needs the timeline + keys together); verified by reading the path only.
- **PREV knob**: border removed; its caption and value are cyan (`Knob::setTextTint`). **Octave**: stepper ("Oct 0") now sits in the part's M / S / volume row, in the free space under its name; the extra row is gone. **Guitar**: added a body (four resonances: air, top plate, etc.), softer pick, warm tanh; level re-checked (still within 0.3 dB of the others).
- **MIDI file import**: drop a .mid / .midi on the plugin window (`Midi/MidiImport.*`, `MidiImportTests.cpp`): tracks are merged (drum channel ignored), notes put on a 1/4-beat grid, a new chord starts where a note of at least half a beat begins, chords are named by best fit (triads, sus2/4, +6 / 7 / maj7 / add9), blips under a beat join the chord before, equal neighbours merge, the song is moved back to bar 1, max 256 chords. If the timeline already has chords, a panel asks "Replace" first; one Undo restores them. Imported chords carry no scale degree (no suggestion hints). Tempo in the file is not applied.
- **Bass from the keyboard**: the earlier fix made every keyed note a chord note, so the Bass part (its sound, volume, octave, mute/solo) never played for cards from the keys. Now, per block, the lowest note of the keyed chord is the bass part and the rest are chord notes, like `runtime.bassNote` on the timeline. Verified by reading the path only (needs timeline + keys + GUI).
- **Copy icon** before Export (`CopyChordsButton` in `Shared/MidiDragTile.h`): selected chords, or all when none are selected. Click = chord names as text on the clipboard ("C | Am | F | G"); drag out of the window = a .mid of those chords (moved back to the start of their bar) for a DAW. A real MIDI "paste" from a plugin isn't possible (DAWs don't read MIDI off the clipboard), the dropped file is the way. Header export box widened 204 -> 232.
- **Octave control** is now a pill ("Oct +1", cyan when shifted) in the part's row: click opens a list (+2 .. -2), wheel steps it. Replaces the cramped stepper.
- **Guitar** reworked again for weight: darker pick, a rounder low-passed copy of the string carries the body, stronger body resonances, raw string only as sparkle; re-levelled (-13.7 dB vs -14 for the others). Not listened to.
- **MIDI file drop-import removed** (user: hard to match chords/keys to the plugin's controls): `Midi/MidiImport.*`, its tests, the editor's FileDragAndDropTarget code and the CMake entries are gone (the earlier STATUS bullet about it no longer applies). The copy icon / Drag MIDI tile (export) are untouched.
- **MIDI channels simplified**: the melody now goes out on its own fixed channel by default (2; 3 if the chords are set to 2), like the drums on 10. The "own channel" tick and the melody channel picker are gone; one setting remains, **"Combine melody with chords (one MIDI channel)"** (`MELODY_COMBINE`, off by default; in Settings > MIDI OUT and in the Melody panel). The drums' "send to MIDI (channel 10)" tick is gone: drums always go out on 10. Old projects' `MELODY_MIDI` / `MELODY_CHANNEL` / `DRUM_MIDI` values are ignored (those params no longer exist); the exported .mid follows the same channel rule.
- **Copy icon = file copy**: click writes the selected (or all) chords to a .mid in the temp folder and puts that FILE on the clipboard (`Shared/FileClipboard.*`: Windows CF_HDROP, macOS NSPasteboard in `FileClipboard.mm`; Linux has no support), then shows a green tick; Ctrl+V / Cmd+V pastes it into a DAW or folder. Dragging the icon still drops the file. Before any new .mid is written (copy or Drag MIDI) the old ones in the plugin's temp folder are deleted, so only the newest exists. The chord-names-as-text copy is gone. Removed the explanatory line under the MIDI OUT settings. The clipboard code is UNTESTED here (no Windows/macOS): CI only proves it compiles on MSVC; the macOS file is not built by CI at all.
- **Final check**: full unit-test run under AddressSanitizer + UBSan: clean (176 cases). Added a NaN/overload guard before the preview synth's output filter. Added RELEASE_CHECKLIST.md.
- **Release prep**: `LICENSE` (AGPLv3, full text, Dubtach 2026), `THIRD_PARTY_NOTICES.md`, README licence section; CI workflow is now **Windows only** (macOS job, mac zip and commented codesign steps removed; the macOS clipboard file stays in the tree but is not built by CI). A small "v" button next to the footer Smooth button opens the same menu as right-click (smooth on / re-smooth everything / plain voicing); the Smooth row's bass buttons are 14 px narrower.
- **Mac leftovers removed**: `FileClipboard.mm`, the CMake `if(APPLE)` block, `packaging/icon.icns`, the macOS branch/wording in `FileClipboard.*`, the README/tooltip mentions (the copy icon says Ctrl+V only). Plugin id / bundle id in CMake are kept (VST3 needs the plugin code; they are not Mac-only).
