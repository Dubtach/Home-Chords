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
    inline constexpr int numGrooves = 50;       // the first 9 are the original grooves (order never changes)
    inline constexpr int numCategories = 11;
    inline constexpr int grooveCapacity = 64;   // room to grow without ever moving "None"
    inline constexpr int noneIndex = grooveCapacity;   // the GROOVE_STYLE value that means "no groove"
    inline constexpr int numAmounts = 3;   // Subtle, Medium, Wild

    const char* grooveName (int index) noexcept;
    const char* amountName (int index) noexcept;
    const char* categoryName (int index) noexcept;

    // What the menu shows about a groove.
    struct Info { int category; const char* note; int popularity /* 1..5 */; bool advanced; double patternBeats; const char* drum /* drum pattern that fits it */; };
    Info info (int index) noexcept;

    // The continuous controls of the Groove options panel. Defaults = the groove as written.
    struct Options
    {
        float amount = 0.5f;        // 0..1: 0 light touch, ~0.5 as written, 1 wild extras
        float swing = 0.0f;         // 0..1: off-beat eighths pushed toward a triplet feel
        float humanize = 0.5f;      // 0..1: 0.5 = the groove's own humanize, 0 none, 1 double
        int bass = 0;               // 0 the groove's own, 1 root, 2 third, 3 fifth
        int fillBars = 0;           // 0 off, otherwise a quick run before every N-th bar line
        double beatsPerBar = 4.0;
        bool matchTimeSig = false;  // stretch/squeeze the pattern to fit beatsPerBar
    };

    std::vector<progression::ChordEvent> apply (const std::vector<progression::ChordEvent>& source,
                                                int grooveIndex, const Options& options, juce::uint32 seed,
                                                const std::vector<juce::Uuid>& onlyIds = {});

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
