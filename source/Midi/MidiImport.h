#pragma once

#include "../Progression/ChordEvent.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <vector>

// =============================================================================
// Turns a standard MIDI file into plugin chords.
//
// The notes of every melodic track are laid on a quarter-beat grid; wherever the set of sounding pitch classes
// changes (ignoring blips shorter than a beat) a new chord starts, and its name is the best fit among triads,
// sus chords and the 6 / 7 / maj7 / add9 extensions. The drum channel is ignored.
// Message-thread only (it allocates).
// =============================================================================

namespace midiimport
{
    struct Result
    {
        std::vector<progression::ChordEvent> chords;
        double lengthBeats = 0.0;
        int noteCount = 0;
        bool truncated = false;
        juce::String error;          // not empty: nothing could be read
    };

    constexpr int maxChords = 256;

    // beatsPerBar: the first bar of the song starts at beat 0 (a file that starts later is moved back whole bars).
    Result importFile (const juce::File& file, double beatsPerBar);
    Result importMidi (const juce::MidiFile& midi, double beatsPerBar);
}
