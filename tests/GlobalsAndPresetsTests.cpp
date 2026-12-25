#include "MusicTheory/ColorChords.h"
#include "MusicTheory/Presets.h"
#include "Progression/PlaybackSettings.h"
#include "Progression/ProgressionModel.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <set>

using namespace musictheory;

TEST_CASE ("The real-time colour-chord lookup matches the display palette", "[colour][rt]")
{
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        for (int s = 0; s < numScaleTypes; ++s)
        {
            const auto scale = static_cast<ScaleType> (s);
            const auto palette = buildColorChords (tonic, scale);

            REQUIRE (numColorChords (scale) == static_cast<int> (palette.size()));

            for (int i = 0; i < static_cast<int> (palette.size()); ++i)
            {
                const auto shape = colorChordShape (i, tonic, scale);
                const auto& expected = palette[static_cast<size_t> (i)].shape;

                CHECK (shape.rootPitchClass == expected.rootPitchClass);
                CHECK (shape.toneCount == expected.toneCount);
                CHECK (shape.semitoneOffsets == expected.semitoneOffsets);
                CHECK (palette[static_cast<size_t> (i)].rootName.isNotEmpty());
                CHECK (palette[static_cast<size_t> (i)].chordName.startsWith (palette[static_cast<size_t> (i)].rootName));
            }
        }
    }

    SECTION ("out-of-range index falls back to the tonic triad")
    {
        const auto shape = colorChordShape (99, 5, ScaleType::Major);
        CHECK (shape.rootPitchClass == 5);
        CHECK (shape.toneCount == 3);
    }
}

TEST_CASE ("There are plenty of presets, in sensible groups", "[presets]")
{
    const auto& presets = getAllPresets();
    CHECK (presets.size() >= 25);

    std::set<std::string> names;
    std::set<std::string> categories;

    for (const auto& p : presets)
    {
        CHECK (p.name.isNotEmpty());
        CHECK (p.category.isNotEmpty());
        CHECK (! p.chords.empty());

        names.insert (p.name.toStdString());
        categories.insert (p.category.toStdString());
    }

    CHECK (names.size() == presets.size());   // no duplicate names
    CHECK (categories.size() >= 4);
}

TEST_CASE ("Every preset builds valid, gap-free progressions wherever it is offered", "[presets]")
{
    for (const auto& preset : getAllPresets())
    {
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            for (int s = 0; s < numScaleTypes; ++s)
            {
                const auto scale = static_cast<ScaleType> (s);

                if (! presetSuitsScale (preset, scale))
                    continue;

                const auto model = buildProgressionFromPreset (preset, tonic, scale, 4.0);

                // Short scales (pentatonics) may drop out-of-range degrees, but never produce nothing.
                CHECK (model.size() > 0);

                for (int i = 0; i + 1 < model.size(); ++i)
                    CHECK (model.getEvent (i).endBeats() == model.getEvent (i + 1).startBeats);
            }
        }
    }
}

TEST_CASE ("Major keys get major presets, minor keys get minor ones", "[presets]")
{
    CHECK (presetSideForScale (ScaleType::Major) == PresetSide::Major);
    CHECK (presetSideForScale (ScaleType::Mixolydian) == PresetSide::Major);
    CHECK (presetSideForScale (ScaleType::NaturalMinor) == PresetSide::Minor);
    CHECK (presetSideForScale (ScaleType::Dorian) == PresetSide::Minor);

    int majorOffered = 0, minorOffered = 0;
    for (const auto& p : getAllPresets())
    {
        majorOffered += presetSuitsScale (p, ScaleType::Major) ? 1 : 0;
        minorOffered += presetSuitsScale (p, ScaleType::NaturalMinor) ? 1 : 0;
    }

    CHECK (majorOffered >= 15);
    CHECK (minorOffered >= 8);
}

TEST_CASE ("Jazz presets carry their seventh chords", "[presets]")
{
    const PresetDefinition* iiVI = nullptr;

    for (const auto& p : getAllPresets())
        if (p.name.startsWith ("ii7 - V7 - Imaj7"))
            iiVI = &p;

    REQUIRE (iiVI != nullptr);

    const auto model = buildProgressionFromPreset (*iiVI, 0, ScaleType::Major, 4.0);
    REQUIRE (model.size() == 3);
    CHECK (model.getEvent (0).rootPitchClass == 2);    // Dm7
    CHECK (model.getEvent (0).extension == Extension::MinorSeventh);
    CHECK (model.getEvent (1).rootPitchClass == 7);    // G7
    CHECK (model.getEvent (1).extension == Extension::MinorSeventh);
    CHECK (model.getEvent (2).rootPitchClass == 0);    // Cmaj7
    CHECK (model.getEvent (2).extension == Extension::MajorSeventh);
}

TEST_CASE ("Global playback settings stamp every chord", "[playback]")
{
    using namespace progression;

    SECTION ("choice indices map to values and clamp")
    {
        const auto s = PlaybackSettings::fromChoices (7, 2, 2, 0, 3);
        CHECK (s.rhythm == RhythmPattern::Arpeggio);
        CHECK (s.bassMode == BassMode::Fifth);
        CHECK (s.arpMode == ArpMode::UpDown);
        CHECK (s.arpRateBeats == 1.0);
        CHECK (s.arpGate == 1.0);

        const auto clamped = PlaybackSettings::fromChoices (-4, 99, 99, 99, -1);
        CHECK (clamped.rhythm == RhythmPattern::Sustained);
        CHECK (clamped.bassMode == BassMode::InversionBass);
        CHECK (clamped.arpMode == ArpMode::Random);
        CHECK (clamped.arpRateBeats == 0.125);
        CHECK (clamped.arpGate == 0.25);
    }

    SECTION ("applyTo / matches round trip")
    {
        const auto s = PlaybackSettings::fromChoices (3, 1, 1, 1, 1);
        ChordEvent e;
        CHECK (! s.matches (e));
        s.applyTo (e);
        CHECK (s.matches (e));
        CHECK (e.rhythm == RhythmPattern::Quarter);
        CHECK (e.arpRateBeats == 0.5);
    }
}

TEST_CASE ("findFreeStart keeps dropped chords off existing ones", "[model][drop]")
{
    using namespace progression;

    ProgressionModel model;
    ChordEvent a; a.startBeats = 0.0; a.lengthBeats = 4.0;
    ChordEvent b; b.startBeats = 4.0; b.lengthBeats = 4.0;
    const auto idA = model.addEvent (a);
    model.addEvent (b);

    CHECK (model.findFreeStart (8.0, 4.0) == 8.0);        // free space
    CHECK (model.findFreeStart (1.0, 4.0) == 8.0);        // lands on A and B -> pushed past both
    CHECK (model.findFreeStart (-3.0, 2.0) == 8.0);       // negative clamps to 0, then pushed
    CHECK (model.findFreeStart (4.0, 4.0) == 8.0);
    CHECK (model.findFreeStart (0.0, 4.0, { idA }) == 0.0);   // A is being moved, B starts at 4: 0..4 is free
    CHECK (model.findFreeStart (2.0, 4.0, { idA }) == 8.0);   // 2..6 hits B
}

TEST_CASE ("Presets are grouped by mood, popular and simple first", "[presets]")
{
    const auto& presets = getAllPresets();
    const auto& moods = getPresetCategories();

    for (const char* wanted : { "Happy", "Sad", "Nostalgic", "Mysterious", "Romantic", "Epic", "Tense", "Relaxing", "Dreamy" })
        CHECK (std::find (moods.begin(), moods.end(), juce::String (wanted)) != moods.end());

    CHECK (presets.size() >= 90);
    for (const auto& p : presets)
        CHECK ((p.category != "Basics" && p.category != "Rests"));

    int lastMood = -1;
    for (size_t i = 0; i < presets.size(); ++i)
    {
        const int mood = static_cast<int> (std::find (moods.begin(), moods.end(), presets[i].category) - moods.begin());
        REQUIRE (mood < static_cast<int> (moods.size()));
        CHECK (mood >= lastMood);

        if (i > 0 && presets[i - 1].category == presets[i].category)
        {
            CHECK (presets[i - 1].popularity >= presets[i].popularity);
            if (presets[i - 1].popularity == presets[i].popularity)
                CHECK (presets[i - 1].complexity <= presets[i].complexity);
        }

        lastMood = mood;
    }
}

TEST_CASE ("Key awareness understands every scale", "[presets]")
{
    // Dorian gets Dorian music, not natural-minor music.
    auto find = [] (const char* name) -> const PresetDefinition&
    {
        for (const auto& p : getAllPresets())
            if (p.name.startsWith (name))
                return p;
        FAIL ("preset not found: " << name);
        return getAllPresets()[0];
    };

    CHECK (presetSuitsScale (find ("i - IV  ("), ScaleType::Dorian));
    CHECK (! presetSuitsScale (find ("i - IV  ("), ScaleType::NaturalMinor));
    CHECK (presetSuitsScale (find ("I - bVII - IV - I  ("), ScaleType::Mixolydian));
    CHECK (presetSuitsScale (find ("I - bVII - IV - I  ("), ScaleType::Major));   // written for it (borrowed chord)
    CHECK (! presetSuitsScale (find ("I - V - vi - IV"), ScaleType::Mixolydian));
    CHECK (! presetSuitsScale (find ("I - V - vi - IV"), ScaleType::Lydian));
    CHECK (presetSuitsScale (find ("I - V - vi - IV"), ScaleType::MajorPentatonic));
    CHECK (presetSuitsScale (find ("i - iv - V - i"), ScaleType::HarmonicMinor));
    CHECK (presetSuitsScale (find ("i - bII - bIII - bII"), ScaleType::Phrygian));
    CHECK (! presetSuitsScale (find ("i - bII - bIII - bII"), ScaleType::Major));
    CHECK (presetSuitsScale (find ("12-bar blues"), ScaleType::Blues));
    CHECK (presetSuitsScale (find ("Imaj7 - II"), ScaleType::Lydian));

    // Every scale and every mood family still has something to offer, and key-aware off offers everything.
    for (int s = 0; s < numScaleTypes; ++s)
    {
        const auto scale = static_cast<ScaleType> (s);
        int offered = 0;
        for (const auto& p : getAllPresets())
        {
            offered += presetIsOffered (p, scale, true) ? 1 : 0;
            CHECK (presetIsOffered (p, scale, false));
        }
        CHECK (offered >= 2);
    }
}

TEST_CASE ("Preset chords are the tonic plus the preset's own intervals", "[presets]")
{
    for (const auto& p : getAllPresets())
    {
        if (p.name.startsWith ("I - V - vi - IV"))
        {
            const auto m = buildProgressionFromPreset (p, 2, ScaleType::Major, 4.0);   // D major
            REQUIRE (m.size() == 4);
            CHECK (m.getEvent (0).scaleDegree == 0);
            CHECK (m.getEvent (2).scaleDegree == 5);
        }
        if (p.name.startsWith ("I - bVII - IV - I  ("))
        {
            const auto m = buildProgressionFromPreset (p, 0, ScaleType::Major, 4.0);
            CHECK (m.getEvent (1).rootPitchClass == 10);   // Bb
            CHECK (m.getEvent (1).scaleDegree == -1);      // borrowed: not a degree of C major
        }
    }
}

TEST_CASE ("Popular-in-this-key list is specific to the scale and best first", "[presets]")
{
    for (int s = 0; s < numScaleTypes; ++s)
    {
        const auto scale = static_cast<ScaleType> (s);
        const auto list = popularPresetsForScale (scale);
        CHECK (list.size() <= 10);

        for (const int i : list)
            CHECK (presetSuitsScale (getAllPresets()[static_cast<size_t> (i)], scale));
    }

    const auto major = popularPresetsForScale (ScaleType::Major);
    REQUIRE (major.size() == 10);
    CHECK (getAllPresets()[static_cast<size_t> (major[0])].name.startsWith ("I - V - vi - IV"));

    // Dorian's list leads with Dorian-written progressions.
    const auto dorian = popularPresetsForScale (ScaleType::Dorian);
    REQUIRE (! dorian.empty());
    CHECK ((getAllPresets()[static_cast<size_t> (dorian[0])].homeScales & scaleBit (ScaleType::Dorian)) != 0);
}

TEST_CASE ("Adapted presets keep one level, change length where the preset says so", "[presets]")
{
    for (const auto scale : { ScaleType::Major, ScaleType::NaturalMinor, ScaleType::Dorian })
        for (const int tonic : { 0, 3, 6, 9, 11 })
            for (const auto& p : getAllPresets())
            {
                if (! presetSuitsScale (p, scale))
                    continue;

                const auto plain = buildProgressionFromPreset (p, tonic, scale, 4.0, false).getEvents();
                const auto adapted = buildProgressionFromPreset (p, tonic, scale, 4.0, true).getEvents();
                REQUIRE (plain.size() == adapted.size());

                for (size_t i = 0; i < adapted.size(); ++i)
                {
                    CHECK (adapted[i].rootPitchClass == plain[i].rootPitchClass);   // same chords
                    CHECK (adapted[i].quality == plain[i].quality);
                    CHECK (adapted[i].octaveOffset == 0);   // voicing is left to Smooth voicing
                    CHECK (adapted[i].bassMode == progression::BassMode::InversionBass);
                    CHECK (plain[i].octaveOffset == 0);
                    CHECK (plain[i].bassMode == progression::BassMode::InversionBass);
                }
            }

    // ii-V-I gets its two-beat turnaround chords only when adapted
    for (const auto& p : getAllPresets())
        if (p.name.startsWith ("ii7 - V7 - Imaj7"))
        {
            const auto plain = buildProgressionFromPreset (p, 0, ScaleType::Major, 4.0, false).getEvents();
            const auto adapted = buildProgressionFromPreset (p, 0, ScaleType::Major, 4.0, true).getEvents();
            CHECK (plain[0].lengthBeats == 4.0);
            CHECK (adapted[0].lengthBeats == 2.0);
            CHECK (adapted[2].lengthBeats == 4.0);
        }
}

TEST_CASE ("Every preset carries a note in brackets, and the famous songs are spelled right", "[presets]")
{
    using namespace musictheory;
    const auto& presets = getAllPresets();
    const auto named = [&] (const char* text) -> const PresetDefinition&
    {
        for (const auto& p : presets)
            if (p.name.contains (text))
                return p;
        FAIL ("missing preset " << text);
        return presets.front();
    };

    for (const auto& p : presets)
    {
        INFO (p.name);
        CHECK (p.name.contains ("  ("));
    }

    // Hotel California in C minor-ish offsets: i  V  bVII  IV  bVI  bIII  iv  V
    const auto& hotel = named ("Hotel California");
    REQUIRE (hotel.chords.size() == 8);
    const int expected[] = { 0, 7, 10, 5, 8, 3, 5, 7 };
    for (size_t i = 0; i < 8; ++i)
        CHECK (hotel.chords[i].rootOffset == expected[i]);
    CHECK (hotel.chords[0].quality == ChordQuality::Minor);
    CHECK (hotel.chords[1].quality == ChordQuality::Major);
    CHECK (hotel.chords[6].quality == ChordQuality::Minor);

    // Fly Me to the Moon: vi7 ii7 V7 Imaj7 IVmaj7 viim7b5 III7 vi7
    const auto& fly = named ("Fly Me to the Moon");
    REQUIRE (fly.chords.size() == 8);
    CHECK (fly.chords[5].quality == ChordQuality::Diminished);
    CHECK (fly.chords[5].rootOffset == 11);
    CHECK (fly.chords[6].rootOffset == 4);
    CHECK (fly.chords[6].extension == Extension::MinorSeventh);   // a dominant 7th

    CHECK (named ("Hallelujah").chords.size() == 8);
    CHECK (named ("House of the Rising Sun").chords.size() == 8);
    CHECK (presets.size() >= 100);
}

TEST_CASE ("Older files with an Off arpeggio direction load as Up", "[arp]")
{
    using namespace progression;
    ChordEvent e;
    e.arpMode = ArpMode::Random;
    auto tree = e.toValueTree();
    CHECK (ChordEvent::fromValueTree (tree).arpMode == ArpMode::Random);

    juce::ValueTree legacy ("EVENT");
    legacy.setProperty ("arpMode", 0, nullptr);   // old numbering: Off
    CHECK (ChordEvent::fromValueTree (legacy).arpMode == ArpMode::Up);
    legacy.setProperty ("arpMode", 3, nullptr);   // old numbering: Up/Down
    CHECK (ChordEvent::fromValueTree (legacy).arpMode == ArpMode::UpDown);
}
