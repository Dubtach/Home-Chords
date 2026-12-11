#pragma once

#include "DrumSynth.h"

// =============================================================================
// The built-in drum patterns: one bar of 16th-note steps per instrument row.
// '.' = rest, 'o' = ghost, 'x' = normal, 'X' = accent. A bar of 3 beats (3/4, 6/8)
// plays the first 12 steps. Pure data + lookups, shared by the audio engine, the
// timeline's hit lane and the tests.
// =============================================================================

namespace drums
{
    inline constexpr int numPatterns = 16;
    inline constexpr int stepsPer4Beats = 16;
    inline constexpr int numRows = 6;   // Kick, Snare, Hat, Open hat, Clap, Rim/perc

    struct Pattern
    {
        const char* name;
        const char* category;
        const char* rows[numRows];   // K, S, H, O, C, R -- each 16 chars
    };

    const Pattern& pattern (int index) noexcept;

    inline constexpr Sound rowSound[numRows] = { Sound::Kick, Sound::Snare, Sound::HatClosed, Sound::HatOpen, Sound::Clap, Sound::Rim };

    // 0 = no hit, otherwise velocity 1..127.
    int hitVelocity (int patternIndex, int row, int step) noexcept;

    // Steps in one bar for a bar of `beatsPerBar` beats (4 -> 16, 3 -> 12).
    inline int stepsPerBar (double beatsPerBar) noexcept { return beatsPerBar >= 3.5 ? 16 : 12; }

    // The fill that replaces the last 4 steps of every 4th bar. 0 = no hit.
    int fillVelocity (int row, int stepFromEnd /* 0..3, 0 = first of the four */) noexcept;

    // General MIDI percussion note for a row (for the optional MIDI-out on channel 10).
    int gmNote (int row) noexcept;
}
