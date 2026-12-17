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
            int oct;             // octave shift of this slice
            int spread;          // VoicingStyle index, -1 = leave as the chord has it
        };

        constexpr auto Sus = RhythmPattern::Sustained;
        constexpr auto Str = RhythmPattern::Strum;
        constexpr auto Arp = RhythmPattern::Arpeggio;
        constexpr auto Off = ArpMode::Off;
        constexpr auto Inv = BassMode::InversionBass;
        constexpr auto Rt  = BassMode::Root;
        constexpr auto Fi  = BassMode::Fifth;

        constexpr Slice S (double len, RhythmPattern r = Sus, BassMode b = Inv, double vel = 1.0, int oct = 0, int spread = -1)
        { return { len, r, Off, 0.25, 0.8, b, false, vel, oct, spread }; }
        constexpr Slice A (double len, ArpMode m, double rate, double gate = 0.8, BassMode b = Inv, double vel = 1.0, int oct = 0, int spread = -1)
        { return { len, Arp, m, rate, gate, b, false, vel, oct, spread }; }
        constexpr Slice R (double len)
        { return { len, Sus, Off, 0.25, 0.8, Inv, true, 1.0, 0, -1 }; }

        // Spread indices: 0 Close, 1 Open, 2 Wide, 3 Piano.
        struct Template { const char* name; float humanTimeMs; float humanVel; std::vector<Slice> slices; };

        // One bar of 4 beats per template (they simply repeat to fill any chord length).
        // Each groove also sets a little humanize (time in ms, velocity amount) on its slices.
        const std::vector<Template>& templates()
        {
            static const std::vector<Template> t {
                { "Lazy Lo-fi",     14.0f, 0.15f, { S (1.5, Str, Rt, 1.0, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 0), S (1.0, Str, Inv, 0.9, 0, 1), S (1.0, Sus, Fi, 0.8, -1, 0) } },
                { "Bossa Sway",      7.0f, 0.10f, { S (1.5, Sus, Rt, 1.0, 0, 1), S (1.5, Sus, Fi, 0.85, 0, 1), S (1.0, Sus, Rt, 0.9, 0, 2) } },
                { "Pop Pump",        3.0f, 0.06f, { S (1.0, Sus, Rt, 1.0, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Fi, 0.9, 0, 2), S (1.0, Sus, Inv, 0.8, 0, 0) } },
                { "Piano Ballad",    9.0f, 0.12f, { A (2.0, ArpMode::Up, 0.5, 1.0, Rt, 1.0, 0, 3), A (2.0, ArpMode::UpDown, 0.5, 1.0, Inv, 0.9, 0, 1) } },
                { "House Offbeat",   0.0f, 0.05f, { R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.5), S (0.5, Sus, Inv, 1.0, 1, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0) } },
                { "Trap Chop",       0.0f, 0.10f, { S (0.75, Sus, Rt, 1.0, -1, 2), S (0.75, Sus, Inv, 0.8, 0, 0), A (0.5, ArpMode::Up, 0.125, 0.6, Inv, 0.9, 1, 0), S (1.0, Sus, Fi, 0.9, 0, 1), R (0.25), S (0.75, Sus, Inv, 0.8, 1, 0) } },
                { "Funk Skank",      4.0f, 0.12f, { R (0.25), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), S (0.25, Sus, Inv, 0.8, 0, 0), R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), S (0.25, Sus, Inv, 0.8, 0, 0), R (0.25), S (0.5, Sus, Rt, 0.9, -1, 1), R (0.5) } },
                { "Reggae Skank",    5.0f, 0.08f, { R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0) } },
                { "Slow Rise",      10.0f, 0.10f, { A (4.0, ArpMode::Up, 1.0, 1.0, Rt, 0.85, 0, 2) } }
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
        // Medium is the groove as written; a new variation (seed > 1) shuffles where each chord starts in
        // the pattern and nudges some velocities / bass notes, so the wand always changes something.
        const bool mediumVaried = amount == 1 && seed > 1;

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
            if (mediumVaried && tmpl.slices.size() > 1 && rng.next() < 0.6f)
                cursor = static_cast<size_t> (rng.next() * static_cast<float> (tmpl.slices.size())) % tmpl.slices.size();
            bool first = true;
            bool anySound = false;

            while (done < chord.lengthBeats - 1.0e-9)
            {
                Slice slice = tmpl.slices[cursor % tmpl.slices.size()];
                ++cursor;

                // Subtle: most slices fall back to a plain sustained chord.
                if (rng.next() > keepChance)
                    slice = Slice { slice.len, Sus, Off, 0.25, 0.8, Inv, false, 1.0, 0, -1 };

                if (mediumVaried && ! slice.rest)
                {
                    const float r = rng.next();
                    if (r < 0.50f)       slice.velScale *= 0.75 + 0.5 * static_cast<double> (rng.next());
                    else if (r < 0.66f)  slice.bass = (rng.next() < 0.5f ? BassMode::Third : BassMode::Fifth);
                }

                // New variations and Wild also breathe: now and then a (non-first) slice becomes a real rest.
                if ((mediumVaried || wildChance > 0.0f) && ! slice.rest && done > 1.0e-9 && rng.next() < (wildChance > 0.0f ? 0.10f : 0.08f))
                    slice.rest = true;

                if (wildChance > 0.0f && ! slice.rest)
                {
                    const float r = rng.next();
                    if (r < wildChance * 0.4f)       slice.bass = (rng.next() < 0.5f ? BassMode::Third : BassMode::Fifth);
                    else if (r < wildChance * 0.75f) { slice.rhythm = Arp; slice.arp = (rng.next() < 0.5f ? ArpMode::Up : ArpMode::Down); slice.arpRate = 0.25; slice.gate = 0.6; }
                    else if (r < wildChance * 0.9f)  slice.velScale *= 0.7;
                    else if (r < wildChance)         { slice.oct = (rng.next() < 0.5f ? -1 : 1); slice.spread = static_cast<int> (rng.next() * 3.99f); }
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
                e.enabled = chord.enabled && ! chord.rest && ! slice.rest;
                e.rest = chord.rest || slice.rest;   // silence is a real rest block
                e.rhythm = slice.rhythm;
                e.arpMode = slice.arp;
                e.arpRateBeats = slice.arpRate;
                e.arpGate = slice.gate;
                e.bassMode = slice.bass;
                e.voicingSet = true;   // a groove sets the bass and octave itself: Smooth voicing leaves those chords alone
                e.octaveOffset = juce::jlimit (-3, 3, chord.octaveOffset + slice.oct);
                if (slice.spread >= 0)
                    e.spread = slice.spread;
                e.humanTimeMs = tmpl.humanTimeMs;
                e.humanVel = tmpl.humanVel;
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
