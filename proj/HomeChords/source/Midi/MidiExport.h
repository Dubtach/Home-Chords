#pragma once

#include "../Layer/LayerEngine.h"
#include "../Progression/ProgressionModel.h"
#include "../Drums/RhythmEngine.h"
#include "../MusicTheory/MusicTheoryTypes.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

// =============================================================================
// Standard MIDI file export of a progression.
//
// Rather than re-implementing rhythm patterns, strums, arpeggios, bass
// handling, voicing and humanization a second time, the progression is
// rendered offline through the real SequencePlayer -- so the file contains
// exactly the notes the plugin plays, to the sample, then converted to ticks.
//
// Message-thread only (it allocates). Format 1: track 0 = tempo/time
// signature, then one track per part: Chords, Melody (when it has its own
// channel) and Drums (when the drums are on), so a DAW shows them separately.
// =============================================================================

namespace midiexport
{
    struct ExportSettings
    {
        double bpm = 120.0;
        int timeSigNumerator = 0;     // 0 = use beatsPerBar over 4
    int timeSigDenominator = 4;
    int beatsPerBar = 4;                                   // time signature numerator (quarter-note beats)
        int rootOctaveOffset = 0;                              // the plugin's OCTAVE setting
        musictheory::VoicingStyle voicing = musictheory::VoicingStyle::Close;
        int keyTonic = 0;                                      // the key's tonic pitch class (roots climb from it without Smooth)
        bool autoInversion = false;                            // voice-lead between consecutive chords, as the plugin does
        float humanizeTimingMs = 0.0f;
        float humanizeVelocity = 0.0f;
        int midiChannel = 1;                                   // 1-16
        int melodyChannel = 0;                                 // 0 = the melody shares the chords' channel; 1-16 = its own
        layer::Settings layer;                                 // the Layer (second voice), exported with the chords
        bool exportDrums = false;                              // a "Drums" track (channel 10, General MIDI notes) from the drum loop
        drums::RhythmSettings drumSettings;
    };

    inline constexpr int ticksPerQuarterNote = 960;

    // An empty progression yields a valid file with only the tempo track.
    juce::MidiFile buildMidiFile (const progression::ProgressionModel& model, const ExportSettings& settings);

    // Writes `midiFile` to `destination`, replacing any existing file.
    bool writeMidiFile (const juce::MidiFile& midiFile, const juce::File& destination);
}
