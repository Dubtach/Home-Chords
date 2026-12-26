#pragma once

#include "DrumSynth.h"

// =============================================================================
// The built-in drum patterns: one bar of 16th-note steps per instrument row.
// '.' = rest, 'o' = ghost, 'x' = normal, 'X' = accent. Every pattern is written for
// one time signature (its rows are exactly that many steps: 16 for 4/4, 12 for 3/4 and
// 6/8, 14 for 7/8 ...). A pattern played in a bar of another length is simply cut
// or left silent at the end, so the old four-beat patterns still work in any bar.
// Pure data + lookups, shared by the audio engine, the timeline's hit lane and the tests.
// The table is generated (see gen_patterns.py): the first sixteen never change order.
// =============================================================================

namespace drums
{
    inline constexpr int numPatterns = 111;
    inline constexpr int stepsPer4Beats = 16;
    inline constexpr int numRows = 7;   // Kick, Snare, Hat, Open hat, Clap, Rim/perc, Tom/conga

    struct Pattern
    {
        const char* name;
        const char* category;
        const char* sig;          // "4/4", "3/4", "6/8", "7/8" ...
        int popularity;           // 1..5 (5 = everyone's go-to)
        const char* note;
        const char* rows[numRows];   // K, S, H, O, C, R, T -- each exactly one bar of steps
    };

    const Pattern& pattern (int index) noexcept;

    inline constexpr Sound rowSound[numRows] = { Sound::Kick, Sound::Snare, Sound::HatClosed, Sound::HatOpen, Sound::Clap, Sound::Rim, Sound::Tom };

    // Steps in the pattern's own bar, and the index of its time signature in timesig::info().
    int patternSteps (int patternIndex) noexcept;
    int patternSigIndex (int patternIndex) noexcept;

    // 0 = no hit, otherwise velocity 1..127.
    int hitVelocity (int patternIndex, int row, int step) noexcept;

    // Steps (16ths) in one bar of `beatsPerBar` quarter-note beats (4 -> 16, 3 -> 12, 7/8 = 3.5 -> 14).
    inline int stepsPerBar (double beatsPerBar) noexcept { return juce::jmax (4, static_cast<int> (std::lround (beatsPerBar * 4.0))); }

    // The fill that replaces the last 4 steps of a fill bar. 0 = no hit.
    int fillVelocity (int row, int stepFromEnd /* 0..3, 0 = first of the four */) noexcept;

    // General MIDI percussion note for a row (for the optional MIDI-out on channel 10).
    int gmNote (int row) noexcept;
}
