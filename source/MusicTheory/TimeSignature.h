#pragma once

#include <juce_core/juce_core.h>

// =============================================================================
// The time signatures the plugin offers. Everything in the sequencer counts in
// quarter-note beats, so a bar of 6/8 is 3 of them and a bar of 7/8 is 3.5.
// Listed in order (2/4 ... 12/8); 4/4 is the default. Saved projects older than
// the "timeSigLib" marker used a different order: see timesig::fromLegacyIndex.
// =============================================================================

namespace timesig
{
    struct Info
    {
        const char* name;        // "4/4"
        int numerator;           // for the MIDI file
        int denominator;
        double beats;            // quarter-note beats per bar
        double clickBeats;       // metronome click spacing, in quarter-note beats
        const char* feel;        // short description for the menu
    };

    inline constexpr int count = 11;

    inline constexpr int defaultIndex = 2;   // 4/4

    // Projects saved before the list was put in order: 4/4, 3/4, 6/8, 2/4, 5/4, 6/4, 7/4, 12/8, 9/8, 7/8, 5/8.
    inline int fromLegacyIndex (int oldIndex) noexcept
    {
        static constexpr int map[count] = { 2, 1, 7, 0, 3, 4, 5, 10, 9, 8, 6 };
        return oldIndex >= 0 && oldIndex < count ? map[oldIndex] : defaultIndex;
    }

    inline const Info& info (int index) noexcept
    {
        static const Info table[count] = {
            { "2/4",  2,  4, 2.0, 1.0, "2 beats a bar: polka, march" },
            { "3/4",  3,  4, 3.0, 1.0, "3 beats a bar: waltz, folk ballad" },
            { "4/4",  4,  4, 4.0, 1.0, "4 beats a bar: pop, rock, hip-hop, dance" },
            { "5/4",  5,  4, 5.0, 1.0, "5 beats (3+2): Take Five" },
            { "6/4",  6,  4, 6.0, 1.0, "6 beats a bar: slow rock, hymns" },
            { "7/4",  7,  4, 7.0, 1.0, "7 beats (4+3): prog rock, Money" },
            { "5/8",  5,  8, 2.5, 0.5, "5 eighths (3+2): quirky, Balkan" },
            { "6/8",  6,  8, 3.0, 1.0, "2 rolling beats of three: ballads, folk" },
            { "7/8",  7,  8, 3.5, 0.5, "7 eighths (2+2+3): Balkan, prog" },
            { "9/8",  9,  8, 4.5, 1.5, "3 beats of three: Blue Rondo" },
            { "12/8", 12, 8, 6.0, 1.5, "4 beats of three: slow blues, soul" }
        };
        return table[juce::jlimit (0, count - 1, index)];
    }

    inline juce::StringArray names()
    {
        juce::StringArray a;
        for (int i = 0; i < count; ++i) a.add (info (i).name);
        return a;
    }
}
