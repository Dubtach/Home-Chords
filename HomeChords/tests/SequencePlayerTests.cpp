#include <set>
#include "Timeline/SequencePlayer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstdlib>
#include <vector>

using namespace timeline;
using namespace progression;

// =============================================================================
// SequencePlayer is the riskiest piece of the project (audio-thread, sample-
// accurate scheduling), so these tests drive it exactly the way processBlock
// does -- fixed-size blocks, absolute sample positions reconstructed from the
// MIDI buffer -- and check timing and note balance, not just "something came
// out".
// =============================================================================

namespace
{
    constexpr double sampleRate = 48000.0;

    struct LoggedMidi
    {
        bool isOn = false;
        int note = 0;
        long long sample = 0;
        int velocity = 0;
        int channel = 1;
    };

    struct Harness
    {
        SequencePlayer player;
        ProgressionModel model;
        midiengine::NoteLedger ledger;
        std::vector<LoggedMidi> log;
        long long samplesRendered = 0;

        explicit Harness (double tempoBpm = 120.0)
        {
            player.prepare (sampleRate);
            player.setTempoBpm (tempoBpm);
            player.setLooping (false);
            player.setLoopRange (0.0, 16.0);
            player.setPlaying (true);
        }

        void run (long long totalSamples, int blockSize)
        {
            long long done = 0;

            while (done < totalSamples)
            {
                const int n = static_cast<int> (std::min<long long> (blockSize, totalSamples - done));

                juce::MidiBuffer midi;
                player.advanceAndRender (model, midi, ledger, 1, n, 1, nullptr);

                for (const auto metadata : midi)
                {
                    const auto message = metadata.getMessage();

                    if (message.isNoteOn() || message.isNoteOff())
                    {
                        // A host may drop or mis-time events positioned
                        // outside the block, so this is a hard requirement.
                        REQUIRE (metadata.samplePosition >= 0);
                        REQUIRE (metadata.samplePosition < n);

                        log.push_back ({ message.isNoteOn(), message.getNoteNumber(), samplesRendered + metadata.samplePosition,
                                         static_cast<int> (message.getVelocity()), message.getChannel() });
                    }
                }

                samplesRendered += n;
                done += n;
            }
        }

        std::vector<LoggedMidi> filtered (bool on, int note) const
        {
            std::vector<LoggedMidi> result;
            for (const auto& entry : log)
                if (entry.isOn == on && entry.note == note)
                    result.push_back (entry);
            return result;
        }

        int count (bool on) const
        {
            return static_cast<int> (std::count_if (log.begin(), log.end(), [on] (const LoggedMidi& e) { return e.isOn == on; }));
        }
    };

    ChordEvent makeEvent (double start, double length, int rootPitchClass = 0)
    {
        ChordEvent event;
        event.rootPitchClass = rootPitchClass;
        event.quality = musictheory::ChordQuality::Major;
        event.startBeats = start;
        event.lengthBeats = length;
        return event;
    }

    // 120 BPM at 48 kHz -> 1 beat = 24000 samples.
    constexpr long long samplesPerBeat = 24000;
}

TEST_CASE ("A sustained chord starts and ends at its exact sample", "[sequencer]")
{
    Harness h;
    h.model.addEvent (makeEvent (1.0, 2.0));   // beats 1..3

    h.run (samplesPerBeat * 4, 512);

    REQUIRE (h.count (true) == 3);    // C major triad
    REQUIRE (h.count (false) == 3);

    for (const auto& entry : h.log)
    {
        const long long expected = entry.isOn ? samplesPerBeat * 1 : samplesPerBeat * 3;
        CHECK (std::llabs (entry.sample - expected) <= 1);
    }

    CHECK_FALSE (h.ledger.isAnythingSounding());
}

TEST_CASE ("Sample-accurate timing does not depend on block size", "[sequencer]")
{
    for (const int blockSize : { 32, 64, 441, 512, 1000, 2048 })
    {
        Harness h;
        h.model.addEvent (makeEvent (0.5, 1.0));

        h.run (samplesPerBeat * 3, blockSize);

        REQUIRE (h.count (true) == 3);
        for (const auto& entry : h.log)
        {
            const long long expected = entry.isOn ? samplesPerBeat / 2 : samplesPerBeat * 3 / 2;
            INFO ("block size " << blockSize);
            CHECK (std::llabs (entry.sample - expected) <= 1);
        }
    }
}

TEST_CASE ("Looping repeats with exact period regardless of block size", "[sequencer][loop]")
{
    // Loop is 0..4 beats = 96000 samples. Every restart of the event at
    // beat 0 must land exactly one loop-length after the previous one --
    // the remainder of the block that crosses the loop end has to carry
    // over into the next pass rather than being thrown away.
    constexpr long long loopSamples = samplesPerBeat * 4;

    for (const int blockSize : { 64, 441, 512, 1000, 2048 })
    {
        Harness h;
        h.player.setLooping (true);
        h.player.setLoopRange (0.0, 4.0);
        h.model.addEvent (makeEvent (0.0, 2.0));

        h.run (loopSamples * 4 + 100, blockSize);

        const auto onsets = h.filtered (true, 60);   // C4 is the root of a C major triad in root position
        REQUIRE (onsets.size() >= 4);

        INFO ("block size " << blockSize);
        for (size_t i = 0; i < onsets.size(); ++i)
            CHECK (std::llabs (onsets[i].sample - static_cast<long long> (i) * loopSamples) <= 1);
    }
}

TEST_CASE ("An event running past the loop end is cut at the wrap without stuck notes", "[sequencer][loop]")
{
    Harness h;
    h.player.setLooping (true);
    h.player.setLoopRange (0.0, 4.0);
    h.model.addEvent (makeEvent (2.0, 6.0));   // 2..8, longer than the loop

    h.run (samplesPerBeat * 4 * 3, 512);

    CHECK (h.count (true) == h.count (false) + (h.ledger.isAnythingSounding() ? 3 : 0));

    // Ends of passes must be released at the loop boundary, not carried over.
    const auto offs = h.filtered (false, 60);
    REQUIRE (offs.size() >= 2);
    CHECK (std::llabs (offs[0].sample - samplesPerBeat * 4) <= 1);
}

TEST_CASE ("Deleting a sounding event releases its notes", "[sequencer]")
{
    Harness h;
    const auto id = h.model.addEvent (makeEvent (0.0, 8.0));

    h.run (samplesPerBeat, 512);
    REQUIRE (h.ledger.isAnythingSounding());

    h.model.removeEvent (id);
    h.run (1024, 512);

    CHECK_FALSE (h.ledger.isAnythingSounding());
    CHECK (h.count (true) == h.count (false));
}

TEST_CASE ("releaseAllNotes silences everything the player started and nothing else", "[sequencer]")
{
    Harness h;
    h.model.addEvent (makeEvent (0.0, 8.0));
    h.run (2048, 512);
    REQUIRE (h.ledger.isAnythingSounding());

    // A note that belongs to someone else (e.g. live keyboard play).
    juce::MidiBuffer midi;
    h.ledger.noteOn (midi, 1, 100, 90, 0);

    h.player.releaseAllNotes (midi, h.ledger, 1);

    CHECK (h.ledger.getCount (100) == 1);
    CHECK (h.ledger.getCount (60) == 0);
    CHECK (h.ledger.getCount (64) == 0);
    CHECK (h.ledger.getCount (67) == 0);
}

TEST_CASE ("Disabled events never sound", "[sequencer]")
{
    Harness h;
    auto event = makeEvent (0.0, 2.0);
    event.enabled = false;
    h.model.addEvent (event);

    h.run (samplesPerBeat * 3, 512);

    CHECK (h.log.empty());
}

TEST_CASE ("Shrinking the loop below the playhead wraps instead of running away", "[sequencer][loop]")
{
    Harness h;
    h.player.setLooping (true);
    h.player.setLoopRange (0.0, 16.0);
    h.model.addEvent (makeEvent (0.0, 1.0));

    h.run (samplesPerBeat * 6, 512);
    h.player.setLoopRange (0.0, 2.0);   // playhead is at ~6 beats, now past the end
    h.run (samplesPerBeat * 2, 512);

    CHECK (h.player.getPositionBeats() < 2.0);
    CHECK (h.count (true) == h.count (false) + (h.ledger.isAnythingSounding() ? 3 : 0));
}

TEST_CASE ("Arpeggio plays one note per step, ascending for Up", "[sequencer][arp]")
{
    Harness h;
    auto event = makeEvent (0.0, 4.0);
    event.rhythm = RhythmPattern::Arpeggio;
    event.arpMode = ArpMode::Up;
    event.arpRateBeats = 0.5;   // 12000 samples
    h.model.addEvent (event);

    h.run (samplesPerBeat * 4 + 1024, 512);   // a little past the event's end so the final block releases it

    std::vector<int> notesInOrder;
    for (const auto& entry : h.log)
        if (entry.isOn)
            notesInOrder.push_back (entry.note);

    REQUIRE (notesInOrder.size() >= 6);
    CHECK (notesInOrder[0] == 60);
    CHECK (notesInOrder[1] == 64);
    CHECK (notesInOrder[2] == 67);
    CHECK (notesInOrder[3] == 60);   // wraps around

    CHECK_FALSE (h.ledger.isAnythingSounding());
}

// ---- scheduler: strum, humanize, gate ---------------------------------------

TEST_CASE ("Strum spreads notes over 18 ms steps even when blocks are far shorter", "[sequencer][strum]")
{
    // 18 ms = 864 samples at 48 kHz; a 64-sample block is 1.3 ms. The later
    // notes are due many blocks after the event starts, so they must wait in
    // the scheduler instead of being written past the end of a block.
    for (const int blockSize : { 32, 64, 441, 2048 })
    {
        Harness h;
        auto event = makeEvent (0.0, 4.0);
        event.rhythm = RhythmPattern::Strum;
        h.model.addEvent (event);

        h.run (samplesPerBeat * 5, blockSize);

        INFO ("block size " << blockSize);
        const auto on60 = h.filtered (true, 60);
        const auto on64 = h.filtered (true, 64);
        const auto on67 = h.filtered (true, 67);
        REQUIRE (on60.size() == 1);
        REQUIRE (on64.size() == 1);
        REQUIRE (on67.size() == 1);

        CHECK (std::llabs (on60[0].sample - 0) <= 1);
        CHECK (std::llabs (on64[0].sample - 864) <= 1);
        CHECK (std::llabs (on67[0].sample - 1728) <= 1);

        CHECK (h.count (true) == h.count (false));
        CHECK_FALSE (h.ledger.isAnythingSounding());
    }
}

TEST_CASE ("A strum notes still waiting when its event ends are dropped, never stuck", "[sequencer][strum]")
{
    Harness h;
    auto event = makeEvent (0.0, 0.0625);   // 1500 samples: ends before the 3rd note (1728)
    event.rhythm = RhythmPattern::Strum;
    h.model.addEvent (event);

    h.run (samplesPerBeat * 2, 64);

    CHECK (h.count (true) == h.count (false));
    CHECK (h.filtered (true, 67).empty());
    CHECK_FALSE (h.ledger.isAnythingSounding());
}

TEST_CASE ("Humanize delays onsets (never early) and varies velocity, deterministically", "[sequencer][humanize]")
{
    const auto runOnce = [] (float timingMs, float velAmount)
    {
        Harness h;
        h.player.setHumanize (timingMs, velAmount);
        h.model.addEvent (makeEvent (0.0, 1.0));
        h.model.addEvent (makeEvent (1.0, 1.0, 5));
        h.model.addEvent (makeEvent (2.0, 1.0, 7));
        h.run (samplesPerBeat * 4, 128);
        return h.log;
    };

    SECTION ("timing: 0..20 ms late, not all identical")
    {
        const auto log = runOnce (20.0f, 0.0f);
        int lateCount = 0;

        for (const auto& entry : log)
        {
            if (! entry.isOn)
                continue;

            const long long nominal = (entry.sample / samplesPerBeat) * samplesPerBeat;
            const long long late = entry.sample - nominal;
            CHECK (late >= 0);
            CHECK (late <= 960 + 1);   // 20 ms at 48 kHz
            lateCount += late > 1 ? 1 : 0;
        }

        CHECK (lateCount > 0);
    }

    SECTION ("velocity: stays in range, actually varies")
    {
        const auto log = runOnce (0.0f, 0.3f);
        int lowest = 127, highest = 0;

        for (const auto& entry : log)
            if (entry.isOn)
            {
                CHECK (entry.velocity >= 1);
                CHECK (entry.velocity <= 127);
                lowest = std::min (lowest, entry.velocity);
                highest = std::max (highest, entry.velocity);
            }

        CHECK (highest > lowest);
    }

    SECTION ("the same progression humanizes identically every time")
    {
        const auto a = runOnce (15.0f, 0.2f);
        const auto b = runOnce (15.0f, 0.2f);
        REQUIRE (a.size() == b.size());

        for (size_t i = 0; i < a.size(); ++i)
        {
            CHECK (a[i].sample == b[i].sample);
            CHECK (a[i].velocity == b[i].velocity);
            CHECK (a[i].note == b[i].note);
        }
    }

    SECTION ("nothing is left sounding")
    {
        Harness h;
        h.player.setHumanize (50.0f, 0.5f);
        auto event = makeEvent (0.0, 0.0625);   // shorter than the maximum delay
        h.model.addEvent (event);
        h.run (samplesPerBeat * 2, 64);
        CHECK (h.count (true) == h.count (false));
        CHECK_FALSE (h.ledger.isAnythingSounding());
    }
}

TEST_CASE ("Arp gate shortens each step's note", "[sequencer][arp]")
{
    Harness h;
    auto event = makeEvent (0.0, 4.0);
    event.rhythm = RhythmPattern::Arpeggio;
    event.arpMode = ArpMode::Up;
    event.arpRateBeats = 0.5;   // 12000 samples per step
    event.arpGate = 0.5;        // held for 6000
    h.model.addEvent (event);

    h.run (samplesPerBeat * 4 + 1024, 512);

    const auto ons = h.filtered (true, 60);
    const auto offs = h.filtered (false, 60);
    REQUIRE (! ons.empty());
    REQUIRE (! offs.empty());

    CHECK (std::llabs (ons[0].sample - 0) <= 1);
    CHECK (std::llabs (offs[0].sample - 6000) <= 1);
    CHECK (h.count (true) == h.count (false));
    CHECK_FALSE (h.ledger.isAnythingSounding());
}

TEST_CASE ("The sequencer honours the voicing style", "[sequencer][voicing]")
{
    Harness h;
    h.player.setVoicingStyle (musictheory::VoicingStyle::Open);
    h.model.addEvent (makeEvent (0.0, 1.0));
    h.run (samplesPerBeat * 2, 512);

    CHECK (h.filtered (true, 52).size() == 1);   // E3 (dropped an octave)
    CHECK (h.filtered (true, 60).size() == 1);
    CHECK (h.filtered (true, 67).size() == 1);
    CHECK (h.filtered (true, 64).empty());
}

TEST_CASE ("A custom slash bass sounds below a seventh chord too", "[sequencer][bass]")
{
    Harness h;
    auto event = makeEvent (0.0, 1.0);
    event.extension = musictheory::Extension::MajorSeventh;   // 4 tones
    event.bassMode = BassMode::Custom;
    event.customBassPitchClass = 7;   // G
    h.model.addEvent (event);
    h.run (samplesPerBeat * 2, 512);

    CHECK (h.count (true) == 5);
    CHECK (h.filtered (true, 55).size() == 1);   // G3, the G just below the chord's C4
}

// ---- host sync --------------------------------------------------------------

TEST_CASE ("Host sync starts, follows, relocates and stops with the host", "[sequencer][host]")
{
    Harness h;
    h.player.setPlaying (false);
    h.model.addEvent (makeEvent (0.0, 4.0));
    h.model.addEvent (makeEvent (8.0, 4.0, 7));

    SequencePlayer::HostTransport host;
    host.valid = true;
    host.playing = true;
    host.ppq = 0.0;
    host.bpm = 90.0;

    juce::MidiBuffer scratch;
    h.player.syncToHost (host, scratch, h.ledger, 1);
    CHECK (h.player.isPlaying());
    CHECK (h.player.getTempoBpm() == 90.0);
    CHECK (h.player.getPositionBeats() == 0.0);

    SECTION ("it plays the progression from the host position")
    {
        h.run (24000, 512);   // 0.5 s at 90 bpm -> 0.75 beats
        CHECK (h.count (true) == 3);
        CHECK (h.player.getPositionBeats() > 0.7);
        CHECK (h.player.getPositionBeats() < 0.8);

        // Host keeps going exactly where we are: no re-seek, no note cut.
        host.ppq = h.player.getPositionBeats();
        juce::MidiBuffer m;
        h.player.syncToHost (host, m, h.ledger, 1);
        CHECK (m.isEmpty());
        CHECK (h.ledger.isAnythingSounding());
    }

    SECTION ("a host locate releases the sounding chord and jumps")
    {
        h.run (4096, 512);
        REQUIRE (h.ledger.isAnythingSounding());

        host.ppq = 8.0;
        juce::MidiBuffer m;
        h.player.syncToHost (host, m, h.ledger, 1);

        CHECK_FALSE (h.ledger.isAnythingSounding());
        CHECK (h.player.getPositionBeats() == 8.0);

        h.run (2048, 512);
        CHECK (h.filtered (true, 71).size() == 1);   // the G chord (its B) at beat 8
    }

    SECTION ("host stop silences and stops the player")
    {
        h.run (4096, 512);
        REQUIRE (h.ledger.isAnythingSounding());

        host.playing = false;
        juce::MidiBuffer m;
        h.player.syncToHost (host, m, h.ledger, 1);

        CHECK_FALSE (h.player.isPlaying());
        CHECK_FALSE (h.ledger.isAnythingSounding());
    }

    SECTION ("a host with no transport info counts as stopped")
    {
        host.valid = false;
        juce::MidiBuffer m;
        h.player.syncToHost (host, m, h.ledger, 1);
        CHECK_FALSE (h.player.isPlaying());
    }
}

// =============================================================================
// Voice-leading between sequenced chords
// =============================================================================

namespace
{
    std::vector<int> onsetNotes (const Harness& h, long long sample)
    {
        std::vector<int> notes;
        for (const auto& e : h.log)
            if (e.isOn && std::llabs (e.sample - sample) <= 1)
                notes.push_back (e.note);
        std::sort (notes.begin(), notes.end());
        return notes;
    }
}

TEST_CASE ("Sequenced chords voice-lead when auto-inversion is on", "[sequencer][voiceleading]")
{
    // C major then G major: root position G sits well above C, so the
    // nearest G-major inversion should be lower than root position.
    const auto build = [] (bool autoInvert)
    {
        auto h = std::make_unique<Harness>();
        h->player.setAutoInversion (autoInvert);
        h->model.addEvent (makeEvent (0.0, 4.0, 0));   // C
        h->model.addEvent (makeEvent (4.0, 4.0, 7));   // G
        h->run (samplesPerBeat * 9, 512);
        return h;
    };

    const auto off = build (false);
    const auto on = build (true);

    // The notes actually sounding just after the second chord starts (a
    // common tone with the first chord stays held and is not re-triggered,
    // so counting Note Ons would undercount).
    const auto soundingAfter = [] (const Harness& h, long long sample)
    {
        std::vector<int> notes;
        for (const auto& e : h.log)
        {
            if (e.sample > sample)
                break;

            if (e.isOn)
                notes.push_back (e.note);
            else
                notes.erase (std::remove (notes.begin(), notes.end(), e.note), notes.end());
        }
        return notes;
    };

    const auto mean = [] (const std::vector<int>& v)
    {
        double sum = 0.0;
        for (int n : v) sum += n;
        return v.empty() ? -1.0 : sum / static_cast<double> (v.size());
    };

    const auto offG = soundingAfter (*off, samplesPerBeat * 4 + 10);
    const auto onG = soundingAfter (*on, samplesPerBeat * 4 + 10);

    REQUIRE (offG.size() == 3);
    REQUIRE (onG.size() == 3);

    // Off: plain root position. On: closer to the first chord's centre.
    const double cCentre = mean (soundingAfter (*on, 10));
    CHECK (std::abs (mean (onG) - cCentre) < std::abs (mean (offG) - cCentre));

    // The first chord has nothing to lead from, so it is identical either way.
    CHECK (onsetNotes (*on, 0) == onsetNotes (*off, 0));

    // And nothing hangs.
    CHECK_FALSE (on->ledger.isAnythingSounding());
}

TEST_CASE ("Voice-leading restarts on every loop pass, so passes are identical", "[sequencer][voiceleading][loop]")
{
    Harness h;
    h.player.setAutoInversion (true);
    h.player.setLooping (true);
    h.player.setLoopRange (0.0, 8.0);
    h.model.addEvent (makeEvent (0.0, 4.0, 0));
    h.model.addEvent (makeEvent (4.0, 4.0, 7));

    const long long pass = samplesPerBeat * 8;
    h.run (pass * 3 + 100, 512);

    const auto first = onsetNotes (h, 0);
    CHECK (onsetNotes (h, pass) == first);
    CHECK (onsetNotes (h, pass * 2) == first);
    CHECK (onsetNotes (h, samplesPerBeat * 4 + pass) == onsetNotes (h, samplesPerBeat * 4));
}

TEST_CASE ("Bass = Root forces root position even with auto-inversion on", "[sequencer][voiceleading]")
{
    Harness h;
    h.player.setAutoInversion (true);
    h.model.addEvent (makeEvent (0.0, 4.0, 0));

    auto g = makeEvent (4.0, 4.0, 7);
    g.bassMode = BassMode::Root;
    h.model.addEvent (g);

    h.run (samplesPerBeat * 9, 512);

    const auto notes = onsetNotes (h, samplesPerBeat * 4);
    REQUIRE (notes.size() == 3);
    CHECK (notes[0] % 12 == 7);   // G is the lowest note
}

TEST_CASE ("Two neighbouring chords that share a note play it as two separate notes", "[sequencer]")
{
    // C major (C E G) then A minor (A C E): C and E are in both chords. Each chord must
    // play its own C and E -- not one note that runs on through both chords.
    for (const int blockSize : { 64, 512, 4096 })
    {
        Harness h;
        h.player.setAutoInversion (true);   // Smooth folds A minor to C E A, so it shares C and E with C major
        h.model.addEvent (makeEvent (0.0, 2.0, 0));

        ChordEvent minor = makeEvent (2.0, 2.0, 9);
        minor.quality = musictheory::ChordQuality::Minor;
        h.model.addEvent (minor);

        h.run (samplesPerBeat * 5, blockSize);

        // Notes are chosen by the voicing, so find the pitch classes shared by both chords.
        int sharedPitches = 0;
        for (int note = 0; note < 128; ++note)
        {
            const auto ons = h.filtered (true, note);
            const auto offs = h.filtered (false, note);

            REQUIRE (ons.size() == offs.size());

            if (ons.size() >= 2)
            {
                ++sharedPitches;
                // First note ends exactly where the second begins, and the second starts at the boundary.
                CHECK (std::llabs (ons[1].sample - samplesPerBeat * 2) <= 1);
                CHECK (std::llabs (offs[0].sample - samplesPerBeat * 2) <= 1);
                CHECK (std::llabs (offs[1].sample - samplesPerBeat * 4) <= 1);
            }
        }

        CHECK (sharedPitches >= 1);
        CHECK_FALSE (h.ledger.isAnythingSounding());
    }
}

// ---- the Layer (a generated second voice above the chords) -------------------------------------

#include "Layer/LayerEngine.h"

namespace
{
    int majorMask()
    {
        int m = 0;
        for (int pc : { 0, 2, 4, 5, 7, 9, 11 }) m |= 1 << pc;
        return m;
    }

    layer::Settings melodySettings (double beatsPerBar = 4.0)
    {
        layer::Settings s;
        s.on = true;
        s.overRests = false;
        s.scaleMask = majorMask();
        s.beatsPerBar = beatsPerBar;
        return s;
    }
}

TEST_CASE ("Layer melody: in key, above the chords, silent over rests, deterministic")
{
    std::vector<ChordEvent> events { makeEvent (0.0, 4.0, 0), makeEvent (4.0, 4.0, 7), makeEvent (8.0, 4.0, 2), makeEvent (12.0, 4.0, 5) };
    events[2].rest = true;
    events[2].enabled = false;

    SequencePlayer player;
    const auto voiced = player.voiceForDisplay (events, 0);
    auto s = melodySettings();
    const auto notes = layer::generate (events, voiced, s);

    REQUIRE (! notes.empty());

    // With "keep playing over rests" on, the line also runs through the rest block, in key.
    {
        auto over = s;
        over.overRests = true;
        bool overRest = false;
        for (int seed = 1; seed <= 4; ++seed)
        {
            over.seed = seed;
            for (const auto& n : layer::generate (events, voiced, over))
            {
                REQUIRE ((majorMask() & (1 << (n.pitch % 12))) != 0);
                overRest = overRest || (n.start >= 8.0 - 1e-9 && n.start < 12.0 - 1e-9);
            }
        }
        REQUIRE (overRest);
    }

    for (const auto& n : notes)
    {
        REQUIRE (! (n.start >= 8.0 - 1e-9 && n.start < 12.0 - 1e-9));   // nothing over the rest
        REQUIRE ((majorMask() & (1 << (n.pitch % 12))) != 0);            // in the key
        REQUIRE (n.length > 0.0);
        REQUIRE (n.velocity >= 1);
        REQUIRE (n.velocity <= 127);
        REQUIRE (n.pitch > voiced[0].front());
        REQUIRE (n.start + n.length <= 16.0 + 1e-9);
    }

    // sorted by start, and the same input gives the same notes
    for (size_t i = 1; i < notes.size(); ++i)
        REQUIRE (notes[i].start >= notes[i - 1].start);

    const auto again = layer::generate (events, voiced, s);
    REQUIRE (again.size() == notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
        REQUIRE (again[i].pitch == notes[i].pitch);

    // a new seed gives another line; "off" gives nothing
    bool differs = false;
    for (int seed = 2; seed < 8 && ! differs; ++seed)
    {
        s.seed = seed;
        const auto other = layer::generate (events, voiced, s);
        differs = other.size() != notes.size();
        for (size_t i = 0; ! differs && i < notes.size(); ++i)
            differs = other[i].pitch != notes[i].pitch || other[i].start != notes[i].start;
    }
    REQUIRE (differs);
    s.on = false;
    REQUIRE (layer::generate (events, voiced, s).empty());
}

TEST_CASE ("Layer melody is sparse by default, varied in length and velocity, and busier when asked")
{
    std::vector<ChordEvent> events;
    for (int i = 0; i < 8; ++i) events.push_back (makeEvent (i * 4.0, 4.0, i % 2 ? 7 : 0));
    SequencePlayer player;
    const auto voiced = player.voiceForDisplay (events, 0);

    size_t sparseTotal = 0, busyTotal = 0;
    std::set<int> lengths, velocities;

    for (int seed = 1; seed <= 6; ++seed)
    {
        auto s = melodySettings();
        s.seed = seed;
        const auto sparse = layer::generate (events, voiced, s);
        sparseTotal += sparse.size();
        for (const auto& n : sparse) { lengths.insert (static_cast<int> (n.length * 100)); velocities.insert (n.velocity); }
        s.busy = 100;
        busyTotal += layer::generate (events, voiced, s).size();
    }

    REQUIRE (sparseTotal < busyTotal);
    REQUIRE (sparseTotal / 6 <= 32 * 2);      // 8 bars: well under a note per beat
    REQUIRE (lengths.size() >= 4);
    REQUIRE (velocities.size() >= 5);
}

TEST_CASE ("Layer melody follows the time signature, key and range for every setting")
{
    for (const double bar : { 3.0, 4.0, 5.0, 6.0, 7.0 })
    {
        std::vector<ChordEvent> events;
        for (int i = 0; i < 6; ++i) events.push_back (makeEvent (i * bar, bar, (i * 5) % 12));
        events[3].rest = true; events[3].enabled = false;
        SequencePlayer player;
        const auto voiced = player.voiceForDisplay (events, 0);

        for (int length = 0; length < layer::numLengths; ++length)
            for (int busy : { 0, 50, 100 })
                for (int seed = 1; seed <= 3; ++seed)
                {
                    auto s = melodySettings (bar);
                    s.length = length; s.busy = busy; s.seed = seed; s.leaps = busy; s.repeat = 100 - busy;
                    const auto notes = layer::generate (events, voiced, s);
                    int lowest = 127, highest = 0;
                    for (const auto& n : notes)
                    {
                        REQUIRE ((majorMask() & (1 << (n.pitch % 12))) != 0);
                        REQUIRE (! (n.start >= 3 * bar - 1e-9 && n.start < 4 * bar - 1e-9));
                        REQUIRE (n.start + n.length <= 6 * bar + 1e-9);
                        lowest = std::min (lowest, n.pitch); highest = std::max (highest, n.pitch);
                    }
                    if (! notes.empty())
                        REQUIRE (highest - lowest <= 17);
                }
    }
}

TEST_CASE ("Layer notes are played by the player, in time, balanced, for any block size")
{
    for (const int block : { 64, 512, 4096 })
    {
        Harness h;
        h.model.addEvent (makeEvent (0.0, 4.0, 0));
        h.model.addEvent (makeEvent (4.0, 4.0, 5));

        const auto events = h.model.getEvents();
        const auto notes = layer::generate (events, h.player.voiceForDisplay (events, 0), melodySettings());
        REQUIRE (! notes.empty());

        h.player.setLayerNotes (notes);
        h.player.setLayerOn (true);
        h.run (static_cast<long long> (9.0 * 0.5 * sampleRate), block);

        for (const auto& n : notes)
            REQUIRE (! h.filtered (true, n.pitch).empty());

        REQUIRE (h.count (true) == h.count (false));
    }
}

TEST_CASE ("A rest event round-trips through the saved state")
{
    ChordEvent e = makeEvent (0.0, 1.0);
    e.rest = true;
    e.enabled = false;
    const auto back = ChordEvent::fromValueTree (e.toValueTree());
    REQUIRE (back.rest);
    REQUIRE (! back.enabled);
}

TEST_CASE ("Notes are tagged for the preview: lowest chord note = bass, layer notes = melody", "[sequencer][sounds]")
{
    Harness h;
    h.model.addEvent (makeEvent (0.0, 4.0, 0));
    const auto events = h.model.getEvents();
    const auto voiced = h.player.voiceForDisplay (events, 1);   // the Harness plays with octave offset 1

    auto s = melodySettings();
    const auto notes = layer::generate (events, voiced, s);
    REQUIRE (! notes.empty());
    h.player.setLayerNotes (notes);
    h.player.setLayerOn (true);
    h.run (static_cast<long long> (4.0 * samplesPerBeat), 512);

    const int lowest = voiced[0].front();
    REQUIRE (h.player.roleOfPitch (lowest) == 1);

    for (const auto& n : notes)
        if (std::find (voiced[0].begin(), voiced[0].end(), n.pitch) == voiced[0].end())
            REQUIRE (h.player.roleOfPitch (n.pitch) == 2);
}

TEST_CASE ("The melody can go out on its own MIDI channel, balanced, chords stay on theirs", "[sequencer][midi]")
{
    for (const int block : { 64, 512, 4096 })
    {
        Harness h;
        h.model.addEvent (makeEvent (0.0, 4.0, 0));
        h.model.addEvent (makeEvent (4.0, 4.0, 5));
        const auto events = h.model.getEvents();
        const auto voiced = h.player.voiceForDisplay (events, 0);
        const auto notes = layer::generate (events, voiced, melodySettings());
        REQUIRE (! notes.empty());

        h.player.setLayerNotes (notes);
        h.player.setLayerOn (true);
        h.player.setLayerChannel (3);
        h.run (static_cast<long long> (9.0 * samplesPerBeat), block);

        int melodyOn = 0, melodyOff = 0, chordOn = 0, chordOff = 0;
        for (const auto& e : h.log)
        {
            if (e.channel == 3) (e.isOn ? melodyOn : melodyOff)++;
            else
            {
                REQUIRE (e.channel == 1);
                (e.isOn ? chordOn : chordOff)++;
            }
        }

        REQUIRE (melodyOn >= static_cast<int> (notes.size()));   // every melody note, even where a chord holds the same pitch
        REQUIRE (melodyOn == melodyOff);
        REQUIRE (chordOn == chordOff);
        REQUIRE (chordOn > 0);
    }
}

TEST_CASE ("Smooth voicing: picks bass and octave only for chords left to it", "[sequencer][smooth]")
{
    Harness h;
    h.player.setAutoInversion (true);

    std::vector<ChordEvent> events { makeEvent (0.0, 4.0, 0), makeEvent (4.0, 4.0, 7), makeEvent (8.0, 4.0, 9) };
    std::vector<SequencePlayer::VoicePlan> plan;
    const auto smooth = h.player.voiceForDisplay (events, 0, &plan);
    REQUIRE (plan.size() == 3);
    CHECK (plan[0].inversion == 0);        // first chord: plain
    CHECK (plan[0].octaveShift == 0);
    CHECK (plan[1].smoothed);              // G after C is brought closer

    // A hand-set chord keeps exactly what it has.
    events[1].bassMode = BassMode::Root;
    events[1].voicingSet = true;
    plan.clear();
    const auto handSet = h.player.voiceForDisplay (events, 0, &plan);
    CHECK (plan[1].inversion == 0);
    CHECK (plan[1].octaveShift == 0);
    CHECK_FALSE (plan[1].smoothed);
    CHECK (handSet[1][0] % 12 == 7);

    // Smooth off: everything plain.
    h.player.setAutoInversion (false);
    for (auto& e : events) { e.voicingSet = false; e.bassMode = BassMode::InversionBass; }
    plan.clear();
    const auto plain = h.player.voiceForDisplay (events, 0, &plan);
    for (const auto& p : plan)
        CHECK ((p.inversion == 0 && p.octaveShift == 0 && ! p.smoothed));
    CHECK (plain[1][0] % 12 == 7);
}

TEST_CASE ("Bass = 7th puts the 7th in the bass of a seventh chord", "[sequencer][smooth]")
{
    Harness h;
    auto c7 = makeEvent (0.0, 4.0, 0);
    c7.extension = musictheory::Extension::MinorSeventh;
    c7.bassMode = BassMode::Seventh;
    c7.voicingSet = true;
    h.model.addEvent (c7);
    h.run (samplesPerBeat * 2, 512);

    const auto notes = onsetNotes (h, 0);
    REQUIRE (notes.size() == 4);
    CHECK (notes[0] % 12 == 10);   // Bb
}

#include "MusicTheory/Presets.h"

TEST_CASE ("Smooth voicing keeps one stable register: no octave jumps across the preset library", "[sequencer][smooth]")
{
    Harness h;
    h.player.setAutoInversion (true);
    int chords = 0, shifted = 0;

    for (const int tonic : { 0, 3, 6, 9, 11 })
        for (const auto& p : musictheory::getAllPresets())
        {
            const auto events = musictheory::buildProgressionFromPreset (p, tonic, musictheory::ScaleType::Major, 4.0, false).getEvents();
            std::vector<SequencePlayer::VoicePlan> plan;
            const auto voiced = h.player.voiceForDisplay (events, 0, &plan);

            for (size_t i = 0; i < plan.size(); ++i)
            {
                ++chords;
                shifted += plan[i].octaveShift != 0 ? 1 : 0;

                if (! events[i].rest && ! voiced[i].empty())
                {
                    CHECK (voiced[i].front() >= 45);
                    CHECK (voiced[i].back() <= 90);
                }
            }
        }

    CHECK (chords > 100);
    CHECK (shifted == 0);   // Smooth never moves a chord to another octave
}

TEST_CASE ("Smooth voicing moves the voices and the bass less than plain voicing", "[sequencer][smooth]")
{
    Harness h;
    double plainMove = 0.0, smoothMove = 0.0, plainBass = 0.0, smoothBass = 0.0;
    int pairs = 0;

    for (const int tonic : { 0, 2, 5, 7, 9, 10 })
        for (const auto& p : musictheory::getAllPresets())
        {
            const auto events = musictheory::buildProgressionFromPreset (p, tonic, musictheory::ScaleType::Major, 4.0, false).getEvents();

            const auto measure = [&] (bool smooth, double& move, double& bass)
            {
                h.player.setAutoInversion (smooth);
                const auto v = h.player.voiceForDisplay (events, 0);

                for (size_t i = 1; i < v.size(); ++i)
                {
                    if (v[i].empty() || v[i - 1].empty())
                        continue;

                    double a = 0.0, b = 0.0;
                    for (int n : v[i]) a += n;
                    for (int n : v[i - 1]) b += n;
                    move += std::abs (a / static_cast<double> (v[i].size()) - b / static_cast<double> (v[i - 1].size()));
                    bass += std::abs (v[i].front() - v[i - 1].front());
                }
            };

            measure (false, plainMove, plainBass);
            measure (true, smoothMove, smoothBass);
            pairs += static_cast<int> (events.size());
        }

    CHECK (pairs > 500);
    CHECK (smoothMove < plainMove);
    CHECK (smoothBass < plainBass);
}

TEST_CASE ("Smooth voicing folds every chord into the C3-B3 window, whatever came before it", "[sequencer][smooth]")
{
    Harness h;

    const auto chord = [] (int root, musictheory::ChordQuality q, musictheory::Extension ext = musictheory::Extension::None)
    {
        auto e = makeEvent (0.0, 4.0, root);
        e.quality = q;
        e.extension = ext;
        return e;
    };
    using Q = musictheory::ChordQuality;

    const auto notesOf = [&] (const std::vector<ChordEvent>& events, size_t index, bool smooth)
    {
        h.player.setAutoInversion (smooth);
        return h.player.voiceForDisplay (events, 0)[index];
    };

    SECTION ("C major scale chords with Smooth on")
    {
        CHECK (notesOf ({ chord (0, Q::Major) }, 0, true)  == std::vector<int> { 48, 52, 55 });   // C E G
        CHECK (notesOf ({ chord (2, Q::Minor) }, 0, true)  == std::vector<int> { 50, 53, 57 });   // D F A
        CHECK (notesOf ({ chord (5, Q::Major) }, 0, true)  == std::vector<int> { 48, 53, 57 });   // C F A (5th in bass)
        CHECK (notesOf ({ chord (7, Q::Major) }, 0, true)  == std::vector<int> { 50, 55, 59 });   // D G B (5th in bass)
        CHECK (notesOf ({ chord (9, Q::Minor) }, 0, true)  == std::vector<int> { 48, 52, 57 });   // C E A (3rd in bass)
        CHECK (notesOf ({ chord (7, Q::Major, musictheory::Extension::MinorSeventh) }, 0, true) == std::vector<int> { 50, 53, 55, 59 });   // D F G B
    }

    SECTION ("Smooth off: root position, root in the window, the rest above it")
    {
        CHECK (notesOf ({ chord (7, Q::Major) }, 0, false) == std::vector<int> { 55, 59, 62 });
        CHECK (notesOf ({ chord (0, Q::Major) }, 0, false) == std::vector<int> { 48, 52, 55 });
    }

    SECTION ("the same chord has the same notes after ii and after vii")
    {
        const auto afterII  = notesOf ({ chord (2, Q::Minor), chord (7, Q::Major) }, 1, true);
        const auto afterVII = notesOf ({ chord (11, Q::Diminished), chord (7, Q::Major) }, 1, true);
        CHECK (afterII == afterVII);
        CHECK (afterII == notesOf ({ chord (7, Q::Major) }, 0, true));
    }

    SECTION ("everything stays inside one octave, C3 to B3")
    {
        for (int root = 0; root < 12; ++root)
            for (const auto q : { Q::Major, Q::Minor, Q::Diminished })
            {
                const auto n = notesOf ({ chord (root, q) }, 0, true);
                CHECK (n.front() >= 48);
                CHECK (n.back() <= 59);
            }
    }

    SECTION ("the octave control moves the window by whole octaves")
    {
        h.player.setAutoInversion (true);
        const auto up = h.player.voiceForDisplay ({ chord (7, Q::Major) }, 1)[0];
        CHECK (up == std::vector<int> { 62, 67, 71 });
    }
}

TEST_CASE ("Without Smooth, chord roots climb from the key note: degrees 6 and 7 go up, not back down", "[sequencer][smooth]")
{
    Harness h;
    h.player.setAutoInversion (false);
    h.player.setKeyTonic (7);   // G major: G A B C D E F#

    std::vector<ChordEvent> events;
    for (const int root : { 7, 9, 11, 0, 2, 4, 6 })
        events.push_back (makeEvent (static_cast<double> (events.size()) * 4.0, 4.0, root));

    const auto voiced = h.player.voiceForDisplay (events, 0);
    int previous = 0;
    for (size_t i = 0; i < voiced.size(); ++i)
    {
        INFO ("degree " << i + 1);
        CHECK (voiced[i].front() > previous);   // every root is higher than the one before
        previous = voiced[i].front();
    }
    CHECK (voiced.front().front() == 55);   // the key note sits in the home window (G3 at octave 0)
    CHECK (voiced.back().front() == 66);    // F# is the next octave's F#, not one below

    // Smooth on still folds every chord into the window.
    h.player.setAutoInversion (true);
    for (const auto& notes : h.player.voiceForDisplay (events, 0))
    {
        CHECK (notes.front() >= 48);
        CHECK (notes.back() <= 59);
    }
}

TEST_CASE ("Layer melody: every bar length, many seeds: in key, inside the timeline, sane lengths, chords start on their own tones")
{
    for (const auto& bar : { std::pair<double, double> { 2.0, 1.0 }, { 3.0, 1.0 }, { 4.0, 1.0 }, { 5.0, 1.0 }, { 6.0, 1.0 }, { 7.0, 1.0 },
                             { 3.0, 1.5 }, { 4.5, 1.5 }, { 6.0, 1.5 }, { 3.5, 0.5 }, { 2.5, 0.5 } })
    {
        std::vector<ChordEvent> events;
        const int roots[] = { 0, 9, 5, 7 };
        for (int i = 0; i < 8; ++i)
            events.push_back (makeEvent (i * bar.first, bar.first, roots[i % 4]));

        SequencePlayer player;
        const auto voiced = player.voiceForDisplay (events, 0);
        const double total = events.back().endBeats();

        for (int seed = 1; seed <= 25; ++seed)
        {
            auto s = melodySettings (bar.first);
            s.pulse = bar.second;
            s.seed = seed;
            s.busy = (seed * 17) % 101;
            const auto notes = layer::generate (events, voiced, s);
            INFO ("bar " << bar.first << " seed " << seed);
            REQUIRE (! notes.empty());

            for (size_t k = 0; k < notes.size(); ++k)
            {
                const auto& n = notes[k];
                CHECK ((majorMask() & (1 << (n.pitch % 12))) != 0);
                CHECK (n.start >= 0.0);
                CHECK (n.start < total);
                CHECK (n.length > 0.0);

                // A note that starts together with a chord is one of that chord's tones.
                for (size_t e = 0; e < events.size(); ++e)
                    if (std::abs (n.start - events[e].startBeats) < 1.0e-6)
                    {
                        bool tone = false;
                        for (const int v : voiced[e]) tone = tone || (v - n.pitch) % 12 == 0;
                        CHECK (tone);
                    }
            }
        }
    }
}

// ---- editing while it sounds: the old notes must never ring into the new chord ----------------------------------

namespace
{
    // The notes sounding right now according to the log (on minus off, per note).
    std::set<int> soundingNow (const Harness& h)
    {
        std::set<int> notes;
        for (const auto& e : h.log)
        {
            if (e.isOn) notes.insert (e.note);
            else        notes.erase (e.note);
        }
        return notes;
    }
}

TEST_CASE ("Changing the chord that is sounding (key, scale, preset) replaces its notes at once", "[sequencer][edit]")
{
    for (int block : { 64, 512, 1024 })
    {
        Harness h;
        const auto id = h.model.addEvent (makeEvent (0.0, 8.0, 0));   // C major, held for 8 beats

        h.run (samplesPerBeat, block);
        const auto before = soundingNow (h);
        REQUIRE (before.size() == 3);

        auto edited = h.model.getEvent (0);
        edited.rootPitchClass = 6;   // F# major: shares no note with C major
        REQUIRE (h.model.replaceEvent (id, edited));

        h.run (2048, block);
        const auto after = soundingNow (h);

        REQUIRE (after.size() == 3);
        for (const int n : before)
            CHECK (after.count (n) == 0);   // none of the old C chord is left

        // ...and it ends cleanly with the event.
        h.run (samplesPerBeat * 8, block);
        CHECK_FALSE (h.ledger.isAnythingSounding());
        CHECK (h.count (true) == h.count (false));
    }
}

TEST_CASE ("A timeline replaced while a chord sounds strikes the new chord straight away", "[sequencer][edit]")
{
    Harness h;
    h.model.addEvent (makeEvent (0.0, 8.0, 0));
    h.run (samplesPerBeat * 2, 512);

    // a preset / groove / undo: new events, new ids, same time span
    std::vector<ChordEvent> replacement;
    replacement.push_back (makeEvent (0.0, 4.0, 5));   // F
    replacement.push_back (makeEvent (4.0, 4.0, 7));   // G
    for (auto& e : replacement) e.id = juce::Uuid();
    h.model.setEvents (replacement);

    h.run (2048, 512);
    const auto now = soundingNow (h);
    REQUIRE (now.size() == 3);
    int pcs = 0;
    for (const int n : now) pcs |= 1 << (n % 12);
    CHECK ((pcs & (1 << 5)) != 0);   // the F is there
    CHECK ((pcs & (1 << 0)) != 0);   // (the C of F major's fifth)
    CHECK ((pcs & (1 << 7)) == 0);

    h.run (samplesPerBeat * 8, 512);
    CHECK_FALSE (h.ledger.isAnythingSounding());
    CHECK (h.count (true) == h.count (false));
}

TEST_CASE ("Switching a sounding chord to an arpeggio keeps its grid and ends without stuck notes", "[sequencer][edit][arp]")
{
    Harness h;
    const auto id = h.model.addEvent (makeEvent (0.0, 4.0, 0));
    h.run (samplesPerBeat / 2, 256);

    auto edited = h.model.getEvent (0);
    edited.rhythm = RhythmPattern::Arpeggio;
    edited.arpRateBeats = 0.5;
    h.model.replaceEvent (id, edited);

    h.run (samplesPerBeat * 6, 256);
    CHECK_FALSE (h.ledger.isAnythingSounding());
    CHECK (h.count (true) == h.count (false));
    CHECK (h.count (true) > 3);   // it really arpeggiated
}

TEST_CASE ("Editing playback settings over and over while playing never leaves a note behind", "[sequencer][edit]")
{
    Harness h;
    h.model.addEvent (makeEvent (0.0, 4.0, 0));
    h.model.addEvent (makeEvent (4.0, 4.0, 5));
    const RhythmPattern rhythms[] = { RhythmPattern::Sustained, RhythmPattern::Quarter, RhythmPattern::Strum, RhythmPattern::Arpeggio, RhythmPattern::Eighth };

    for (int round = 0; round < 40; ++round)
    {
        h.run (3000 + (round % 5) * 700, 128);
        for (int i = 0; i < h.model.size(); ++i)
        {
            auto e = h.model.getEvent (i);
            e.rhythm = rhythms[(round + i) % 5];
            e.rootPitchClass = (e.rootPitchClass + 2 + round) % 12;
            if (round % 3 == 0) e.octaveOffset = (round % 2);
            h.model.replaceEvent (e.id, e);
        }
    }

    { juce::MidiBuffer scratch; h.player.releaseAllNotes (scratch, h.ledger, 1); }
    CHECK_FALSE (h.ledger.isAnythingSounding());
}

TEST_CASE ("Moving or resizing a sounding chord does not re-strike it", "[sequencer][edit]")
{
    Harness h;
    const auto id = h.model.addEvent (makeEvent (0.0, 8.0, 0));
    h.run (samplesPerBeat, 512);
    const int onsBefore = h.count (true);

    h.model.resizeEvent (id, 6.0);
    h.run (2048, 512);
    CHECK (h.count (true) == onsBefore);
}
