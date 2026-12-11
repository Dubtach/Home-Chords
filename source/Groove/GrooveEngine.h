#pragma once

#include "../Progression/ChordEvent.h"
#include <vector>

// =============================================================================
// "Groove": rewrites a progression into a catchier one. Every chord is cut into
// slices following a groove template (a short repeating rhythmic figure); each
// slice is the same chord with its own length, rhythm, arp and bass note, and a
// slice can also be a rest. The result is an ordinary list of chord events --
// the timeline, playback and MIDI export treat it exactly like hand-made ones --
// so the caller applies it as one undo step.
//
// Pure functions (no JUCE UI, no globals): deterministic for a given seed, which
// is what lets the tests pin them down and "New variation" simply pass a new seed.
// =============================================================================

namespace groove
{
    inline constexpr int numGrooves = 9;
    inline constexpr int numAmounts = 3;   // Subtle, Medium, Wild

    const char* grooveName (int index) noexcept;
    const char* amountName (int index) noexcept;

    // Rewrites `source` (chords in timeline order, any layout). Chords whose id is
    // not in `onlyIds` are copied through unchanged when `onlyIds` is non-empty.
    // The first slice of a chord keeps the chord's id; the others get new ids.
    // The result is packed gap-free from beat 0, in time order.
    //   amount 0 Subtle : a light touch -- most slices stay sustained, few changes
    //   amount 1 Medium : the groove as written
    //   amount 2 Wild   : the groove plus random extra chops, bass swaps and arps
    std::vector<progression::ChordEvent> apply (const std::vector<progression::ChordEvent>& source,
                                                int grooveIndex, int amount, juce::uint32 seed,
                                                const std::vector<juce::Uuid>& onlyIds = {});
}
