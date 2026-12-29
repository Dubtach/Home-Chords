#include <catch2/catch_test_macros.hpp>
#include "Preview/PreviewSynth.h"
#include <cmath>

namespace
{
    // Largest sample-to-sample step in the left channel: a click shows up as a
    // jump far bigger than any steady tone can produce.
    struct Rendered
    {
        float maxStep = 0.0f;
        float peak = 0.0f;
    };

    template <typename Events>
    Rendered render (int totalSamples, Events&& events)
    {
        preview::PreviewSynth synth;
        synth.prepare (48000.0, 256);
        synth.setGain (0.7f);

        juce::AudioBuffer<float> buffer (2, totalSamples);
        buffer.clear();

        int pos = 0;
        while (pos < totalSamples)
        {
            const int n = std::min (64, totalSamples - pos);
            events (synth, pos);
            synth.renderBlock (buffer, pos, n);
            pos += n;
        }

        Rendered r;
        const auto* d = buffer.getReadPointer (0);
        for (int i = 1; i < totalSamples; ++i)
        {
            r.maxStep = std::max (r.maxStep, std::abs (d[i] - d[i - 1]));
            r.peak = std::max (r.peak, std::abs (d[i]));
        }
        return r;
    }

    // A steady tone this loud steps by well under this per sample (about 0.01);
    // a phase jump or a cut-off is several times larger.
    constexpr float clickThreshold = 0.06f;   // (the sounds are harmonically rich now: a steady tone steps by up to ~0.05; a real click is several times that)
}

TEST_CASE ("retriggering a sounding note does not click", "[synth][clicks]")
{
    // Retrigger every 704 samples (not a whole number of cycles), so a restart
    // from phase zero would land mid-wave and step by a fifth of full scale.
    const auto r = render (48000, [] (preview::PreviewSynth& s, int pos)
    {
        if (pos == 0) s.noteOn (72, 1.0f);
        if (pos > 0 && pos % 704 == 0)
        {
            if ((pos / 704) % 2 == 0) s.noteOff (72);   // sometimes while it is already releasing
            s.noteOn (72, (pos / 704) % 3 == 0 ? 0.4f : 1.0f);
        }
    });

    CHECK (r.maxStep < clickThreshold);
    CHECK (r.peak < 1.0f);
}

TEST_CASE ("hammering one note every block does not click", "[synth][clicks]")
{
    const auto r = render (48000, [] (preview::PreviewSynth& s, int pos)
    {
        if (pos == 0) s.noteOn (60, 0.9f);
        if (pos > 0 && pos % 64 == 0)
        {
            s.noteOff (60);
            s.noteOn (60, 0.9f);
        }
    });

    CHECK (r.maxStep < clickThreshold);
}

TEST_CASE ("stealing voices (more notes than voices) does not click", "[synth][clicks]")
{
    const auto r = render (96000, [] (preview::PreviewSynth& s, int pos)
    {
        // A new 4-note chord every 64 samples, never released: far more than 32 voices.
        if (pos % 64 == 0)
        {
            const int root = 48 + (pos / 64) % 24;
            s.noteOn (root, 0.8f);
            s.noteOn (root + 4, 0.8f);
            s.noteOn (root + 7, 0.8f);
            s.noteOn (root + 11, 0.8f);
        }
    });

    CHECK (r.maxStep < 0.35f);   // dense chords are louder, but there must be no cliff-edge jump
    CHECK (r.peak <= 1.0f);      // the soft clipper keeps the mix in range
}

TEST_CASE ("a fast arpeggio's short notes do not click", "[synth][clicks]")
{
    const auto r = render (48000, [] (preview::PreviewSynth& s, int pos)
    {
        // 16th-note arp at 200 bpm: a note on/off every 900 samples, 70% gate.
        const int step = pos / 64;
        static constexpr int notes[] = { 48, 52, 55, 60, 64, 67 };
        const int period = 14;   // blocks per arp step (~900 samples)
        if (pos % 64 == 0 && step % period == 0)
            s.noteOn (notes[(step / period) % 6], 0.8f);
        if (pos % 64 == 0 && step % period == 10)
            s.noteOff (notes[(step / period) % 6]);
    });

    INFO ("maxStep " << r.maxStep);
    CHECK (r.maxStep < 0.045f);   // several overlapping releasing notes: louder than a single tone
}

TEST_CASE ("all notes off releases smoothly", "[synth][clicks]")
{
    const auto r = render (48000, [] (preview::PreviewSynth& s, int pos)
    {
        if (pos == 0) { s.noteOn (60, 1.0f); s.noteOn (64, 1.0f); s.noteOn (67, 1.0f); }
        if (pos == 9600) s.allNotesOff();
    });

    CHECK (r.maxStep < 0.12f);   // a 3-note chord at full velocity: louder, so a higher steady-state step
}

TEST_CASE ("every preview sound plays, is audible, finite and does not click", "[synth][sounds]")
{
    for (int timbre = 0; timbre < preview::numTimbres; ++timbre)
    {
        REQUIRE (std::string (preview::timbreName (timbre)).size() > 2);

        const auto r = render (48000, [timbre] (preview::PreviewSynth& s, int pos)
        {
            if (pos == 0) { s.noteOn (48, 0.8f, timbre); s.noteOn (64, 0.8f, timbre); s.noteOn (67, 0.8f, timbre); }
            if (pos == 24000) { s.noteOff (48); s.noteOff (64); s.noteOff (67); }
        });

        REQUIRE (r.peak > 0.02f);
        REQUIRE (std::isfinite (r.peak));
        REQUIRE (r.peak < 1.01f);
        REQUIRE (r.maxStep < 0.30f);   // slow-attack and soft sounds stay smooth; the brightest bell is well under this
    }
}

TEST_CASE ("different preview sounds sound different", "[synth][sounds]")
{
    std::vector<float> peaks;
    for (int timbre = 0; timbre < preview::numTimbres; ++timbre)
    {
        preview::PreviewSynth synth;
        synth.prepare (48000.0, 256);
        synth.setGain (0.7f);
        juce::AudioBuffer<float> buffer (2, 9600);
        buffer.clear();
        synth.noteOn (60, 0.8f, timbre);
        synth.renderBlock (buffer, 0, 256);   // let the gain smoothing settle
        synth.renderBlock (buffer, 256, 9344);
        double energy = 0.0;
        for (int i = 4000; i < 9600; ++i) energy += buffer.getSample (0, i) * buffer.getSample (0, i);
        peaks.push_back (static_cast<float> (energy));
    }
    // sustained sounds hold energy later in the note, plucks / bells have faded: not all alike
    REQUIRE (*std::max_element (peaks.begin(), peaks.end()) > 4.0f * *std::min_element (peaks.begin(), peaks.end()));
}

TEST_CASE ("muting or lowering a role silences / quiets its notes smoothly", "[synth][sounds]")
{
    const auto levelOf = [] (float chordGain, float melodyGain)
    {
        preview::PreviewSynth synth;
        synth.prepare (48000.0, 256);
        synth.setGain (0.7f);
        synth.setRoleGain (0, chordGain);
        synth.setRoleGain (2, melodyGain);
        juce::AudioBuffer<float> chordBuf (2, 12000), melodyBuf (2, 12000);
        chordBuf.clear(); melodyBuf.clear();

        synth.noteOn (60, 0.8f, 0, 0);
        for (int i = 0; i < 12000; i += 256) synth.renderBlock (chordBuf, i, std::min (256, 12000 - i));
        synth.reset();
        synth.noteOn (72, 0.8f, 0, 2);
        for (int i = 0; i < 12000; i += 256) synth.renderBlock (melodyBuf, i, std::min (256, 12000 - i));
        return std::make_pair (chordBuf.getMagnitude (0, 12000), melodyBuf.getMagnitude (0, 12000));
    };

    const auto both = levelOf (1.0f, 1.0f);
    const auto mutedChords = levelOf (0.0f, 1.0f);
    const auto quietMelody = levelOf (1.0f, 0.25f);

    REQUIRE (both.first > 0.05f);
    REQUIRE (mutedChords.first < 0.001f);                    // muted chords: silent
    REQUIRE (mutedChords.second > 0.05f);                    // melody unaffected
    REQUIRE (quietMelody.second < both.second * 0.4f);       // lowered melody is clearly quieter
    REQUIRE (quietMelody.first > both.first * 0.9f);
}

TEST_CASE ("a big stack of loud notes stays under full scale (no hard distortion)", "[synth][sounds]")
{
    for (int timbre = 0; timbre < preview::numTimbres; ++timbre)
    {
        const auto r = render (48000, [timbre] (preview::PreviewSynth& s, int pos)
        {
            if (pos == 0)
                for (int n = 36; n < 36 + 14; ++n)
                    s.noteOn (n * 2 % 90 + 30, 1.0f, timbre, n % 3);
        });

        REQUIRE (r.peak <= 1.0f);
    }
}

// ---- legato and glide ------------------------------------------------------------------------

namespace
{
    int zeroCrossings (const juce::AudioBuffer<float>& b, int from, int to)
    {
        int n = 0;
        const auto* d = b.getReadPointer (0);
        for (int i = from + 1; i < to; ++i)
            if ((d[i - 1] < 0.0f) != (d[i] < 0.0f))
                ++n;
        return n;
    }

    juce::AudioBuffer<float> renderLine (preview::PreviewSynth& synth, int total, int secondNoteAt, int firstOffAt)
    {
        juce::AudioBuffer<float> buffer (2, total);
        buffer.clear();
        for (int pos = 0; pos < total; pos += 64)
        {
            if (pos == 0)                synth.noteOn (60, 0.8f, 8, 2);
            if (pos == firstOffAt)       synth.noteOff (60);
            if (pos == secondNoteAt)     synth.noteOn (72, 0.8f, 8, 2);
            synth.renderBlock (buffer, pos, std::min (64, total - pos));
        }
        return buffer;
    }
}

TEST_CASE ("Glide slides the pitch from one melody note to the next", "[preview][glide]")
{
    constexpr int sr = 48000;
    preview::PreviewSynth synth;
    synth.prepare (sr, 256);
    synth.setGain (0.7f);
    synth.setGlide (true, 1.0f);   // slowest slide, 800 ms

    const auto b = renderLine (synth, sr * 2, sr / 2, sr / 2);
    const int early = zeroCrossings (b, sr / 2 + sr / 20, sr / 2 + sr / 10);       // just after the second note starts
    const int late  = zeroCrossings (b, sr * 3 / 2, sr * 3 / 2 + sr / 20);          // long after: arrived at the octave

    CHECK (early > 0);
    CHECK (late > early * 3 / 2);

    float maxStep = 0.0f, peak = 0.0f;
    for (int i = 1; i < b.getNumSamples(); ++i)
    {
        maxStep = std::max (maxStep, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
        peak = std::max (peak, std::abs (b.getSample (0, i)));
    }
    CHECK (std::isfinite (peak));
    CHECK (peak <= 1.0f);
    CHECK (maxStep < 0.2f);
}

TEST_CASE ("Without glide the new note is at pitch immediately", "[preview][glide]")
{
    constexpr int sr = 48000;
    preview::PreviewSynth synth;
    synth.prepare (sr, 256);
    synth.setGain (0.7f);

    const auto b = renderLine (synth, sr * 2, sr / 2, sr / 2);
    const int early = zeroCrossings (b, sr / 2 + sr / 20, sr / 2 + sr / 10);
    const int late  = zeroCrossings (b, sr * 3 / 2, sr * 3 / 2 + sr / 20);
    CHECK (std::abs (early - late * 1) <= late / 4 + 4);   // 50 ms windows: same pitch, similar count
}

TEST_CASE ("Legato joins notes without a new attack, and stays click-free", "[preview][legato]")
{
    constexpr int sr = 48000;

    auto run = [&] (bool legato)
    {
        preview::PreviewSynth synth;
        synth.prepare (sr, 256);
        synth.setGain (0.7f);
        synth.setLegato (legato, 0.5f);

        // first note off 5 ms before the second begins (a small gap), melody role
        const auto b = renderLine (synth, sr, sr / 2, sr / 2 - 240);
        // level just before the second note vs. soon after: with legato it carries on, without it re-attacks from the tail
        float before = 0.0f, after = 0.0f;
        for (int i = sr / 2 - 2400; i < sr / 2 - 480; ++i)
            before = std::max (before, std::abs (b.getSample (0, i)));
        for (int i = sr / 2 + 48; i < sr / 2 + 960; ++i)
            after = std::max (after, std::abs (b.getSample (0, i)));
        float maxStep = 0.0f;
        for (int i = 1; i < b.getNumSamples(); ++i)
            maxStep = std::max (maxStep, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
        return std::pair<float, float> { after / std::max (before, 1.0e-6f), maxStep };
    };

    const auto joined = run (true);
    const auto plain = run (false);

    CHECK (joined.first > 0.0f);
    CHECK (joined.second < 0.2f);
    CHECK (plain.second < 0.2f);
    // joined: the level keeps going straight through the change; plain: the new note attacks again, louder
    CHECK (joined.first < 1.25f);
    CHECK (plain.first > joined.first);
}

TEST_CASE ("a pitch held by two parts goes on until the last of them ends", "[synth][sounds]")
{
    // The chords and the bass (or the melody) can play the same note. One of them ending must not cut the other.
    preview::PreviewSynth synth;
    synth.prepare (48000.0, 256);
    synth.setGain (1.0f);

    juce::AudioBuffer<float> buffer (2, 26400);
    buffer.clear();

    synth.noteOn (48, 0.8f, 2, 0);   // chord tone (Organ: it sustains)
    synth.noteOn (48, 0.8f, 2, 1);   // bass on the same pitch
    synth.renderBlock (buffer, 0, 2400);
    synth.noteOff (48);              // the chord ends, the bass is still held
    synth.renderBlock (buffer, 2400, 24000);

    float peakLate = 0.0f;
    for (int i = 24000; i < 26400; ++i)
        peakLate = std::max (peakLate, std::abs (buffer.getSample (0, i)));

    REQUIRE (peakLate > 0.05f);   // still sounding half a second after the first Note Off (a released note would be long gone)

    synth.noteOff (48);           // now the last one ends
    juce::AudioBuffer<float> after (2, 48000);
    after.clear();
    synth.renderBlock (after, 0, 48000);
    float tail = 0.0f;
    for (int i = 40000; i < 48000; ++i)
        tail = std::max (tail, std::abs (after.getSample (0, i)));
    REQUIRE (tail < 1.0e-4f);     // and it does end
}

TEST_CASE ("many long-tailed chords at once keep every voice (no chopped notes)", "[synth][clicks]")
{
    const auto r = render (96000, [] (preview::PreviewSynth& s, int pos)
    {
        // A chord of six notes every 0.25 s with a 1.2 s release (Pad): far more than 32 voices ring together.
        if (pos % 12000 == 0 && pos < 72000)
        {
            for (int k = 0; k < 6; ++k)
                s.noteOn (48 + k * 3 + (pos / 12000) % 5, 0.7f, 3, 0);
        }
        if (pos % 12000 == 6000 && pos < 72000)
            s.allNotesOff();
    });
    REQUIRE (r.maxStep < clickThreshold * 1.6f);
}

TEST_CASE ("a note that changes part (chords -> melody) does not jump in level", "[synth][clicks]")
{
    // The same pitch is played by the chords (soloed away: gain 0), then by the melody (soloed: gain 1), with another sound.
    // The step must stay small whatever the phase of the old tone is at that moment.
    for (int offset = 0; offset < 60; offset += 7)
    {
        const auto r = render (24000, [offset] (preview::PreviewSynth& s, int pos)
        {
            if (pos == 0)
            {
                s.setRoleGain (0, 0.0f);
                s.setRoleGain (2, 1.0f);
                s.noteOn (60, 0.8f, 2, 0);
            }
            if (pos == 9600)
                s.noteOff (60);
            if (pos == 10240 + offset)
                s.noteOn (60, 0.8f, 3, 2);
        });
        INFO ("offset " << offset << " maxStep " << r.maxStep);
        CHECK (r.maxStep < clickThreshold);
    }
}

TEST_CASE ("a part that is soloed away while the same pitch is struck by another part does not drop", "[synth][clicks]")
{
    for (int offset = 0; offset < 60; offset += 7)
    {
        const auto r = render (24000, [offset] (preview::PreviewSynth& s, int pos)
        {
            if (pos == 0)
            {
                s.setRoleGain (0, 0.0f);     // the chords are soloed away
                s.setRoleGain (2, 1.0f);
                s.noteOn (60, 0.8f, 2, 2);   // melody note, sounding
            }
            if (pos == 9600 + offset)
                s.noteOn (60, 0.8f, 3, 0);   // the chords hit the same pitch while the melody's voice is sounding
        });
        INFO ("offset " << offset << " maxStep " << r.maxStep);
        CHECK (r.maxStep < clickThreshold);
    }
}
