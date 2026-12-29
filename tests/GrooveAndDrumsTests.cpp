#include "MusicTheory/TimeSignature.h"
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
    REQUIRE (ballad.front().rhythm == progression::RhythmPattern::Arpeggio);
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

TEST_CASE ("Drum patterns: a big library, every row exactly one bar of its time signature, sensible content")
{
    REQUIRE (drums::numPatterns >= 100);
    REQUIRE (juce::String (drums::pattern (0).name) == "Boom Bap");      // the first sixteen never move
    REQUIRE (juce::String (drums::pattern (15).name) == "Reggae");
    std::set<std::string> names;
    std::vector<int> perSig (static_cast<size_t> (timesig::count), 0);
    for (int p = 0; p < drums::numPatterns; ++p)
    {
        const int sig = drums::patternSigIndex (p);
        const int steps = drums::stepsPerBar (timesig::info (sig).beats);
        REQUIRE (std::strcmp (timesig::info (sig).name, drums::pattern (p).sig) == 0);
        REQUIRE (drums::patternSteps (p) == steps);
        REQUIRE (drums::pattern (p).popularity >= 1);
        REQUIRE (drums::pattern (p).popularity <= 5);
        REQUIRE (juce::String (drums::pattern (p).note).isNotEmpty());
        REQUIRE (names.insert (drums::pattern (p).name).second);          // unique names
        ++perSig[static_cast<size_t> (sig)];
        int hits = 0;
        for (int r = 0; r < drums::numRows; ++r)
        {
            REQUIRE (static_cast<int> (std::strlen (drums::pattern (p).rows[r])) == steps);
            for (int s = 0; s < steps; ++s)
                if (drums::hitVelocity (p, r, s) > 0) ++hits;
        }
        REQUIRE (hits >= 3);
        int kicks = 0;
        for (int s = 0; s < steps; ++s) if (drums::hitVelocity (p, 0, s) > 0) ++kicks;
        REQUIRE (kicks >= 1);
    }
    for (int n : perSig) REQUIRE (n >= 4);       // every time signature has a real choice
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

TEST_CASE ("Drums: kits and sounds stay finite and bounded; closed hat chokes open hat")
{
    drums::DrumSynth synth; synth.prepare (44100.0);
    REQUIRE (drums::numKits == 12);
    for (int kit = -1; kit < drums::numKits; ++kit)
        for (int snd = 0; snd <= static_cast<int> (drums::Sound::Beep); ++snd)
        {
            synth.reset();
            synth.trigger (static_cast<drums::Sound> (snd), 1.0f, 1.0f, kit, true);
            juce::AudioBuffer<float> b (1, 22050); b.clear();
            synth.render (b, 0, 22050);
            float peak = 0.0f; double dc = 0.0;
            for (int i = 0; i < 22050; ++i) { const float v = b.getSample (0, i); REQUIRE (std::isfinite (v)); peak = std::max (peak, std::abs (v)); dc += v; }
            REQUIRE (peak <= 1.001f);
            REQUIRE (std::abs (dc / 22050.0) < 0.01);
        }

    const auto lateLevel = [&] (bool withOpen)
    {
        synth.reset();
        if (withOpen) synth.trigger (drums::Sound::HatOpen, 1.0f, 1.0f, 1);
        synth.trigger (drums::Sound::HatClosed, 1.0f, 1.0f, 1);
        juce::AudioBuffer<float> b (1, 12000); b.clear();
        synth.render (b, 0, 12000);
        float late = 0.0f;
        for (int i = 6000; i < 12000; ++i) late = std::max (late, std::abs (b.getSample (0, i)));
        return late;
    };
    // the open hat's long ring is cut by the closed hat: what is left is just the closed hat's own tail
    REQUIRE (lateLevel (true) < lateLevel (false) * 1.15f + 0.002f);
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

TEST_CASE ("Groove library: every groove has a category, a note, a pattern length and a real drum pattern; none lost")
{
    REQUIRE (groove::numGrooves >= 40);
    REQUIRE (groove::numGrooves <= groove::grooveCapacity);
    REQUIRE (groove::noneIndex == 64);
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
        REQUIRE (in.patternBeats > 1.9);
        bool drumFound = false;
        for (int p = 0; p < drums::numPatterns; ++p) drumFound = drumFound || std::strcmp (drums::pattern (p).name, in.drum) == 0;
        REQUIRE (drumFound);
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


TEST_CASE ("Groove library: every time signature has grooves written for its bar length")
{
    for (int t = 0; t < timesig::count; ++t)
    {
        int n = 0;
        for (int g = 0; g < groove::numGrooves; ++g)
            if (std::abs (groove::info (g).patternBeats - timesig::info (t).beats) < 0.01) ++n;
        INFO (timesig::info (t).name);
        REQUIRE (n >= 1);
    }
}

TEST_CASE ("Every groove, in every time signature, keeps the total length and never makes a sliver")
{
    for (int t = 0; t < timesig::count; ++t)
    {
        const double bar = timesig::info (t).beats;
        std::vector<progression::ChordEvent> src = fourChords (bar);
        for (int g = 0; g < groove::numGrooves; ++g)
        {
            groove::Options o; o.beatsPerBar = bar; o.matchTimeSig = true; o.swing = 0.5f; o.fillBars = 2;
            const auto out = groove::apply (src, g, o, 3u);
            INFO (timesig::info (t).name << " / " << groove::grooveName (g));
            REQUIRE (std::abs (total (out) - 4.0 * bar) < 1.0e-6);
            for (const auto& e : out) REQUIRE (e.lengthBeats >= 0.125 - 1.0e-9);
        }
    }
}

TEST_CASE ("Time signatures: table is sane and the first three never move")
{
    REQUIRE (timesig::count >= 10);
    REQUIRE (juce::String (timesig::info (timesig::defaultIndex).name) == "4/4");
    REQUIRE (juce::String (timesig::info (0).name) == "2/4");
    REQUIRE (juce::String (timesig::info (1).name) == "3/4");
    // the legacy order maps onto the same signatures
    const char* legacy[] = { "4/4", "3/4", "6/8", "2/4", "5/4", "6/4", "7/4", "12/8", "9/8", "7/8", "5/8" };
    for (int i = 0; i < 11; ++i)
        REQUIRE (juce::String (timesig::info (timesig::fromLegacyIndex (i)).name) == legacy[i]);
    for (int t = 0; t < timesig::count; ++t)
    {
        const auto& i = timesig::info (t);
        // beats must equal numerator/denominator in quarter notes
        REQUIRE (std::abs (i.beats - i.numerator * 4.0 / i.denominator) < 1.0e-9);
        REQUIRE (drums::stepsPerBar (i.beats) >= 8);
    }
}

TEST_CASE ("RhythmEngine metronome: clicks follow the signature (12/8 clicks every dotted beat, 7/8 every eighth), accent on bar start")
{
    constexpr double sr = 48000.0;
    const double beatsPerSample = 120.0 / 60.0 / sr;
    const auto clicks = [&] (double bpb, double clickBeats, double beatsToRender)
    {
        drums::RhythmSettings s; s.metroOn = true; s.beatsPerBar = bpb; s.clickBeats = clickBeats; s.metroVolume = 1.0f; s.metroSound = 0;
        drums::RhythmEngine e; e.prepare (sr);
        const int n = static_cast<int> (beatsToRender / beatsPerSample);
        juce::AudioBuffer<float> b (1, n); b.clear();
        juce::MidiBuffer midi;
        e.renderSpan (s, b, nullptr, 0, n, 0.0, beatsPerSample);
        // count onsets: a sample far louder than 100 samples ago
        int onsets = 0; float quiet = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float v = std::abs (b.getSample (0, i));
            if (v > 0.05f && quiet <= 0.0f) { ++onsets; quiet = 0.15f * (float) sr; }
            quiet -= 1.0f;
        }
        return onsets;
    };
    REQUIRE (clicks (6.0, 1.5, 6.0) == 4);      // 12/8: four clicks a bar
    REQUIRE (clicks (4.5, 1.5, 4.5) == 3);      // 9/8: three
    REQUIRE (clicks (3.5, 0.5, 3.5) == 7);      // 7/8: seven eighths
    REQUIRE (clicks (4.0, 1.0, 4.0) == 4);
}

TEST_CASE ("muting the drums fades the ringing hits, it does not click", "[drums][clicks]")
{
    drums::DrumSynth synth;
    synth.prepare (48000.0);
    juce::AudioBuffer<float> buffer (2, 24000);
    buffer.clear();

    synth.trigger (drums::Sound::Kick, 0.9f, 1.0f, 0, false);
    synth.trigger (drums::Sound::HatOpen, 0.9f, 1.0f, 0, false);
    synth.render (buffer, 0, 3000);
    synth.setMasterGain (0.0f);          // the drums are soloed away
    synth.render (buffer, 3000, 3000);
    synth.render (buffer, 6000, 18000);

    float maxStep = 0.0f, tail = 0.0f;
    for (int i = 3001; i < 24000; ++i)
        maxStep = std::max (maxStep, std::abs (buffer.getSample (0, i) - buffer.getSample (0, i - 1)));
    for (int i = 9000; i < 24000; ++i)
        tail = std::max (tail, std::abs (buffer.getSample (0, i)));

    CHECK (maxStep < 0.1f);   // a ramp over ~20 ms: no jump
    CHECK (tail < 1.0e-4f);   // and it is silent afterwards
}
