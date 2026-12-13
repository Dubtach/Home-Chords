#pragma once

#include "../Progression/ChordEvent.h"
#include <vector>

// =============================================================================
// The Layer: a second voice that plays above the chords, following them.
// It is generated (not hand-edited): from each chord's notes, a style, a rate,
// an octave, a density and a seed ("new variation" just changes the seed).
// Pure function -- the same input always gives the same notes -- so playback,
// the timeline lane and the MIDI export all agree.
// =============================================================================

namespace layer
{
    enum Style { TopNote = 0, ArpUp, ArpDown, PingPong, Random, Stabs, numStyles };
    enum Rate  { Quarter = 0, Eighth, Sixteenth, EighthTriplet, numRates };

    const char* styleName (int style) noexcept;
    const char* rateName (int rate) noexcept;
    double rateBeats (int rate) noexcept;

    struct Settings
    {
        bool on = false;
        int style = ArpUp;
        int rate = Eighth;
        int octave = 1;        // 0..3: how far above the chord's top note the layer sits
        int gatePercent = 60;  // 10..100
        int densityPercent = 80;   // 10..100: how many of the steps actually play
        int velocity = 80;     // 1..127
        int seed = 1;

        bool operator== (const Settings& o) const noexcept
        {
            return on == o.on && style == o.style && rate == o.rate && octave == o.octave && gatePercent == o.gatePercent
                && densityPercent == o.densityPercent && velocity == o.velocity && seed == o.seed;
        }
    };

    struct Note
    {
        double start = 0.0;    // absolute beats
        double length = 0.0;
        int pitch = 60;
        int velocity = 80;
    };

    // `voiced[i]` = the notes (ascending) that events[i] sounds. Disabled events (rests, muted chords)
    // get no layer notes. Result is sorted by start.
    std::vector<Note> generate (const std::vector<progression::ChordEvent>& events,
                                const std::vector<std::vector<int>>& voiced, const Settings& settings);
}
