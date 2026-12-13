#include "LayerEngine.h"
#include <algorithm>
#include <cmath>

namespace layer
{
    const char* styleName (int style) noexcept
    {
        static constexpr const char* names[numStyles] = { "Top note", "Arp up", "Arp down", "Ping-pong", "Random", "Stabs" };
        return names[std::max (0, std::min (numStyles - 1, style))];
    }

    const char* rateName (int rate) noexcept
    {
        static constexpr const char* names[numRates] = { "1/4", "1/8", "1/16", "1/8T" };
        return names[std::max (0, std::min (numRates - 1, rate))];
    }

    double rateBeats (int rate) noexcept
    {
        static constexpr double beats[numRates] = { 1.0, 0.5, 0.25, 1.0 / 3.0 };
        return beats[std::max (0, std::min (numRates - 1, rate))];
    }

    namespace
    {
        struct Rng
        {
            unsigned state;
            explicit Rng (unsigned seed) : state (seed * 2654435761u + 0x9E3779B9u) { next(); next(); }
            unsigned next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
            float next01() { return static_cast<float> (next() & 0xFFFFFF) / 16777216.0f; }
        };
    }

    std::vector<Note> generate (const std::vector<progression::ChordEvent>& events,
                                const std::vector<std::vector<int>>& voiced, const Settings& s)
    {
        std::vector<Note> out;

        if (! s.on)
            return out;

        const double step = rateBeats (s.rate);
        const float density = static_cast<float> (std::max (10, std::min (100, s.densityPercent))) / 100.0f;
        const double gate = static_cast<double> (std::max (10, std::min (100, s.gatePercent))) / 100.0;

        for (size_t i = 0; i < events.size() && i < voiced.size(); ++i)
        {
            const auto& event = events[i];
            const auto& notes = voiced[i];

            if (! event.enabled || event.rest || notes.empty())
                continue;

            // The layer's own pool: the chord's pitch classes, placed just above its top note.
            const int top = notes.back();
            const int low = top + 12 * (std::max (0, std::min (3, s.octave)) - 1) + 1;
            std::vector<int> pool;

            for (int n : notes)
            {
                int p = n;
                while (p < low) p += 12;
                while (p >= low + 12) p -= 12;
                pool.push_back (p);
            }

            std::sort (pool.begin(), pool.end());
            pool.erase (std::unique (pool.begin(), pool.end()), pool.end());

            const int n = static_cast<int> (pool.size());
            Rng rng (static_cast<unsigned> (s.seed) * 7919u + static_cast<unsigned> (i) * 104729u + 17u);

            const int steps = static_cast<int> (std::floor (event.lengthBeats / step + 1.0e-6));

            for (int k = 0; k < steps; ++k)
            {
                const bool keep = density >= 0.999f || (k == 0 ? rng.next01() < 0.5f + density * 0.5f : rng.next01() < density);
                // always draw so the sequence does not depend on density
                if (! keep)
                    continue;

                const double start = event.startBeats + static_cast<double> (k) * step;
                const double length = std::max (0.05, std::min (step * gate, event.endBeats() - start));
                const int vel = std::max (1, std::min (127, s.velocity + (k == 0 ? 8 : 0) + static_cast<int> (rng.next() % 9) - 4));

                const auto add = [&] (int pitch) { out.push_back ({ start, length, std::max (0, std::min (127, pitch)), vel }); };

                switch (s.style)
                {
                    case TopNote:  add (pool.back()); break;
                    case ArpUp:    add (pool[static_cast<size_t> (k % n)]); break;
                    case ArpDown:  add (pool[static_cast<size_t> (n - 1 - k % n)]); break;
                    case PingPong:
                    {
                        const int cycle = n > 1 ? n * 2 - 2 : 1;
                        const int pos = k % cycle;
                        add (pool[static_cast<size_t> (pos < n ? pos : cycle - pos)]);
                        break;
                    }
                    case Random:   add (pool[static_cast<size_t> (rng.next() % static_cast<unsigned> (n))]); break;
                    case Stabs:
                    {
                        const int from = std::max (0, n - 3);
                        for (int j = from; j < n; ++j) add (pool[static_cast<size_t> (j)]);
                        break;
                    }
                    default: break;
                }
            }
        }

        std::stable_sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        return out;
    }
}
