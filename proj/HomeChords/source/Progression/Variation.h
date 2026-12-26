#pragma once

#include "ChordEvent.h"
#include "../MusicTheory/MusicTheoryEngine.h"
#include <algorithm>
#include <vector>

// =============================================================================
// "Generate progression": a varied copy of the chords on the timeline.
//
//   Subtle  one chord is swapped for a close relative (the kind of chord that shares two notes with it)
//   Mid     about half of the chords are swapped, some get a 7th / 9th
//   Wild    every chord is swapped, often with a 7th / 9th, and chords borrowed from outside the key can show up
//
// Timing, length, rests and every playback / voicing setting are copied as they are: only the chord itself
// (root, quality, extension, scale degree) changes. A changed chord never sits next to one with the same root
// when there is any other choice. Message thread only (it builds the key's chords, which own strings).
// =============================================================================

namespace progression
{
    enum class VariationAmount { Subtle = 0, Mid, Wild };

    namespace variation_detail
    {
        struct Candidate
        {
            int root = 0;
            musictheory::ChordQuality quality = musictheory::ChordQuality::Major;
            int degree = -1;   // -1 = borrowed (outside the scale)
            int weight = 1;
        };

        inline int wrap12 (int v) noexcept { return ((v % 12) + 12) % 12; }

        inline musictheory::Extension seventhFor (musictheory::ChordQuality q, bool dominant) noexcept
        {
            using Q = musictheory::ChordQuality;
            using E = musictheory::Extension;
            if (q == Q::Major)       return dominant ? E::MinorSeventh : E::MajorSeventh;
            if (q == Q::Minor)       return E::MinorSeventh;
            if (q == Q::Diminished)  return E::MinorSeventh;
            return E::None;
        }
    }

    inline std::vector<ChordEvent> varyProgression (const std::vector<ChordEvent>& original, int key, musictheory::ScaleType scale,
                                                    VariationAmount amount, juce::uint32 seed)
    {
        using namespace variation_detail;
        using Q = musictheory::ChordQuality;
        using E = musictheory::Extension;

        std::vector<ChordEvent> result = original;
        for (auto& e : result)
            e.id = juce::Uuid();   // a copy: new identities
        for (auto& e : result)
            e.generated = true;

        std::vector<size_t> chords;
        for (size_t i = 0; i < result.size(); ++i)
            if (! result[i].rest)
                chords.push_back (i);

        if (chords.empty())
            return result;

        juce::Random random (static_cast<juce::int64> (seed) * 2654435761LL + 12345);
        const auto diatonic = musictheory::buildDiatonicChords (key, scale);
        const int degrees = static_cast<int> (diatonic.size());

        // How many chords change.
        const int n = static_cast<int> (chords.size());
        int count = n;
        if (amount == VariationAmount::Subtle)    count = 1;
        else if (amount == VariationAmount::Mid)  count = juce::jlimit (1, n, juce::jmax (2, (n + 1) / 2));

        // Which ones (Wild: all of them).
        std::vector<size_t> order = chords;
        for (size_t i = order.size(); i > 1; --i)
            std::swap (order[i - 1], order[static_cast<size_t> (random.nextInt (static_cast<int> (i)))]);
        std::vector<bool> change (result.size(), false);
        for (int i = 0; i < count; ++i)
            change[order[static_cast<size_t> (i)]] = true;

        // Candidate chords: those of the key (a heavier pull towards close relatives for the gentle amounts)...
        const auto candidatesFor = [&] (const ChordEvent& from)
        {
            std::vector<Candidate> list;
            int fromDegree = -1;
            for (int d = 0; d < degrees; ++d)
                if (diatonic[static_cast<size_t> (d)].rootPitchClass == from.rootPitchClass)
                    fromDegree = d;
            if (fromDegree < 0)   // a colour chord: take the nearest root in the key as the starting point
            {
                int best = 99;
                for (int d = 0; d < degrees; ++d)
                {
                    const int dist = std::min (wrap12 (diatonic[static_cast<size_t> (d)].rootPitchClass - from.rootPitchClass),
                                               wrap12 (from.rootPitchClass - diatonic[static_cast<size_t> (d)].rootPitchClass));
                    if (dist < best) { best = dist; fromDegree = d; }
                }
            }

            for (int d = 0; d < degrees; ++d)
            {
                const auto& c = diatonic[static_cast<size_t> (d)];
                if (c.rootPitchClass == from.rootPitchClass)
                    continue;

                const int step = ((d - fromDegree) % degrees + degrees) % degrees;
                const bool third = step == 2 || step == degrees - 2;                  // shares two notes
                const bool fifth = step == degrees / 2 || step == (degrees + 1) / 2;  // a fourth / fifth away
                int w = 1;
                if (amount == VariationAmount::Subtle)    w = third ? 6 : (fifth ? 3 : 1);
                else if (amount == VariationAmount::Mid)  w = third ? 4 : (fifth ? 3 : 2);
                else                                      w = 2;
                list.push_back ({ c.rootPitchClass, c.quality, d, w });
            }

            // ...and, for Wild, a few chords borrowed from outside the key.
            if (amount == VariationAmount::Wild)
            {
                struct Borrowed { int semis; Q quality; };
                for (const auto& b : { Borrowed { 10, Q::Major }, Borrowed { 8, Q::Major }, Borrowed { 5, Q::Minor },
                                       Borrowed { 3, Q::Major }, Borrowed { 2, Q::Major } })
                {
                    const int root = wrap12 (key + b.semis);
                    bool inKey = root == from.rootPitchClass;
                    for (const auto& c : diatonic)
                        inKey = inKey || c.rootPitchClass == root;
                    if (! inKey)
                        list.push_back ({ root, b.quality, -1, 2 });
                }
            }
            return list;
        };

        int previousRoot = -1;
        bool anyChanged = false;

        for (size_t i = 0; i < result.size(); ++i)
        {
            auto& e = result[i];
            if (e.rest)
                continue;

            if (change[i])
            {
                auto list = candidatesFor (e);

                // Not the same root as the chord just before it, when there is any other choice.
                std::vector<Candidate> filtered;
                // ...nor the one just after it, when that one stays as it is.
                int nextRoot = -1;
                for (size_t j = i + 1; j < result.size(); ++j)
                    if (! result[j].rest)
                    {
                        if (! change[j])
                            nextRoot = result[j].rootPitchClass;
                        break;
                    }

                for (const auto& c : list)
                    if (c.root != previousRoot && c.root != nextRoot)
                        filtered.push_back (c);
                if (! filtered.empty())
                    list = std::move (filtered);

                if (! list.empty())
                {
                    int total = 0;
                    for (const auto& c : list) total += c.weight;
                    int pick = random.nextInt (juce::jmax (1, total));
                    const Candidate* chosen = &list.back();
                    for (const auto& c : list)
                    {
                        if (pick < c.weight) { chosen = &c; break; }
                        pick -= c.weight;
                    }

                    const int oldRoot = e.rootPitchClass;
                    e.rootPitchClass = chosen->root;
                    e.quality = chosen->quality;
                    e.scaleDegree = chosen->degree;

                    // A 7th / 9th / 6th: kept gentle for Subtle and Mid, common for Wild.
                    const bool dominant = chosen->degree == 4 && chosen->quality == Q::Major;
                    const int chance = amount == VariationAmount::Subtle ? 0 : (amount == VariationAmount::Mid ? 35 : 65);
                    if (amount == VariationAmount::Subtle)
                        e.extension = e.extension == E::None ? E::None : seventhFor (chosen->quality, dominant);
                    else if (random.nextInt (100) < chance)
                    {
                        const int kind = random.nextInt (4);
                        e.extension = kind <= 1 ? seventhFor (chosen->quality, dominant)
                                    : (kind == 2 && (chosen->quality == Q::Major || chosen->quality == Q::Minor) ? E::Ninth
                                       : (chosen->quality == Q::Major || chosen->quality == Q::Minor ? E::Sixth : E::None));
                    }
                    else
                        e.extension = E::None;

                    e.customBassPitchClass = wrap12 (e.customBassPitchClass + e.rootPitchClass - oldRoot);
                    anyChanged = true;
                }
            }

            previousRoot = e.rootPitchClass;
        }

        // A one-chord progression with nowhere to go can still end up unchanged only if the key has no other chord.
        (void) anyChanged;
        return result;
    }
    // Does this edit change, move, delete or add a generated chord? (Chords of the copy that only shift because your own
    // chords before them changed do not count.) Used to warn before an edit turns the copy into ordinary chords.
    inline bool editTouchesGenerated (const std::vector<ChordEvent>& before, const std::vector<ChordEvent>& after)
    {
        std::vector<const ChordEvent*> oldGen, newGen;
        for (const auto& e : before) if (e.generated) oldGen.push_back (&e);
        for (const auto& e : after)  if (e.generated) newGen.push_back (&e);

        if (oldGen.empty())
            return false;

        if (oldGen.size() != newGen.size())
            return true;

        for (size_t i = 0; i < oldGen.size(); ++i)
        {
            const auto& a = *oldGen[i];
            const auto& b = *newGen[i];

            if (a.id != b.id || a.rootPitchClass != b.rootPitchClass || a.quality != b.quality || a.extension != b.extension
                || a.rest != b.rest || a.enabled != b.enabled || std::abs (a.lengthBeats - b.lengthBeats) > 1.0e-9)
                return true;
        }

        // Your own chords stay in front of the copy.
        double firstGeneratedStart = newGen.front()->startBeats;
        for (const auto* g : newGen)
            firstGeneratedStart = juce::jmin (firstGeneratedStart, g->startBeats);

        for (const auto& e : after)
            if (! e.generated && e.startBeats >= firstGeneratedStart - 1.0e-9)
                return true;

        return false;
    }
}
