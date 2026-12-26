#pragma once

#include "ChordEvent.h"
#include "../MusicTheory/MusicTheoryEngine.h"
#include <vector>

// =============================================================================
// Moving the timeline to a new key or scale.
//   Same scale, new key  -> every chord is transposed by the same interval (nothing else changes).
//   New scale            -> a chord on a scale degree moves to the same degree of the new scale (I -> i,
//                           IV -> iv, V -> v ...), taking that degree's chord quality unless you changed
//                           the quality yourself. When the two scales have a different number of degrees
//                           (e.g. Major -> Pentatonic), a chord is matched by its distance from the key
//                           note instead; if the new scale has no such chord it keeps its distance and quality.
//   Colour / borrowed chords (scaleDegree -1) keep their distance from the key note and their quality.
// Rests, timing, rhythm and voicing are never touched.
// =============================================================================

namespace progression
{
    inline ChordEvent retuneEvent (ChordEvent e, int oldKey, musictheory::ScaleType oldScale,
                                   int newKey, musictheory::ScaleType newScale,
                                   const std::vector<musictheory::ChordDefinition>& oldChords,
                                   const std::vector<musictheory::ChordDefinition>& newChords)
    {
        if (e.rest)
            return e;

        const int oldRoot = e.rootPitchClass;
        const auto wrap = [] (int v) { return ((v % 12) + 12) % 12; };

        if (oldScale == newScale)
        {
            e.rootPitchClass = wrap (oldRoot + newKey - oldKey);
        }
        else
        {
            const int d = e.scaleDegree;
            const bool onDegree = d >= 0 && d < static_cast<int> (oldChords.size())
                                  && oldChords[static_cast<size_t> (d)].rootPitchClass == oldRoot;
            int target = -1;

            if (onDegree && oldChords.size() == newChords.size())
                target = d;
            else
            {
                const int interval = wrap (oldRoot - oldKey);

                if (! (e.scaleDegree < 0 && ! onDegree))
                    for (size_t i = 0; i < newChords.size(); ++i)
                        if (wrap (newChords[i].rootPitchClass - newKey) == interval)
                            target = static_cast<int> (i);
            }

            if (target >= 0)
            {
                const auto& to = newChords[static_cast<size_t> (target)];
                const bool qualityUntouched = onDegree && e.quality == oldChords[static_cast<size_t> (d)].quality;
                e.rootPitchClass = to.rootPitchClass;
                if (qualityUntouched)
                    e.quality = to.quality;
                e.scaleDegree = target;
            }
            else
            {
                e.rootPitchClass = wrap (newKey + wrap (oldRoot - oldKey));
                e.scaleDegree = -1;
            }
        }

        e.customBassPitchClass = wrap (e.customBassPitchClass + e.rootPitchClass - oldRoot);
        return e;
    }

    inline std::vector<ChordEvent> retuneEvents (const std::vector<ChordEvent>& events, int oldKey, musictheory::ScaleType oldScale,
                                                 int newKey, musictheory::ScaleType newScale)
    {
        const auto oldChords = musictheory::buildDiatonicChords (oldKey, oldScale);
        const auto newChords = musictheory::buildDiatonicChords (newKey, newScale);
        std::vector<ChordEvent> result;
        result.reserve (events.size());

        for (const auto& e : events)
            result.push_back (retuneEvent (e, oldKey, oldScale, newKey, newScale, oldChords, newChords));

        return result;
    }
}
