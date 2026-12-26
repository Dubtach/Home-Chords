#include <catch2/catch_test_macros.hpp>
#include "Groove/GrooveEngine.h"
#include "Drums/RhythmEngine.h"
#include "Progression/TimelineLayout.h"
#include <cmath>
#include <cstring>
#include <set>

namespace
{
    std::vector<progression::ChordEvent> fourChords (double each = 4.0)
    {
        std::vector<progression::ChordEvent> v;
        for (int i = 0; i < 4; ++i)
        {
            progression::ChordEvent e;
            e.id = juce::Uuid();
            e.rootPitchClass = i * 2;
            e.scaleDegree = i;
            e.startBeats = i * each;
            e.lengthBeats = each;
            v.push_back (e);
        }
        return v;
    }

    double total (const std::vector<progression::ChordEvent>& v) { return v.empty() ? 0.0 : v.back().endBeats(); }
}

TEST_CASE ("Groove keeps the total length and every chord's root, for every groove and amount")
{
    const auto src = fourChords();

    for (int g = 0; g < groove::numGrooves; ++g)
        for (int a = 0; a < groove::numAmounts; ++a)
        {
            const auto out = groove::apply (src, g, a, 7u + static_cast<juce::uint32> (g));
            REQUIRE (! out.empty());
            REQUIRE (total (out) == 16.0);

            double cursor = 0.0;
            for (const auto& e : out)
            {
                REQUIRE (e.startBeats == cursor);          // packed, gap-free
                REQUIRE (e.lengthBeats >= 0.25 - 1.0e-9);  // never smaller than a 16th
                cursor += e.lengthBeats;
            }

            // The chord sequence (ignoring repeats) is unchanged.
            std::vector<int> roots;
            for (const auto& e : out)
                if (roots.empty() || roots.back() != e.rootPitchClass)
                    roots.push_back (e.rootPitchClass);
            REQUIRE (roots == std::vector<int> { 0, 2, 4, 6 });
        }
}

TEST_CASE ("Groove is deterministic for a seed and varies with it")
{
    const auto src = fourChords();
    const auto a = groove::apply (src, 5, 2, 11u);
    const auto b = groove::apply (src, 5, 2, 11u);
    REQUIRE (a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i)
    {
        REQUIRE (a[i].lengthBeats == b[i].lengthBeats);
        REQUIRE (a[i].bassMode == b[i].bassMode);
        REQUIRE (a[i].enabled == b[i].enabled);
    }

    bool differs = false;
    for (juce::uint32 seed = 12; seed < 40 && ! differs; ++seed)
    {
        const auto c = groove::apply (src, 5, 2, seed);
        if (c.size() != a.size()) { differs = true; break; }
        for (size_t i = 0; i < c.size(); ++i)
            if (c[i].bassMode != a[i].bassMode || c[i].rhythm != a[i].rhythm || c[i].velocity != a[i].velocity) differs = true;
    }
    REQUIRE (differs);
}

TEST_CASE ("Groove slices: the first keeps the chord id, the others get new unique ids; grooves chop and rest")
{
    const auto src = fourChords();
    const auto out = groove::apply (src, 4 /* House Offbeat */, 1, 1u);
    REQUIRE (out.size() > src.size() * 4);

    std::set<juce::Uuid> ids;
    for (const auto& e : out) ids.insert (e.id);
    REQUIRE (ids.size() == out.size());
    REQUIRE (ids.count (src[0].id) == 1);

    bool hasRest = false;
    for (const auto& e : out) hasRest = hasRest || ! e.enabled;
    REQUIRE (hasRest);

    // Subtle is lighter than Medium: fewer pieces.
    REQUIRE (groove::apply (src, 5, 0, 3u).size() <= groove::apply (src, 5, 1, 3u).size());

    // Piano Ballad turns chords into arpeggios.
    const auto ballad = groove::apply (src, 3, 1, 1u);
    REQUIRE (ballad.front().rhythm == progression::RhythmPattern::Arpeggio);
    REQUIRE (ballad.front().arpMode != progression::ArpMode::Off);
}

TEST_CASE ("Groove on a selection leaves the other chords untouched; a chord is never left silent")
{
    const auto src = fourChords();
    const auto out = groove::apply (src, 7, 1, 2u, { src[1].id });
    REQUIRE (out.front().id == src[0].id);
    REQUIRE (out.front().lengthBeats == 4.0);
    REQUIRE (total (out) == 16.0);

    // Every source chord has at least one sounding slice.
    for (const auto& chord : src)
    {
        bool sounding = false;
        for (const auto& e : groove::apply (src, 7, 2, 9u))
            if (e.rootPitchClass == chord.rootPitchClass && e.enabled) sounding = true;
        REQUIRE (sounding);
    }

    // Odd chord lengths still add up.
    auto odd = fourChords (3.0);
    odd[2].lengthBeats = 1.5;
    odd[3].startBeats = 7.5;
    for (int g = 0; g < groove::numGrooves; ++g)
        REQUIRE (std::abs (total (groove::apply (odd, g, 1, 5u)) - 10.5) < 1.0e-9);
}

TEST_CASE ("Drum patterns: 16 of them, 16 steps per row, sensible content")
{
    REQUIRE (drums::numPatterns == 16);
    for (int p = 0; p < drums::numPatterns; ++p)
    {
        int hits = 0;
        for (int r = 0; r < drums::numRows; ++r)
        {
            REQUIRE (std::strlen (drums::pattern (p).rows[r]) == 16);
            for (int s = 0; s < 16; ++s)
                if (drums::hitVelocity (p, r, s) > 0) ++hits;
        }
        REQUIRE (hits >= 6);
        REQUIRE ((drums::hitVelocity (p, 0, 0) > 0 || p == 15));   // kick on the one (Reggae's one-drop is on beat 3)
    }
}

namespace
{
    struct Capture { int clicks = 0; int kicks = 0; juce::MidiBuffer midi; juce::AudioBuffer<float> audio { 2, 1 }; };

    // Counts non-silent onsets by rendering one beat at a time with fixed settings.
    float peakOf (const juce::AudioBuffer<float>& b)
    {
        float p = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c) p = std::max (p, b.getMagnitude (c, 0, b.getNumSamples()));
        return p;
    }
}

TEST_CASE ("RhythmEngine: silent when off, audible when on, same result for any block size")
{
    constexpr double sr = 48000.0;
    const double bpm = 120.0;
    const double beatsPerSample = bpm / 60.0 / sr;

    drums::RhythmSettings s;
    {
        drums::RhythmEngine e; e.prepare (sr);
        juce::AudioBuffer<float> b (2, 48000); b.clear();
        e.renderSpan (s, b, nullptr, 0, 48000, 0.0, beatsPerSample);
        REQUIRE (peakOf (b) == 0.0f);
    }

    s.drumsOn = true; s.pattern = 0; s.drumGain = 0.5f;
    auto renderWith = [&] (int block)
    {
        drums::RhythmEngine e; e.prepare (sr);
        juce::AudioBuffer<float> out (2, 96000); out.clear();
        for (int pos = 0; pos < 96000; pos += block)
        {
            const int n = std::min (block, 96000 - pos);
            juce::AudioBuffer<float> b (2, n); b.clear();
            e.renderSpan (s, b, nullptr, 0, n, pos * beatsPerSample, beatsPerSample);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
        }
        return out;
    };

    const auto a = renderWith (512);
    const auto b = renderWith (97);
    REQUIRE (peakOf (a) > 0.05f);
    REQUIRE (peakOf (a) < 1.5f);
    float maxDiff = 0.0f;
    for (int i = 0; i < 96000; ++i) maxDiff = std::max (maxDiff, std::abs (a.getSample (0, i) - b.getSample (0, i)));
    REQUIRE (maxDiff < 1.0e-3f);
}

TEST_CASE ("RhythmEngine metronome: one click per beat, louder on the bar's first beat, none when off")
{
    constexpr double sr = 48000.0;
    const double beatsPerSample = 120.0 / 60.0 / sr;
    drums::RhythmSettings s; s.metroOn = true; s.metroVolume = 1.0f; s.metroSound = 3 /* Beep */; s.beatsPerBar = 4;

    drums::RhythmEngine e; e.prepare (sr);
    juce::AudioBuffer<float> b (2, 4 * 24000); b.clear();       // 4 beats at 120 bpm
    e.renderSpan (s, b, nullptr, 0, b.getNumSamples(), 0.0, beatsPerSample);

    std::vector<float> peaks;
    for (int beat = 0; beat < 4; ++beat)
        peaks.push_back (b.getMagnitude (0, beat * 24000, 2400));
    for (float p : peaks) REQUIRE (p > 0.1f);
    REQUIRE (peaks[0] > peaks[1]);
    REQUIRE (std::abs (peaks[1] - peaks[2]) < 0.02f);
}

TEST_CASE ("Drum MIDI out: GM notes on channel 10 only when enabled")
{
    constexpr double sr = 48000.0;
    const double beatsPerSample = 120.0 / 60.0 / sr;
    drums::RhythmSettings s; s.drumsOn = true; s.pattern = 4; s.midiOut = false;
    drums::RhythmEngine e; e.prepare (sr);
    juce::AudioBuffer<float> b (2, 96000); b.clear();
    juce::MidiBuffer m;
    e.renderSpan (s, b, &m, 0, 96000, 0.0, beatsPerSample);
    REQUIRE (m.getNumEvents() == 0);

    s.midiOut = true;
    e.renderSpan (s, b, &m, 0, 96000, 0.0, beatsPerSample);
    int kicks = 0;
    for (const auto md : m)
    {
        const auto msg = md.getMessage();
        REQUIRE (msg.getChannel() == 10);
        if (msg.isNoteOn() && msg.getNoteNumber() == 36) ++kicks;
    }
    REQUIRE (kicks == 4);   // 2 s at 120 bpm = 4 beats, one kick per beat
}

TEST_CASE ("Groove Medium: a new variation (another seed) really changes the result, for every groove")
{
    const auto src = fourChords();

    const auto signature = [] (const std::vector<progression::ChordEvent>& v)
    {
        std::string s;
        for (const auto& e : v)
            s += std::to_string (e.lengthBeats) + "/" + std::to_string (static_cast<int> (e.rhythm)) + "/" + std::to_string (static_cast<int> (e.bassMode))
                 + "/" + std::to_string (e.velocity) + "/" + std::to_string (static_cast<int> (e.enabled)) + ";";
        return s;
    };

    for (int g = 0; g < groove::numGrooves; ++g)
    {
        const auto base = signature (groove::apply (src, g, 1, 1u));
        int different = 0;

        for (juce::uint32 seed = 2; seed < 8; ++seed)
        {
            const auto out = groove::apply (src, g, 1, seed);
            REQUIRE (total (out) == 16.0);
            different += signature (out) != base ? 1 : 0;
        }

        INFO ("groove " << g);
        REQUIRE (different >= 5);   // nearly every re-roll differs from the first one
    }
}

#include "MusicTheory/Presets.h"

TEST_CASE ("Silence made by a groove is a real rest block, and variations can add rests")
{
    const auto src = fourChords();
    int restsSeen = 0;

    for (int g = 0; g < groove::numGrooves; ++g)
        for (juce::uint32 seed = 1; seed < 8; ++seed)
            for (int amount = 0; amount < 3; ++amount)
                for (const auto& e : groove::apply (src, g, amount, seed))
                {
                    REQUIRE (e.rest == ! e.enabled);   // every silent slice is a rest, every sounding one is not
                    restsSeen += e.rest ? 1 : 0;
                }

    REQUIRE (restsSeen > 0);
}

TEST_CASE ("Presets with rests build silent blocks of the right length")
{
    // (no built-in preset uses rests any more, but a preset still can)
    musictheory::PresetDefinition p;
    p.name = "test";
    p.barFraction = 0.5;
    for (const bool rest : { false, true, false, true })
    {
        musictheory::PresetChord c;
        c.rest = rest;
        c.rootOffset = rest ? 0 : 7;
        p.chords.push_back (c);
    }

    const auto events = musictheory::buildProgressionFromPreset (p, 0, musictheory::ScaleType::Major, 4.0).getEvents();
    REQUIRE (events.size() == 4);
    for (size_t i = 0; i < events.size(); ++i)
    {
        REQUIRE (events[i].rest == p.chords[i].rest);
        REQUIRE (events[i].rest == (! events[i].enabled));
        REQUIRE (events[i].lengthBeats == 2.0);
    }
}

// ---- everything together: presets x time signatures x grooves x layer --------------------------

#include "Layer/LayerEngine.h"
#include "Timeline/SequencePlayer.h"

TEST_CASE ("Presets, time signatures, grooves and the Layer all agree with each other")
{
    for (const double bar : { 3.0, 4.0, 5.0, 6.0 })
    {
        for (const auto scale : { musictheory::ScaleType::Major, musictheory::ScaleType::NaturalMinor })
        {
            for (const auto& p : musictheory::getAllPresets())
            {
                if (! musictheory::presetSuitsScale (p, scale))
                    continue;

                const auto model = musictheory::buildProgressionFromPreset (p, 2, scale, bar);
                const auto source = model.getEvents();
                REQUIRE (! source.empty());

                // Preset blocks are packed, and every block is a whole share of the bar.
                for (size_t i = 0; i < source.size(); ++i)
                {
                    REQUIRE (source[i].lengthBeats > 0.0);
                    REQUIRE (source[i].lengthBeats <= bar + 1e-9);
                    if (i > 0)
                        REQUIRE (std::fabs (source[i].startBeats - source[i - 1].endBeats()) < 1e-9);
                }

                for (int g = 0; g < groove::numGrooves; g += 2)
                    for (int amount = 0; amount < 3; ++amount)
                    {
                        const auto result = groove::apply (source, g, amount, 5u + static_cast<unsigned> (g), {});
                        REQUIRE (! result.empty());
                        REQUIRE (std::fabs (result.back().endBeats() - source.back().endBeats()) < 1e-6);

                        for (size_t i = 0; i < result.size(); ++i)
                        {
                            REQUIRE (result[i].lengthBeats > 0.0);
                            if (result[i].rest)
                                REQUIRE (! result[i].enabled);
                            if (i > 0)
                                REQUIRE (std::fabs (result[i].startBeats - result[i - 1].endBeats()) < 1e-6);
                        }

                        // The melody on top of the grooved result stays in key and off the rests.
                        timeline::SequencePlayer player;
                        const auto voiced = player.voiceForDisplay (result, 0);
                        layer::Settings s;
                        s.on = true; s.overRests = false; s.beatsPerBar = bar; s.seed = 1 + g;
                        std::array<int, 8> iv {};
                        const int count = musictheory::getScaleIntervals (scale, iv);
                        for (int k = 0; k < count; ++k)
                            s.scaleMask |= 1 << ((2 + iv[static_cast<size_t> (k)]) % 12);

                        for (const auto& n : layer::generate (result, voiced, s))
                        {
                            REQUIRE ((s.scaleMask & (1 << (n.pitch % 12))) != 0);
                            bool onSounding = false;
                            for (const auto& e : result)
                                if (n.start >= e.startBeats - 1e-9 && n.start < e.endBeats() - 1e-9)
                                    onSounding = e.enabled && ! e.rest;
                            REQUIRE (onSounding);
                        }
                    }
            }
        }
    }
}

TEST_CASE ("Groove library: 17 grooves, every one has a category, a note and a pattern length; none lost")
{
    REQUIRE (groove::numGrooves == 17);
    REQUIRE (juce::String (groove::grooveName (0)) == "Lazy Lo-fi");
    REQUIRE (juce::String (groove::grooveName (8)) == "Slow Rise");
    std::vector<int> perCategory (static_cast<size_t> (groove::numCategories), 0);
    for (int g = 0; g < groove::numGrooves; ++g)
    {
        const auto in = groove::info (g);
        REQUIRE (in.category >= 0);
        REQUIRE (in.category < groove::numCategories);
        REQUIRE (juce::String (in.note).isNotEmpty());
        REQUIRE (in.popularity >= 1);
        REQUIRE (in.popularity <= 5);
        REQUIRE (in.patternBeats > 2.9);
        ++perCategory[static_cast<size_t> (in.category)];
    }
    for (int n : perCategory) REQUIRE (n >= 1);
}

TEST_CASE ("Groove options: defaults equal Medium; swing, fill, bass, humanize and time-signature fit all keep the total length")
{
    const auto src = fourChords();
    groove::Options def;
    for (int g = 0; g < groove::numGrooves; ++g)
    {
        const auto a = groove::apply (src, g, def, 1u);
        const auto b = groove::apply (src, g, 1, 1u);
        REQUIRE (a.size() == b.size());
        for (size_t i = 0; i < a.size(); ++i) REQUIRE (a[i].lengthBeats == b[i].lengthBeats);

        groove::Options all;
        all.amount = 0.8f; all.swing = 1.0f; all.humanize = 1.0f; all.bass = 3; all.fillBars = 2;
        all.beatsPerBar = 3.0; all.matchTimeSig = true;
        const auto out = groove::apply (src, g, all, 4u);
        REQUIRE (std::abs (total (out) - 16.0) < 1.0e-9);
        for (const auto& e : out) REQUIRE (e.lengthBeats >= 0.125 - 1.0e-9);
    }
}

TEST_CASE ("Groove swing pushes off-beat eighths later; bass override; fill makes a run; humanize scales")
{
    const auto src = fourChords();
    groove::Options o;
    o.swing = 1.0f;
    const auto swung = groove::apply (src, 7 /* Reggae Skank: eighth pairs */, o, 1u);
    bool longer = false;
    for (const auto& e : swung) longer = longer || std::abs (e.lengthBeats - (0.5 + 1.0 / 6.0)) < 1.0e-9;
    REQUIRE (longer);

    groove::Options bass; bass.bass = 3;
    for (const auto& e : groove::apply (src, 2, bass, 1u))
        if (! e.rest) REQUIRE (e.bassMode == progression::BassMode::Fifth);

    groove::Options fill; fill.fillBars = 2;
    int runs = 0;
    for (const auto& e : groove::apply (src, 2, fill, 1u))
        if (e.rhythm == progression::RhythmPattern::Arpeggio) ++runs;
    REQUIRE (runs >= 1);

    groove::Options none; none.humanize = 0.0f;
    for (const auto& e : groove::apply (src, 0, none, 1u)) REQUIRE (e.humanTimeMs == 0.0f);
    groove::Options dbl; dbl.humanize = 1.0f;
    REQUIRE (groove::apply (src, 0, dbl, 1u).front().humanTimeMs == 28.0f);
}

TEST_CASE ("Groove: Match time signature squeezes a 4-beat groove into 3/4 bars")
{
    std::vector<progression::ChordEvent> src = fourChords (3.0);
    groove::Options o; o.beatsPerBar = 3.0; o.matchTimeSig = true;
    const auto out = groove::apply (src, 2 /* Pop Pump: 4 x 1 beat */, o, 1u);
    REQUIRE (out.size() > 0);
    for (const auto& e : out) REQUIRE (e.lengthBeats <= 1.0 + 1.0e-9);
    // first chord (3 beats) = 3 slices of 0.75 -> after the 0.25 snap: 0.75 each
    REQUIRE (std::abs (out.front().lengthBeats - 0.75) < 1.0e-9);
}
