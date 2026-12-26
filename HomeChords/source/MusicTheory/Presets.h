#pragma once

#include "MusicTheoryEngine.h"
#include "../Progression/ProgressionModel.h"
#include <vector>

// =============================================================================
// Named progression templates (spec section 19), applied scale-aware: "I-V-
// vi-IV" in D Major becomes D-A-Bm-G by looking up each roman numeral's
// actual chord in the current Key/Scale, never by transposing fixed note
// names. Message-thread only (builds a ProgressionModel, which owns
// juce::String-bearing/allocating data).
//
// Presets are grouped by category and tagged with the kind of key they suit
// (major-sounding, minor-sounding, or either), so the editor can offer only
// the ones that make musical sense for the current scale.
// =============================================================================

namespace musictheory
{
    enum class PresetSide
    {
        Any = 0,
        Major,
        Minor
    };

    // One chord of a preset, written the way a musician writes it: a root as a number of semitones above the
    // key's tonic, a quality and an optional 4th tone. So "bVII" is { 10, Major } and "ii7" is { 2, Minor, MinorSeventh }.
    struct PresetChord
    {
        int rootOffset = 0;                       // semitones above the tonic, 0..11 (ignored for a rest)
        ChordQuality quality = ChordQuality::Major;
        Extension extension = Extension::None;
        bool rest = false;                        // a silent block of the same length
        float lengthFactor = 1.0f;                // relative length (0.5 = half a bar); used when the preset is adapted
    };

    // Bit helpers for PresetDefinition::homeScales.
    constexpr unsigned scaleBit (ScaleType s) noexcept { return 1u << static_cast<unsigned> (s); }

    struct PresetDefinition
    {
        juce::String name;
        juce::String category;               // the mood: "Happy", "Sad", "Dreamy", ...
        std::vector<PresetChord> chords;
        int popularity = 50;                 // 1..100, higher = more widely used; sorts the top of each mood
        int complexity = 1;                  // 1..5: 1-2 easy, 3 medium, 4-5 advanced; sorts the bottom of each mood
        unsigned homeScales = 0;             // scales this progression is written for (its borrowed chords are fine there)
        bool blues = false;                  // a blues-idiom progression: also offered for Blues and the pentatonic scales
        double barFraction = 0.0;            // 0 = one bar; otherwise each block is this fraction of the bar (follows the time signature)

        std::vector<int> degreesInKey() const;   // the chord roots as semitone offsets (-1 for a rest), for display/tests
        juce::String complexityLabel() const;    // "Easy", "Medium" or "Advanced"
    };

    // Every preset: grouped by mood in menu order, and inside each mood the most popular and simplest first,
    // the rarer and more complex ones at the bottom.
    const std::vector<PresetDefinition>& getAllPresets();

    // The moods, in menu order.
    const std::vector<juce::String>& getPresetCategories();

    // Which side of the major/minor divide a scale sits on (by its own
    // third; the pentatonics and blues are classified by their character).
    PresetSide presetSideForScale (ScaleType scale) noexcept;

    // The pitch classes (bit n = n semitones above the tonic) a scale uses. The pentatonics and blues are
    // read through their parent key (what you'd actually play chords from).
    unsigned scalePitchMask (ScaleType scale) noexcept;

    // True if every note of every chord of `preset` belongs to `scale` (a rest always fits).
    bool presetFitsScaleNotes (const PresetDefinition& preset, ScaleType scale) noexcept;

    // True if `preset` works in `scale`: it is written for that scale (or its minor/major key family), or all of
    // its chord tones are notes of the scale. This is the "understands key & scale" test.
    bool presetSuitsScale (const PresetDefinition& preset, ScaleType scale) noexcept;

    // What the menus use: with `keyAware` only the presets that suit the scale, otherwise everything.
    bool presetIsOffered (const PresetDefinition& preset, ScaleType scale, bool keyAware) noexcept;

    // The special "Popular in <key> <scale>" list: indices into getAllPresets(), best first. Progressions written for
    // exactly this scale rank above ones that merely fit it, then by popularity (a preset that is not popular
    // enough never makes the list).
    std::vector<int> popularPresetsForScale (ScaleType scale, size_t maxCount = 10);

    // Builds a fresh ProgressionModel from a preset in the given Key/Scale: each chord is the tonic plus the
    // preset's own interval, back to back from beat 0, `beatsPerChord` long (a preset may set its own fraction).
    // A chord that is a real degree of the current scale carries that degree (so hints work); borrowed or
    // altered chords carry -1 like any colour chord.
    //
    // With `adapt` the preset's own chord lengths are used (ii-V turnarounds, passing chords are half length).
    // (Octave and bass note are left to Smooth voicing.)
    progression::ProgressionModel buildProgressionFromPreset (const PresetDefinition& preset, int tonicPitchClass,
                                                               ScaleType scale, double beatsPerChord = 4.0,
                                                               bool adapt = false);
}
