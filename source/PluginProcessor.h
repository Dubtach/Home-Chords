#pragma once

#include <JuceHeader.h>
#include "MusicTheory/MusicTheoryEngine.h"
#include "MusicTheory/Presets.h"
#include "MusicTheory/ColorChords.h"
#include "MusicTheory/Suggestions.h"
#include "Midi/MidiExport.h"
#include "Midi/ChordKeyboardEngine.h"
#include "Midi/NoteLedger.h"
#include "Preview/PreviewSynth.h"
#include "Progression/ProgressionModel.h"
#include "Progression/ProgressionActions.h"
#include "Progression/PlaybackSettings.h"
#include "Progression/TimelineLayout.h"
#include "Timeline/SequencePlayer.h"
#include "Groove/GrooveEngine.h"
#include "Layer/LayerEngine.h"
#include "Drums/RhythmEngine.h"

// =============================================================================
// Home-Chords -- MIDI chord generator / songwriting plugin.
//
// Key + Scale drive algorithmic diatonic chord generation; the 7 chord
// slots trigger real, real-time-safe MIDI Note On/Off, playable from the
// computer keyboard (letters and/or numbers, see KEYBOARD_MODE), the
// mouse, or an external MIDI keyboard's white keys (mapped by ordinal
// position -- the 1st, 2nd, ...7th white key in an octave, regardless of
// its actual pitch, so they always mean "slot 1..7" of whatever Key/Scale
// is selected). A small internal preview synth makes the plugin audible
// on its own.
//
// Chord cards sound a slot live (keyboard, numpad, mouse, MIDI keyboard) and
// are dragged onto the timeline to build `progression`, which SequencePlayer
// plays back on its own internal transport (Play/Stop/Loop) -- or, with
// SYNC_HOST on, in lockstep with the host's transport. Every progression edit
// goes through `undoManager`.
//
// Rhythm / Bass / Arp mode / Arp rate / Gate are global (RHYTHM, BASS_MODE,
// ARP_DIR, ARP_RATE, GATE): changing one stamps it on every chord of the
// timeline, and new chords pick up the current values. A chord card can also
// hold a borrowed/colour chord (SLOT<n>_COLOUR) in place of its diatonic one.
//
// Also here: voicing styles (Close/Open/Wide/Piano), humanize, borrowed/
// colour chords, next-chord suggestions (UI-side, see PluginEditor), and
// MIDI-file export of the progression.
// =============================================================================

class HomeChordsAudioProcessor : public juce::AudioProcessor, private juce::AsyncUpdater,
                              private juce::AudioProcessorValueTreeState::Listener
{
public:
    HomeChordsAudioProcessor();
    ~HomeChordsAudioProcessor() override { apvts.removeParameterListener ("KEY", this); apvts.removeParameterListener ("SCALE", this); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Home-Chords"; }

    // Incoming MIDI note on/off from a real MIDI keyboard's white keys
    // triggers chord slots (see the class comment above and
    // whiteKeySlotForPitchClass in the .cpp) -- so both accepting and
    // producing MIDI are genuinely true.
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::UndoManager undoManager;

    // The timeline's data (real, tested) and its transport-synced player.
    // Both public, matching apvts's own exposure style -- the editor reads
    // and mutates them directly rather than through processor passthroughs
    // for every single field.
    progression::ProgressionModel progression;
    timeline::SequencePlayer sequencePlayer;

    // ---- Called from the editor's message-thread key/mouse handling ----

    // Computer keyboard / numpad: sounds the chord live. Slot index is 0-6
    // (first..last active slot for the current scale).
    void setChordSlotHeld (int slotIndex, bool held) noexcept { keyboardEngine.setSlotHeld (slotIndex, held); }

    // Mouse: sounds the chord live.
    void setChordSlotHeldFromMouse (int slotIndex, bool held) noexcept { keyboardEngine.setSlotHeldFromMouse (slotIndex, held); }

    // Drains the set of slots triggered (by keyboard or MIDI) since the
    // last call -- the editor uses it to point the next-chord hints at
    // whatever was just played.
    juce::uint32 consumeTriggeredSlots() noexcept { return keyboardEngine.consumeTriggeredSlots(); }

    // Builds a timeline event for a chord slot's current effective chord
    // (colour / quality / extension overrides included), one bar long, with
    // the global playback style stamped on. `startBeats` is left at 0 for
    // the caller to position. Returns false for an inactive slot.
    bool makeEventFromSlot (int slot, progression::ChordEvent& out) const;

    // Appends slot's chord to the end of the progression through undoManager
    // (double-clicking a chord card does this). Message thread only.
    void addChordFromSlotToTimeline (int slot);

    // The Rhythm/Bass/Arp/Gate currently chosen in the global controls.
    progression::PlaybackSettings getPlaybackSettings() const;

    // Sets one playback control (Rhythm, Bass, Arp mode/rate, Gate) as one
    // undo step: on the chords in `scope`, or -- when `scope` is empty -- on
    // every chord on the timeline and as the default for new chords.
    // Message thread only.
    void applyPlaybackField (progression::PlaybackField field, int choice, const std::vector<juce::Uuid>& scope);

    // "Mixed": when a rhythm is applied over chords that had different rhythms (a groove, say), the old per-chord
    // rhythms are remembered; restoreMixedRhythm puts them back. Returns false when there is nothing to restore.
    bool restoreMixedRhythm (const std::vector<juce::Uuid>& scope);

    // Sets one voicing / feel field on the selected chords (one undo step, merged while dragging).
    void applyVoiceField (progression::VoiceField field, double value, const std::vector<juce::Uuid>& scope);

    // Smooth voicing: what it decided for each chord (in time order), whether any chord is modified by hand or by a
    // groove, and "Re-smooth everything" (gives every chord back to Smooth).
    std::vector<progression::VoicePlanHolder> getSmoothPlan() const;
    bool hasModifiedVoicing() const;
    void resmoothAll();

    // The Octave control plus the Default octave setting (C3 = 0, so the default C4 = +1): what every voicing call is given.
    int getEffectiveOctave() const noexcept { return static_cast<int> (octaveParam->load()) + static_cast<int> (homeOctaveParam->load()) - 2; }

    // The timeline follows the Key and Scale: called on the message thread after either changed.
    void retuneTimelineToKeyScale();

    // Replaces the whole timeline with `model` as one undo step, stamping the
    // global playback settings on every chord and stretching the loop to
    // cover it. Message thread only.
    void replaceTimeline (const progression::ProgressionModel& model, const juce::String& undoName);

    // Sets the loop to span exactly the chords (0 .. end of the last chord).
    void fitLoopToProgression();

    // Colour chords for the current Key/Scale, spelled per NOTE_SPELLING.
    std::vector<musictheory::ColorChord> getCurrentColorChords() const;

    // The current VOICING parameter.
    musictheory::VoicingStyle getVoicingStyle() const noexcept;

    // True if note names should be spelled with flats right now (the
    // NOTE_SPELLING preference, or the key's own bias under Auto).
    bool shouldSpellWithFlats() const noexcept;

    // Everything the MIDI exporter needs, read from the current parameters.
    midiexport::ExportSettings getExportSettings() const;
    int getMelodyMidiChannel() const noexcept;   // 0 = shares the chords' channel

    int getKeyTonicPitchClass() const noexcept;
    musictheory::ScaleType getScaleType() const noexcept;

    // Message-thread only, allocates -- call when Key/Scale changes, not
    // once per frame. Returns the *effective* chord for each slot: the
    // plain diatonic chord, unless that slot has a quality/extension
    // override, in which case the override is already applied. Spelling
    // follows the NOTE_SPELLING parameter.
    std::vector<musictheory::ChordDefinition> getCurrentDiatonicChords() const;

    // How many beats one bar is, from the TIME_SIG parameter (4/4->4,
    // 3/4->3, 6/8->3, treating 6/8 as two dotted-quarter beats for bar-
    // length and grid purposes). Message thread only.
    double getBeatsPerBar() const noexcept;

    // ---- Per-slot quality/extension overrides ---------------------------
    //
    // Backed by real APVTS parameters (SLOT<n>_QUALITY / SLOT<n>_EXTENSION),
    // so they get host automation and state save/restore for free, same as
    // every other parameter here. -1 for quality means "no override, use
    // the diatonic quality"; Extension::None (0) means "no added tone".

    // A slot can also hold a borrowed/colour chord (see ColorChords.h): the
    // 0-based index into the current palette, or -1 for the plain diatonic
    // chord. The root changes with it; quality/extension overrides, if set,
    // still apply on top.
    int getSlotColourIndex (int slot) const noexcept;
    void setSlotColourIndex (int slot, int indexOrMinus1);

    int getSlotQualityOverride (int slot) const noexcept;
    musictheory::Extension getSlotExtensionOverride (int slot) const noexcept;
    void setSlotQualityOverride (int slot, int qualityOrMinus1);
    void setSlotExtensionOverride (int slot, musictheory::Extension extension);
    void clearSlotOverride (int slot);   // quality, extension and colour chord

    // ---- Sequencer transport (message thread) ---------------------------
    // These go through request flags consumed at the top of the next
    // processBlock, rather than touching sequencePlayer's note-emitting
    // side directly, because stopping/seeking needs to emit Note Offs
    // through a MidiBuffer that only exists inside processBlock.

    void setSequencePlaying (bool shouldPlay);

    // True while the sequencer is playing or the metronome is counting in before it starts.
    bool isSequenceRunning() const noexcept { return sequencePlayer.isPlaying() || countInActive.load (std::memory_order_relaxed); }
    bool isCountingIn() const noexcept { return countInActive.load (std::memory_order_relaxed); }

    // Rewrites the timeline with a groove (see Groove/GrooveEngine.h) as one undo step.
    // `scope` empty = every chord. Applying again to an untouched grooved timeline starts from the
    // chords as they were before the groove, so changing the groove / amount / variation never
    // stacks chops on chops. Returns false when there is nothing to do. Message thread only.
    // True while the timeline still holds the result of the last groove (nothing edited since).
    // True while the timeline is still the groove's own result: the same chords, in the same places. Changing their
    // rhythm, bass or voicing afterwards keeps it true, so the groove can still be swapped or taken off.
    bool isGrooveApplied() const noexcept { return ! grooveSource.empty() && grooveShapeMatches(); }
    bool applyGroove (int grooveIndex, juce::uint32 seed, const std::vector<juce::Uuid>& scope);
    // Record: plays the metronome (and the count-in, if on) and then waits for the keys. Press a chord key
    // (letters, numbers, numpad, MIDI) and the chord lasts as long as you hold it (whole beats, at least one);
    // the next press starts right where the last chord ended. 0 / numpad 0 held makes a rest the same way.
    // The recording replaces the timeline as ONE undo step. stopRecording() (Space) ends it.
    void startRecording();
    void stopRecording();
    bool isRecording() const noexcept { return recordWanted.load (std::memory_order_relaxed); }
    bool isRecordingRunning() const noexcept { return recordRunningUi.load (std::memory_order_relaxed); }   // false while counting in
    double getRecordBeat() const noexcept { return recordBeatUi.load (std::memory_order_relaxed); }
    // Message thread, every timer tick: `triggeredSlots` = the slots pressed since the last tick, `heldSlots` = the slots
    // down right now, `restHeld` = the rest key (0 / numpad 0) is down.
    void recordTick (juce::uint32 triggeredSlots, juce::uint32 heldSlots, bool restHeld);
    // The Layer (a generated second voice above the chords). Settings live in parameters; the seed is
    // session state. layerNewVariation() re-rolls it.
    layer::Settings getLayerSettings() const;
    void layerNewVariation();
    void layerStepVariation (int direction);
    int getLayerSeed() const noexcept { return layerSeed.load (std::memory_order_relaxed); }
    void layerResetToDefaults();
    bool layerOutOfDate() const noexcept { return computeLayerKey() != layerKey.load (std::memory_order_relaxed) || progression.getRevision() != layerBuiltRevision.load (std::memory_order_relaxed); }
    void rebuildLayer();   // message thread: regenerates the notes and hands them to the player
    void seekSequencer (double beats);
    // The start marker (set by clicking the ruler), like Ableton's insert marker: once set, Play always starts
    // from it -- also after a stop -- until it is cleared by "back to start" or Ctrl+Space (play from the top).
    void setStartMarker (double beats);
    void clearStartMarker() noexcept { startMarkerBeats.store (-1.0, std::memory_order_relaxed); }
    // Hard reset: the plugin goes back to how it is when first inserted (empty timeline, every parameter at its
    // default, no undo history, no groove / variation memory). Message thread only.
    void resetToFactory();

    // Generate progression: a varied copy of the timeline's chords, added after the last one (amount 0 Subtle,
    // 1 Mid, 2 Wild). Each call replaces the previous copy, so there is only ever one. Unticking the box hides it
    // (hideGenerated keeps it), ticking brings it back (showGenerated). A copy the user edits by hand becomes ordinary
    // chords (adoptGenerated). After a preset / dice replaced the chords, afterTimelineReplaced makes the copy again.
    bool generateProgression (int amount, bool joinUndo = false);
    bool hideGenerated();
    bool showGenerated();
    void afterTimelineReplaced (bool hadCopy);
    void adoptGenerated();
    void forgetGroove();
    bool hasGenerated() const;
    int getLastGenerateAmount() const noexcept { return lastGenAmount; }
    double getStartMarker() const noexcept { return startMarkerBeats.load (std::memory_order_relaxed); }   // < 0 = none
    void playFromStart();   // moves the play position (playing or stopped)
    void restartSequencer();   // seeks to the loop start and releases notes

    // UI polling (message-thread Timer): which slots are currently
    // sounding, and a decaying MIDI-out activity level.
    juce::uint32 getActiveSlotMask() const noexcept { return keyboardEngine.getActiveSlotMaskForUi(); }
    float getMidiActivity() const noexcept { return midiActivityForUi.load (std::memory_order_relaxed); }

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameters();

    // Per-slot parameter IDs, e.g. "SLOT3_QUALITY" / "SLOT3_EXTENSION".
    // Used both when declaring the parameters and when caching pointers to
    // them below -- one place, so the two can never drift apart.
    static juce::String qualityParamId (int slot);
    static juce::String extensionParamId (int slot);
    static juce::String colourParamId (int slot);

    // Computes the shape actually heard for one slot: the diatonic shape
    // with that slot's override (if any) applied. Real-time safe -- this
    // is the single place processBlock gets a slot's final shape from.
    musictheory::RtChordShape effectiveShape (int slot, const musictheory::RtChordShape& diatonicShape,
                                              int tonicPitchClass, musictheory::ScaleType scale) const noexcept;

    midiengine::ChordKeyboardEngine keyboardEngine;
    midiengine::NoteLedger noteLedger;   // shared between live play and the sequencer -- see NoteLedger.h
    preview::PreviewSynth previewSynth;
    drums::RhythmEngine rhythmEngine;

    // Count-in (metronome clicks before the timeline starts). The message thread asks via
    // countInRequestBeats (>0 start, 0 cancel, <0 nothing); the audio thread owns the rest.
    std::atomic<double> countInRequestBeats { -1.0 };
    std::atomic<bool> countInActive { false };
    double countInTotalBeats = 0.0, countInLeftBeats = 0.0;
    bool drumsWereSilent = false;   // mute/solo: the drum tails fade out when the drums go silent
    bool rhythmWasRunning = false;   // audio thread

    // Recording (see startRecording). Audio thread owns recordRunning / recordBeat.
    std::atomic<double> startMarkerBeats { -1.0 };
    std::atomic<bool> recordWanted { false };
    std::atomic<bool> recordRunningUi { false };
    std::atomic<double> recordBeatUi { 0.0 };
    bool recordRunning = false;
    double recordBeat = 0.0;
    std::vector<progression::ChordEvent> recordedEvents;   // finished chords
    double recordCursor = 0.0;                              // where the next chord starts (beats)
    int recordHoldSlot = -1;                                // -1: nothing held, -2: a rest, else the chord slot
    double recordHoldStartBeat = 0.0;
    bool recordRestWasHeld = false;                         // for spotting a fresh press of the rest key                       // record clock when the key went down
    progression::ChordEvent recordHoldEvent;
    std::atomic<double> recordHeadUi { 0.0 };               // where the timeline playhead sits while recording
    double heldLengthBeats (double nowBeat) const;
    bool recordTransactionOpen = false;
    void applyRecorded (double nowBeat, bool finalise);

    juce::String lastVoiceUndoName;
    juce::uint32 lastVoiceUndoMs = 0;

    // Groove re-roll memory (message thread).
    std::vector<progression::ChordEvent> grooveSource;
    std::vector<juce::Uuid> grooveScope;
    int lastGrooveIndex = -1;                    // the groove that is on (-1: none), so a changed copy can be grooved along
    juce::uint32 lastGrooveSeed = 0;
    std::vector<progression::ChordEvent> hiddenCopy;   // the generated chords while the box is unticked
    bool hiddenRegenerate = false;               // the hidden copy was dropped with the old chords: make a new one when shown
    int lastGenAmount = -1;
    std::vector<progression::ChordEvent> plainChords() const;
    groove::Options grooveOptions() const;
    void rebuildWithCopy (std::vector<progression::ChordEvent> copy, const juce::String& undoName, bool joinUndo);
    juce::uint32 grooveResultRevision = 0;
    struct GrooveShape { juce::Uuid id; double start = 0.0, length = 0.0; };
    std::vector<GrooveShape> grooveResultShape;
    std::vector<GrooveShape> currentShape() const;
    bool grooveShapeMatches() const;

    double sampleRate = 44100.0;
    std::atomic<float> midiActivityForUi { 0.0f };

    // See the "Sequencer transport" methods above.
    std::atomic<bool> sequencerReleaseRequested { false };
    std::atomic<double> sequencerSeekRequestBeats { -1.0 };

    // Raw pointers into apvts's own storage, cached once at construction so
    // processBlock never has to build a parameter-ID string (which would
    // allocate) just to read one of these every block.
    std::array<std::atomic<float>*, musictheory::maxDiatonicSlots> qualityOverrideParams {};
    std::array<std::atomic<float>*, musictheory::maxDiatonicSlots> extensionOverrideParams {};
    std::array<std::atomic<float>*, musictheory::maxDiatonicSlots> colourOverrideParams {};

    // Same idea for the parameters processBlock reads every block (a lookup
    // by string ID per block is avoidable work on the audio thread).
    std::atomic<float>* keyParam = nullptr;
    std::atomic<float>* scaleParam = nullptr;
    std::atomic<float>* octaveParam = nullptr;
    std::atomic<float>* homeOctaveParam = nullptr;
    std::atomic<float>* velocityParam = nullptr;
    std::atomic<float>* previewGainParam = nullptr;
    std::atomic<float>* autoInversionParam = nullptr;
    std::atomic<float>* keysSmoothParam = nullptr;   // Smooth voicing for the chords played with keys / MIDI / pad clicks (the tab)
    std::atomic<float>* tempoParam = nullptr;
    std::atomic<float>* loopEnabledParam = nullptr;
    std::atomic<float>* voicingParam = nullptr;
    std::atomic<float>* humanizeTimeParam = nullptr;
    std::atomic<float>* humanizeVelParam = nullptr;
    std::atomic<float>* timeSigParam = nullptr;
    std::atomic<float>* layerOnParam = nullptr;
    std::atomic<float>* layerBusyParam = nullptr;
    std::atomic<float>* layerRepeatParam = nullptr;
    std::atomic<float>* layerLeapParam = nullptr;
    std::atomic<float>* layerLenParam = nullptr;
    std::atomic<float>* layerOctParam = nullptr;
    std::atomic<float>* layerVelParam = nullptr;
    std::atomic<float>* soundChordsParam = nullptr;
    std::atomic<float>* soundMelodyParam = nullptr;
    std::atomic<float>* soundBassParam = nullptr;
    std::atomic<float>* previewOnParam = nullptr;
    std::atomic<float>* midiChannelParam = nullptr;
    std::atomic<float>* melodyMidiParam = nullptr;
    std::atomic<float>* melodyChannelParam = nullptr;
    std::array<std::atomic<float>*, 3> soundVolParam {}, soundMuteParam {}, soundSoloParam {};   // Chords, Melody, Bass
    int lastMidiChannel = 1;
    std::atomic<float>* layerOverRestParam = nullptr;
    struct MixedBackup { juce::Uuid id; progression::RhythmPattern rhythm; progression::ArpMode arpMode; double arpRateBeats; double arpGate; };
    std::vector<MixedBackup> mixedBackup;   // message thread only

    std::atomic<int> layerSeed { 1 };
    std::atomic<bool> layerDirty { true };
    std::atomic<juce::uint32> layerKey { 0 };           // what the last-built layer was made from
    std::atomic<juce::uint32> layerBuiltRevision { 0 };
    juce::uint32 computeLayerKey() const noexcept;
    std::atomic<float>* metroOnParam = nullptr;
    std::atomic<float>* metroSoundParam = nullptr;
    std::atomic<float>* metroVolParam = nullptr;
    std::atomic<float>* metroCountInParam = nullptr;
    std::atomic<float>* drumsOnParam = nullptr;
    std::atomic<float>* drumPatternParam = nullptr;
    std::atomic<float>* drumKitParam = nullptr;
    std::atomic<float>* drumSwingParam = nullptr;
    std::atomic<float>* drumVolParam = nullptr;
    std::atomic<float>* drumFillParam = nullptr;
    std::atomic<float>* drumMidiParam = nullptr;
    std::atomic<float>* drumHumanParam = nullptr;
    std::atomic<float>* drumDensityParam = nullptr;
    std::atomic<float>* drumFillEveryParam = nullptr;

    // Audio-thread-only: was the sequencer following the host last block?
    std::atomic<bool> tempoDetected { false };   // the host tempo is read once, for a fresh instance
    std::atomic<float> detectedTempo { 0.0f };
    void detectHostTempoOnce() noexcept;
    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String& parameterID, float) override;
    int retunedKey = 0, retunedScale = 0;   // the key/scale the timeline chords currently belong to
    std::atomic<bool> keyScaleDirty { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomeChordsAudioProcessor)
};
