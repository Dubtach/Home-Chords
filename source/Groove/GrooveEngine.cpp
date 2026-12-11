#include "GrooveEngine.h"
#include "../Progression/TimelineLayout.h"
#include <cmath>

namespace groove
{
    using progression::ArpMode;
    using progression::BassMode;
    using progression::ChordEvent;
    using progression::RhythmPattern;

    namespace
    {
        struct Slice
        {
            double len;
            RhythmPattern rhythm;
            ArpMode arp;
            double arpRate;      // beats per arp step (only used with an arp)
            double gate;
            BassMode bass;
            bool rest;
            double velScale;     // multiplies the chord's velocity
        };

        constexpr auto Sus = RhythmPattern::Sustained;
        constexpr auto Str = RhythmPattern::Strum;
        constexpr auto Arp = RhythmPattern::Arpeggio;
        constexpr auto Off = ArpMode::Off;
        constexpr auto Inv = BassMode::InversionBass;
        constexpr auto Rt  = BassMode::Root;
        constexpr auto Fi  = BassMode::Fifth;

        constexpr Slice S (double len, RhythmPattern r = Sus, BassMode b = Inv, double vel = 1.0)
        { return { len, r, Off, 0.25, 0.8, b, false, vel }; }
        constexpr Slice A (double len, ArpMode m, double rate, double gate = 0.8, BassMode b = Inv, double vel = 1.0)
        { return { len, Arp, m, rate, gate, b, false, vel }; }
        constexpr Slice R (double len)
        { return { len, Sus, Off, 0.25, 0.8, Inv, true, 1.0 }; }

        struct Template { const char* name; std::vector<Slice> slices; };

        // One bar of 4 beats per template (they simply repeat to fill any chord length).
        const std::vector<Template>& templates()
        {
            static const std::vector<Template> t {
                { "Lazy Lo-fi",     { S (1.5, Str, Rt), S (0.5, Sus, Inv, 0.7), S (1.0, Str, Inv, 0.9), S (1.0, Sus, Fi, 0.8) } },
                { "Bossa Sway",     { S (1.5, Sus, Rt), S (1.5, Sus, Fi, 0.85), S (1.0, Sus, Rt, 0.9) } },
                { "Pop Pump",       { S (1.0, Sus, Rt), S (1.0, Sus, Inv, 0.8), S (1.0, Sus, Fi, 0.9), S (1.0, Sus, Inv, 0.8) } },
                { "Piano Ballad",   { A (2.0, ArpMode::Up, 0.5, 1.0, Rt), A (2.0, ArpMode::UpDown, 0.5, 1.0, Inv, 0.9) } },
                { "House Offbeat",  { R (0.5), S (0.5, Sus, Inv, 1.0), R (0.5), S (0.5, Sus, Inv, 0.9), R (0.5), S (0.5, Sus, Inv, 1.0), R (0.5), S (0.5, Sus, Inv, 0.9) } },
                { "Trap Chop",      { S (0.75, Sus, Rt), S (0.75, Sus, Inv, 0.8), A (0.5, ArpMode::Up, 0.125, 0.6, Inv, 0.9), S (1.0, Sus, Fi, 0.9), R (0.25), S (0.75, Sus, Inv, 0.8) } },
                { "Funk Skank",     { R (0.25), S (0.25, Sus, Inv), R (0.25), S (0.25, Sus, Inv, 0.8), R (0.5), S (0.25, Sus, Inv), R (0.25), S (0.25, Sus, Inv, 0.8), R (0.25), S (0.5, Sus, Rt, 0.9), R (0.5) } },
                { "Reggae Skank",   { R (0.5), S (0.5, Sus, Inv), R (0.5), S (0.5, Sus, Inv, 0.9), R (0.5), S (0.5, Sus, Inv), R (0.5), S (0.5, Sus, Inv, 0.9) } },
                { "Slow Rise",      { A (4.0, ArpMode::Up, 1.0, 1.0, Rt, 0.85) } }
            };
            return t;
        }

        struct Rng
        {
            juce::uint32 s;
            float next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float> (s & 0xFFFFFF) / 16777216.0f; }
        };

        // A slice that is only a rest at the very start of a chord would silence the
        // chord's downbeat entirely; templates that begin with a rest keep it (that is
        // the point of an offbeat groove), but a chord never ends up all rests.
    }

    const char* grooveName (int index) noexcept
    {
        const auto& t = templates();
        return t[static_cast<size_t> (juce::jlimit (0, numGrooves - 1, index))].name;
    }

    const char* amountName (int index) noexcept
    {
        static constexpr const char* names[] = { "Subtle", "Medium", "Wild" };
        return names[juce::jlimit (0, numAmounts - 1, index)];
    }

    std::vector<ChordEvent> apply (const std::vector<ChordEvent>& source, int grooveIndex, int amount,
                                   juce::uint32 seed, const std::vector<juce::Uuid>& onlyIds)
    {
        const auto& tmpl = templates()[static_cast<size_t> (juce::jlimit (0, numGrooves - 1, grooveIndex))];
        amount = juce::jlimit (0, numAmounts - 1, amount);

        Rng rng { seed * 2654435761u + 0x9E3779B9u };
        if (rng.s == 0) rng.s = 1;

        // Subtle keeps ~35% of the slices' character, Medium all of it, Wild all plus extras.
        const float keepChance = amount == 0 ? 0.35f : 1.0f;
        const float wildChance = amount == 2 ? 0.30f : 0.0f;

        std::vector<ChordEvent> out;

        for (const auto& chord : source)
        {
            if (! onlyIds.empty() && ! progression::layout::containsId (onlyIds, chord.id))
            {
                out.push_back (chord);
                continue;
            }

            double done = 0.0;
            size_t cursor = 0;
            bool first = true;
            bool anySound = false;

            while (done < chord.lengthBeats - 1.0e-9)
            {
                Slice slice = tmpl.slices[cursor % tmpl.slices.size()];
                ++cursor;

                // Subtle: most slices fall back to a plain sustained chord.
                if (rng.next() > keepChance)
                    slice = Slice { slice.len, Sus, Off, 0.25, 0.8, Inv, false, 1.0 };

                if (wildChance > 0.0f && ! slice.rest)
                {
                    const float r = rng.next();
                    if (r < wildChance * 0.4f)       slice.bass = (rng.next() < 0.5f ? BassMode::Third : BassMode::Fifth);
                    else if (r < wildChance * 0.75f) { slice.rhythm = Arp; slice.arp = (rng.next() < 0.5f ? ArpMode::Up : ArpMode::Down); slice.arpRate = 0.25; slice.gate = 0.6; }
                    else if (r < wildChance)         slice.velScale *= 0.7;
                }

                double len = juce::jmin (slice.len, chord.lengthBeats - done);

                // A trailing sliver shorter than a 16th joins the previous slice instead.
                if (chord.lengthBeats - done - len < 0.25 - 1.0e-9 && chord.lengthBeats - done - len > 1.0e-9)
                    len = chord.lengthBeats - done;

                // Never leave a chord silent: its last slice is forced to sound.
                const bool isLast = (done + len) >= chord.lengthBeats - 1.0e-9;
                if (slice.rest && isLast && ! anySound)
                    slice.rest = false;

                ChordEvent e = chord;
                if (! first)
                    e.id = juce::Uuid();
                e.lengthBeats = len;
                e.enabled = chord.enabled && ! slice.rest;
                e.rhythm = slice.rhythm;
                e.arpMode = slice.arp;
                e.arpRateBeats = slice.arpRate;
                e.arpGate = slice.gate;
                e.bassMode = slice.bass;
                e.velocity = juce::jlimit (1, 127, static_cast<int> (std::lround (chord.velocity * slice.velScale)));

                if (! slice.rest)
                    anySound = true;

                out.push_back (e);
                done += len;
                first = false;
            }
        }

        progression::layout::assignContiguous (out);
        return out;
    }
}
