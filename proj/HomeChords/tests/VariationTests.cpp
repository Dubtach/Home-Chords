#include <catch2/catch_test_macros.hpp>
#include "Progression/Variation.h"

using namespace progression;

static std::vector<ChordEvent> makeProg (int n, int key = 0)
{
    const auto chords = musictheory::buildDiatonicChords (key, musictheory::ScaleType::Major);
    const int degrees[] = { 0, 4, 5, 3, 0, 4, 3, 0 };
    std::vector<ChordEvent> v;
    for (int i = 0; i < n; ++i)
    {
        ChordEvent e;
        const auto& c = chords[static_cast<size_t> (degrees[i % 8])];
        e.rootPitchClass = c.rootPitchClass; e.quality = c.quality; e.scaleDegree = c.scaleDegree;
        e.startBeats = i * 4.0; e.lengthBeats = 4.0;
        v.push_back (e);
    }
    return v;
}

static int changedCount (const std::vector<ChordEvent>& a, const std::vector<ChordEvent>& b)
{
    int n = 0;
    for (size_t i = 0; i < a.size(); ++i)
        n += (a[i].rootPitchClass != b[i].rootPitchClass || a[i].quality != b[i].quality) ? 1 : 0;
    return n;
}

TEST_CASE ("Variation: Subtle changes exactly one chord, Wild changes all, Mid about half", "[variation]")
{
    for (juce::uint32 seed = 1; seed <= 60; ++seed)
        for (int n : { 1, 2, 3, 4, 6, 8 })
        {
            const auto orig = makeProg (n);
            const auto s = varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Subtle, seed);
            const auto m = varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Mid, seed);
            const auto w = varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Wild, seed);
            REQUIRE (s.size() == orig.size());
            REQUIRE (changedCount (orig, s) == 1);
            REQUIRE (changedCount (orig, m) == juce::jlimit (1, n, juce::jmax (2, (n + 1) / 2)));
            REQUIRE (changedCount (orig, w) == n);
        }
}

TEST_CASE ("Variation: timing, rests and playback settings are copied, ids are new", "[variation]")
{
    auto orig = makeProg (4);
    orig[1].rest = true; orig[1].enabled = false;
    orig[2].rhythm = RhythmPattern::Strum; orig[2].octaveOffset = 1;
    const auto w = varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Wild, 7);
    REQUIRE (w.size() == orig.size());
    for (size_t i = 0; i < orig.size(); ++i)
    {
        REQUIRE (w[i].startBeats == orig[i].startBeats);
        REQUIRE (w[i].lengthBeats == orig[i].lengthBeats);
        REQUIRE (w[i].id != orig[i].id);
        REQUIRE (w[i].rest == orig[i].rest);
    }
    REQUIRE (w[1].rootPitchClass == orig[1].rootPitchClass);
    REQUIRE (w[2].rhythm == RhythmPattern::Strum);
    REQUIRE (w[2].octaveOffset == 1);
    for (const auto& e : w) REQUIRE (e.generated);
    for (const auto& e : orig) REQUIRE_FALSE (e.generated);
    REQUIRE (ChordEvent::fromValueTree (w[0].toValueTree()).generated);
}

TEST_CASE ("Variation: works in every scale and key, and a new seed gives a different result", "[variation]")
{
    for (int scale = 0; scale < static_cast<int> (musictheory::ScaleType::count); ++scale)
        for (int key = 0; key < 12; ++key)
            for (auto amt : { VariationAmount::Subtle, VariationAmount::Mid, VariationAmount::Wild })
            {
                const auto st = static_cast<musictheory::ScaleType> (scale);
                const auto orig = makeProg (4, key);
                const auto v = varyProgression (orig, key, st, amt, 3);
                REQUIRE (v.size() == 4);
                for (const auto& e : v) { REQUIRE (e.rootPitchClass >= 0); REQUIRE (e.rootPitchClass < 12); }
                REQUIRE (changedCount (orig, v) >= 1);
            }

    const auto orig = makeProg (6);
    bool differs = false;
    const auto a = varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Wild, 1);
    for (juce::uint32 s = 2; s < 20; ++s)
        differs = differs || changedCount (a, varyProgression (orig, 0, musictheory::ScaleType::Major, VariationAmount::Wild, s)) > 0;
    REQUIRE (differs);
}

TEST_CASE ("Variation: a changed chord does not repeat its neighbour's root", "[variation]")
{
    for (juce::uint32 seed = 1; seed <= 80; ++seed)
    {
        const auto v = varyProgression (makeProg (8), 0, musictheory::ScaleType::Major, VariationAmount::Wild, seed);
        for (size_t i = 1; i < v.size(); ++i)
            REQUIRE (v[i].rootPitchClass != v[i - 1].rootPitchClass);
    }
}

#include "Groove/GrooveEngine.h"

TEST_CASE ("Edit guard: only real changes to the generated chords count", "[variation][guard]")
{
    auto original = makeProg (4);
    auto copy = varyProgression (original, 0, musictheory::ScaleType::Major, VariationAmount::Mid, 5);
    for (auto& e : copy) e.startBeats += 16.0;
    auto all = original;
    all.insert (all.end(), copy.begin(), copy.end());

    // no change, or a change to your own chords before the copy: fine
    REQUIRE_FALSE (editTouchesGenerated (all, all));
    auto changedOriginal = all;
    changedOriginal[1].rootPitchClass = 2;
    REQUIRE_FALSE (editTouchesGenerated (all, changedOriginal));
    auto shifted = all;
    for (size_t i = 4; i < shifted.size(); ++i) shifted[i].startBeats += 4.0;   // the copy only moved along
    REQUIRE_FALSE (editTouchesGenerated (all, shifted));

    // editing, deleting, resizing, adding to the copy: warn
    auto edited = all;       edited[5].rootPitchClass = (edited[5].rootPitchClass + 1) % 12;
    auto deleted = all;      deleted.erase (deleted.begin() + 6);
    auto resized = all;      resized[4].lengthBeats = 2.0;
    auto added = all;        { auto d = all[5]; d.id = juce::Uuid(); added.push_back (d); }
    auto intruder = all;     { auto o = original[0]; o.id = juce::Uuid(); o.startBeats = 20.0; intruder.push_back (o); }
    REQUIRE (editTouchesGenerated (all, edited));
    REQUIRE (editTouchesGenerated (all, deleted));
    REQUIRE (editTouchesGenerated (all, resized));
    REQUIRE (editTouchesGenerated (all, added));
    REQUIRE (editTouchesGenerated (all, intruder));
}

TEST_CASE ("A groove over your chords and the copy keeps the label on exactly the copy's chords", "[variation][groove]")
{
    const auto original = makeProg (4);
    auto copy = varyProgression (original, 0, musictheory::ScaleType::Major, VariationAmount::Wild, 9);
    for (auto& e : copy) e.startBeats += 16.0;
    auto source = original;
    source.insert (source.end(), copy.begin(), copy.end());

    groove::Options options;
    options.beatsPerBar = 4.0;
    for (int g = 0; g < groove::numGrooves; g += 7)
    {
        const auto result = groove::apply (source, g, options, 3, {});
        int generated = 0, plain = 0;
        for (const auto& e : result)
        {
            if (e.generated) { ++generated; REQUIRE (e.startBeats >= 16.0 - 1.0e-9); }
            else             { ++plain;     REQUIRE (e.startBeats < 16.0 + 1.0e-9); }
        }
        REQUIRE (generated >= 4);
        REQUIRE (plain >= 4);
    }
}
