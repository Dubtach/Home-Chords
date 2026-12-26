#include "LayerEngine.h"
#include <algorithm>
#include <cmath>

namespace layer
{
    const char* lengthName (int length) noexcept
    {
        static constexpr const char* names[numLengths] = { "Short", "Mixed", "Long" };
        return names[std::max (0, std::min (numLengths - 1, length))];
    }

    namespace
    {
        struct Rng
        {
            unsigned state;
            explicit Rng (unsigned seed) : state (seed * 2654435761u + 0x9E3779B9u) { next(); next(); next(); }
            unsigned next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
            float next01() { return static_cast<float> (next() & 0xFFFFFF) / 16777216.0f; }
            int below (int n) { return n <= 0 ? 0 : static_cast<int> (next() % static_cast<unsigned> (n)); }
        };

        constexpr double pi = 3.14159265358979323846;

        // One note (or rest) of a bar's rhythm.
        struct Cell { double offset; double length; bool rest; };

        std::vector<Cell> makeCell (Rng& rng, double barLength, float busy)
        {
            static constexpr double lengths[] = { 2.0, 1.5, 1.0, 0.75, 0.5, 0.25 };
            const float b = busy;
            const float weights[] = { 3.0f * std::pow (1.0f - b, 1.5f), 1.5f * (1.0f - b), 2.0f, 0.4f + 0.8f * b,
                                      0.5f + 3.0f * b, b > 0.6f ? (b - 0.6f) * 5.0f : 0.0f };
            float total = 0.0f;
            for (float w : weights) total += w;

            std::vector<Cell> cell;
            double t = 0.0;

            // Most bars start on the downbeat; some come in a little late (an off-beat entry).
            if (rng.next01() > 0.78f)
            {
                t = rng.next01() < 0.5f ? 0.5 : 1.0;
                cell.push_back ({ 0.0, t, true });
            }

            const float restChance = 0.28f - 0.20f * b;

            while (t < barLength - 1.0e-9)
            {
                if (! cell.empty() && ! cell.back().rest && rng.next01() < restChance)
                {
                    const double r = rng.next01() < 0.6f ? 0.5 : 1.0;
                    const double len = std::min (r, barLength - t);
                    cell.push_back ({ t, len, true });
                    t += len;
                    continue;
                }

                float pick = rng.next01() * total;
                int index = 0;
                for (; index < 5; ++index)
                {
                    if (pick < weights[index]) break;
                    pick -= weights[index];
                }

                double len = lengths[index];
                len = std::min (len, barLength - t);

                // Keep sparse bars singable: never more than two quick notes in a row at low busyness.
                cell.push_back ({ t, len, false });
                t += len;
            }

            // A bar made only of rests is no good: put a note on the downbeat.
            bool any = false;
            for (const auto& c : cell) any = any || ! c.rest;
            if (! any)
                cell = { { 0.0, std::min (2.0, barLength), false } };

            return cell;
        }
    }

    std::vector<Note> generate (const std::vector<progression::ChordEvent>& events,
                                const std::vector<std::vector<int>>& voiced, const Settings& s)
    {
        std::vector<Note> out;

        if (! s.on || events.empty() || voiced.size() < events.size())
            return out;

        const double barLength = std::max (1.0, s.beatsPerBar);
        const double total = events.back().endBeats();
        const double phraseLength = barLength * 2.0;
        const int phrases = static_cast<int> (std::ceil (total / phraseLength - 1.0e-9));
        const float busy = static_cast<float> (std::max (0, std::min (100, s.busy))) * 0.01f;
        const float leapAmount = static_cast<float> (std::max (0, std::min (100, s.leaps))) * 0.01f;
        const float repeatAmount = static_cast<float> (std::max (0, std::min (100, s.repeat))) * 0.01f;

        // Which chord each block borrows its notes from: itself when it sounds; a rest / muted block (when the
        // melody plays over rests) borrows the nearest sounding chord before it, else the one after it.
        const int count = static_cast<int> (events.size());
        std::vector<int> src (static_cast<size_t> (count), -1);
        for (int i = 0; i < count; ++i)
            if (events[static_cast<size_t> (i)].enabled && ! events[static_cast<size_t> (i)].rest && ! voiced[static_cast<size_t> (i)].empty())
                src[static_cast<size_t> (i)] = i;

        if (s.overRests)
        {
            int last = -1;
            for (int i = 0; i < count; ++i)
            {
                if (src[static_cast<size_t> (i)] == i) last = i;
                else if (last >= 0) src[static_cast<size_t> (i)] = last;
            }
            int next = -1;
            for (int i = count - 1; i >= 0; --i)
            {
                if (src[static_cast<size_t> (i)] == i) next = i;
                else if (src[static_cast<size_t> (i)] < 0 && next >= 0) src[static_cast<size_t> (i)] = next;
            }
        }

        // ---- register: a window of scale notes above the chords' top notes ----
        double topSum = 0.0; int topCount = 0;
        for (size_t i = 0; i < events.size(); ++i)
            if (src[i] == static_cast<int> (i)) { topSum += voiced[i].back(); ++topCount; }

        if (topCount == 0)
            return out;

        const int ref = static_cast<int> (std::lround (topSum / topCount));
        const int lo = std::max (36, ref + 12 * (std::max (0, std::min (3, s.octave)) - 1) + 2);
        const int hi = std::min (100, lo + 17);

        std::vector<int> pitches;   // the scale notes inside the window, ascending
        for (int p = lo; p <= hi; ++p)
            if (s.scaleMask == 0 || (s.scaleMask & (1 << (p % 12))) != 0)
                pitches.push_back (p);

        if (pitches.size() < 4)
            return out;

        const int top = static_cast<int> (pitches.size()) - 1;

        // ---- helpers over the chords ----
        const auto eventIndexAt = [&] (double t) -> int
        {
            for (size_t i = 0; i < events.size(); ++i)
                if (t >= events[i].startBeats - 1.0e-9 && t < events[i].endBeats() - 1.0e-9)
                    return static_cast<int> (i);
            return -1;
        };

        const auto isChordTone = [&] (int eventIndex, int pitch)
        {
            for (int n : voiced[static_cast<size_t> (src[static_cast<size_t> (eventIndex)])])
                if ((n - pitch) % 12 == 0) return true;
            return false;
        };

        const auto soundsAt = [&] (int i) { return i >= 0 && src[static_cast<size_t> (i)] >= 0; };

        const auto nearestChordTone = [&] (int index, int eventIndex, int reach) -> int
        {
            for (int d = 0; d <= reach; ++d)
                for (int sign : { 1, -1 })
                {
                    const int j = index + sign * d;
                    if (j >= 0 && j <= top && isChordTone (eventIndex, pitches[static_cast<size_t> (j)]))
                        return j;
                }
            return index;
        };

        const auto nearestOf = [&] (int index, int eventIndex, bool rootOrThird) -> int
        {
            // The closest candidate that is the chord's root / third (for phrase endings), else any chord tone.
            const int rootPc = events[static_cast<size_t> (src[static_cast<size_t> (eventIndex)])].rootPitchClass;
            int best = -1, bestDistance = 1000;

            for (int j = 0; j <= top; ++j)
            {
                const int p = pitches[static_cast<size_t> (j)];
                if (! isChordTone (eventIndex, p)) continue;
                const int pc = p % 12;
                const bool preferred = pc == rootPc || ((pc - rootPc + 12) % 12 == 3 || (pc - rootPc + 12) % 12 == 4);
                if (rootOrThird && ! preferred) continue;
                const int distance = std::abs (j - index);
                if (distance < bestDistance) { bestDistance = distance; best = j; }
            }

            return best >= 0 ? best : nearestChordTone (index, eventIndex, 6);
        };

        Rng rng (static_cast<unsigned> (s.seed) * 7919u + 17u);

        // Memory of the motif: the first bar of the previous phrase (rhythm + step sequence).
        std::vector<Cell> motifCell;
        std::vector<int> motifSteps;

        int cursor = static_cast<int> (pitches.size()) / 2;   // index into `pitches`
        if (soundsAt (eventIndexAt (0.0)))
            cursor = nearestChordTone (cursor, eventIndexAt (0.0), 5);
        int sameCount = 0;

        for (int phrase = 0; phrase < phrases; ++phrase)
        {
            const double phraseStart = static_cast<double> (phrase) * phraseLength;
            const double phraseEnd = std::min (total, phraseStart + phraseLength);
            const int contour = rng.below (4);

            const auto target = [&] (double x) -> float
            {
                switch (contour)
                {
                    case 0:  return 0.35f + 0.5f * static_cast<float> (std::sin (pi * x));   // arch
                    case 1:  return 0.78f - 0.5f * static_cast<float> (x);                   // fall
                    case 2:  return 0.28f + 0.55f * static_cast<float> (x);                  // rise
                    default: return 0.5f + 0.28f * static_cast<float> (std::sin (2.0 * pi * x));   // wave
                }
            };

            std::vector<Note> phraseNotes;

            for (int bar = 0; bar < 2; ++bar)
            {
                const double barStart = phraseStart + static_cast<double> (bar) * barLength;
                if (barStart >= total - 1.0e-9)
                    break;

                // Rhythm: the first bar of a phrase often brings the motif back; the second bar answers it.
                std::vector<Cell> cell;
                bool reuse = false;

                if (! motifCell.empty() && ((bar == 0 && phrase > 0 && rng.next01() < repeatAmount * 0.7f)
                                            || (bar == 1 && rng.next01() < repeatAmount)))
                {
                    cell = motifCell;
                    reuse = true;
                }
                else
                {
                    cell = makeCell (rng, barLength, busy);
                }

                int noteNumber = 0;
                std::vector<int> stepsMade;

                for (size_t c = 0; c < cell.size(); ++c)
                {
                    if (cell[c].rest)
                        continue;

                    const double start = barStart + cell[c].offset;
                    if (start >= total - 1.0e-9)
                        break;

                    const int ei = eventIndexAt (start);
                    const double xInPhrase = (start - phraseStart) / phraseLength;

                    // ---- pitch: a step in `pitches`, shaped by the contour ----
                    int step;
                    if (reuse && noteNumber < static_cast<int> (motifSteps.size()) && rng.next01() > 0.18f)
                    {
                        step = motifSteps[static_cast<size_t> (noteNumber)];
                    }
                    else
                    {
                        const float r = rng.next01();
                        int size;
                        if (r < 0.10f)                                   size = 0;
                        else if (r < 0.10f + 0.52f * (1.0f - leapAmount * 0.5f))  size = 1;
                        else if (r < 0.88f - 0.30f * leapAmount)         size = 2;
                        else                                             size = 3 + rng.below (3);

                        const float want = target (xInPhrase);
                        const float where = static_cast<float> (cursor) / static_cast<float> (top);
                        const bool towards = rng.next01() < 0.66f;
                        const int direction = (want >= where) == towards ? 1 : -1;
                        step = size * direction;
                    }

                    int index = cursor + step;
                    if (index < 0) index = -index;                       // bounce off the edges
                    if (index > top) index = 2 * top - index;
                    index = std::max (0, std::min (top, index));

                    // Strong beats and long notes land on chord tones.
                    const double inBar = cell[c].offset;
                    const bool downbeat = inBar < 1.0e-9;
                    const bool strong = downbeat || (std::fabs (inBar - std::round (inBar)) < 1.0e-9 && static_cast<int> (std::lround (inBar)) % 2 == 0);
                    const bool longNote = cell[c].length >= 1.0 - 1.0e-9;

                    if (soundsAt (ei) && (strong || longNote))
                        index = nearestChordTone (index, ei, 3);

                    // Do not hammer one pitch.
                    if (index == cursor && ++sameCount > 1)
                    {
                        index = std::max (0, std::min (top, cursor + (rng.next01() < 0.5f ? 1 : -1)));
                        sameCount = 0;
                    }
                    else if (index != cursor)
                    {
                        sameCount = 0;
                    }

                    stepsMade.push_back (index - cursor);
                    cursor = index;
                    ++noteNumber;

                    if (! soundsAt (ei))
                        continue;   // silence (a rest / muted chord) -- the line goes on in time but makes no sound

                    // ---- length and velocity ----
                    double length = cell[c].length;

                    // A note that runs into a rest or a change of chord is shortened to fit.
                    const bool lastOfBar = (c + 1 >= cell.size());
                    juce::ignoreUnused (lastOfBar);

                    Note n;
                    n.start = start;
                    n.pitch = pitches[static_cast<size_t> (index)];
                    n.length = length;

                    const float beatInBar = static_cast<float> (inBar);
                    float vel = static_cast<float> (s.velocity);
                    vel += downbeat ? 10.0f : (strong ? 5.0f : -4.0f);
                    vel += 8.0f * static_cast<float> (std::sin (pi * xInPhrase));
                    vel += longNote ? 3.0f : 0.0f;
                    vel += (rng.next01() - 0.5f) * 6.0f;
                    juce::ignoreUnused (beatInBar);
                    n.velocity = std::max (1, std::min (127, static_cast<int> (std::lround (vel))));

                    phraseNotes.push_back (n);
                }

                if (bar == 0 && ! stepsMade.empty() && ! reuse)
                {
                    motifCell = cell;
                    motifSteps = stepsMade;
                }
                else if (bar == 0 && reuse)
                {
                    motifSteps = stepsMade;
                }
            }

            // ---- phrase ending: the last note is a long root / third ----
            if (! phraseNotes.empty())
            {
                auto& last = phraseNotes.back();
                const int ei = eventIndexAt (last.start);

                if (soundsAt (ei))
                {
                    const auto it = std::lower_bound (pitches.begin(), pitches.end(), last.pitch);
                    const int idx = static_cast<int> (it - pitches.begin());
                    const int end = nearestOf (std::min (top, idx), ei, rng.next01() < 0.8f);
                    last.pitch = pitches[static_cast<size_t> (end)];
                    cursor = end;
                    last.length = std::max (last.length, std::min (3.0, phraseEnd - last.start));
                    last.velocity = std::max (1, last.velocity - 6);
                }
            }

            out.insert (out.end(), phraseNotes.begin(), phraseNotes.end());
        }

        // ---- finish: note length feel, never past a rest / foreign chord, no overlaps of one pitch ----
        Rng feel (static_cast<unsigned> (s.seed) * 31u + 5u);
        std::stable_sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });

        for (size_t k = 0; k < out.size(); ++k)
        {
            auto& n = out[k];
            const double gapToNext = (k + 1 < out.size()) ? out[k + 1].start - n.start : 1.0e9;
            double length = std::min (n.length, gapToNext);
            const bool tied = gapToNext <= n.length + 1.0e-9;   // the next note follows straight away

            double gate;
            switch (s.length)
            {
                case Short:  gate = 0.5; break;
                case Long:   gate = 0.98; break;
                default:     gate = tied ? (feel.next01() < 0.2f ? 0.6 : 0.92) : (0.75 + 0.2 * feel.next01()); break;
            }

            length *= gate;

            // Stop at the end of the chord, unless the note is also a tone of the next chord.
            double end = n.start + length;
            int ei = eventIndexAt (n.start);

            while (ei >= 0 && end > events[static_cast<size_t> (ei)].endBeats() + 1.0e-9)
            {
                const int next = ei + 1;
                if (next < static_cast<int> (events.size()) && soundsAt (next) && isChordTone (next, n.pitch))
                    ei = next;
                else
                {
                    end = events[static_cast<size_t> (ei)].endBeats();
                    break;
                }
            }

            n.length = std::max (0.1, end - n.start);
        }

        return out;
    }
}
