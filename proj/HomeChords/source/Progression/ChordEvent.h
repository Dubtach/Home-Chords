#pragma once

#include "../MusicTheory/MusicTheoryTypes.h"
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>   // juce::ValueTree

// =============================================================================
// One entry in a chord progression: which chord, where, for how long, and
// how it's played back (rhythm, arpeggiator, bass).
// =============================================================================

namespace progression
{
    // How a chord's notes are spread across its duration.
    enum class RhythmPattern
    {
        Sustained = 0,   // one Note On at the start, held for the full duration
        Whole,
        Half,
        Quarter,
        Eighth,
        Sixteenth,
        Strum,           // notes staggered slightly, low to high, then sustained
        Arpeggio         // see ArpMode/arpRate below
    };

    enum class ArpMode
    {
        Up = 0,
        Down,
        UpDown,
        Random
    };

    // Which chord tone sits in the bass (the lowest sounding note).
    enum class BassMode
    {
        Root = 0,
        Third,
        Fifth,
        InversionBass,   // whatever note the current inversion already puts lowest -- i.e. don't override it
        Custom,          // customBassPitchClass below
        Seventh          // the chord's 7th in the bass (3rd inversion; root position on a plain triad)
    };

    struct ChordEvent
    {
        juce::Uuid id;
        int scaleDegree = 0;
        int rootPitchClass = 0;
        musictheory::ChordQuality quality = musictheory::ChordQuality::Major;
        musictheory::Extension extension = musictheory::Extension::None;
        double startBeats = 0.0;
        double lengthBeats = 4.0;
        int velocity = 100;
        int octaveOffset = 0;         // this chord's own octave shift, on top of the global Octave

        // Per-chord overrides of the voicing / feel controls. A negative value means
        // "follow the global control"; the groove and the footer controls (when chords
        // are selected) write concrete values.
        int spread = -1;              // VoicingStyle index 0..3
        float humanTimeMs = -1.0f;    // 0..50
        float humanVel = -1.0f;       // 0..1 (the Var dial's percentage / 100)
        bool enabled = true;
        bool generated = false;       // part of the copy made by "Generate progression" (hidden again when the box is unticked)
        bool rest = false;            // a silent block (always disabled): takes up time, plays nothing

        RhythmPattern rhythm = RhythmPattern::Sustained;
        ArpMode arpMode = ArpMode::Up;
        double arpRateBeats = 0.25;    // 1/16 note at 0.25 beats/quarter-note-per-beat convention
        double arpGate = 0.8;          // 0-1, fraction of each arp step that's actually held

        BassMode bassMode = BassMode::InversionBass;
        int customBassPitchClass = 0;   // used only when bassMode == Custom

        // Smooth voicing picks the bass note and octave of every chord that is not "modified". A chord is modified
        // when its bass or octave was set by hand or by a groove; Smooth then leaves it alone.
        bool voicingSet = false;
        bool isVoicingModified() const noexcept { return voicingSet || bassMode != BassMode::InversionBass || octaveOffset != 0; }

        double endBeats() const noexcept { return startBeats + lengthBeats; }

        juce::ValueTree toValueTree() const;
        static ChordEvent fromValueTree (const juce::ValueTree& tree);
    };
}
