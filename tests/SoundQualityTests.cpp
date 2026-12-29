#include <catch2/catch_test_macros.hpp>
#include "Preview/PreviewSynth.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    constexpr double sr = 48000.0;

    // Renders one held note (or a chord) of one sound, returns the mono signal.
    std::vector<float> renderNotes (int timbre, std::vector<int> notes, float vel, double seconds, double holdSeconds, int octave = 0)
    {
        preview::PreviewSynth synth;
        synth.prepare (sr, 256);
        synth.setGain (1.0f);
        synth.setRoleOctave (0, octave);

        const int total = static_cast<int> (seconds * sr);
        juce::AudioBuffer<float> buf (1, total);
        buf.clear();
        int pos = 0;
        bool on = false, off = false;

        while (pos < total)
        {
            if (! on) { for (int n : notes) synth.noteOn (n, vel, timbre, 0); on = true; }
            if (! off && pos >= static_cast<int> (holdSeconds * sr)) { for (int n : notes) synth.noteOff (n); off = true; }
            const int n = std::min (64, total - pos);
            synth.renderBlock (buf, pos, n);
            pos += n;
        }

        return std::vector<float> (buf.getReadPointer (0), buf.getReadPointer (0) + total);
    }

    double rms (const std::vector<float>& x, double from, double to)
    {
        double sum = 0.0; int n = 0;
        for (int i = static_cast<int> (from * sr); i < static_cast<int> (to * sr) && i < static_cast<int> (x.size()); ++i) { sum += x[static_cast<size_t> (i)] * x[static_cast<size_t> (i)]; ++n; }
        return std::sqrt (sum / std::max (1, n));
    }

    // Pitch by autocorrelation: the shortest lag that is (nearly) as good a match as the best one.
    double pitchOf (const std::vector<float>& x, double from, double to)
    {
        const int i0 = static_cast<int> (from * sr), i1 = static_cast<int> (to * sr);
        const int minLag = static_cast<int> (sr / 2200.0), maxLag = static_cast<int> (sr / 40.0);
        std::vector<double> r (static_cast<size_t> (maxLag + 2), 0.0);
        double best = 0.0;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double sum = 0.0;
            for (int i = i0; i + lag < i1; ++i) sum += x[static_cast<size_t> (i)] * x[static_cast<size_t> (i + lag)];
            r[static_cast<size_t> (lag)] = sum;
            best = std::max (best, sum);
        }

        for (int lag = minLag + 1; lag < maxLag; ++lag)
            if (r[static_cast<size_t> (lag)] >= 0.9 * best && r[static_cast<size_t> (lag)] >= r[static_cast<size_t> (lag - 1)] && r[static_cast<size_t> (lag)] >= r[static_cast<size_t> (lag + 1)])
                return sr / lag;

        return 0.0;
    }
}

TEST_CASE ("every sound is about equally loud", "[synth][sound]")
{
    // A chord (C major, mid register) played firmly, measured over the first second.
    // (slow-attack sounds are measured once they have come in)
    const double settle[preview::numTimbres] = { 0.05, 0.05, 0.05, 0.65, 0.05, 0.3, 0.05, 0.05, 0.05, 0.05 };
    std::vector<double> levels;
    for (int t = 0; t < preview::numTimbres; ++t)
    {
        const auto x = renderNotes (t, { 60, 64, 67 }, 0.8f, 2.0, 1.5);
        const double a = 20.0 * std::log10 (rms (x, settle[t], settle[t] + 0.45) + 1.0e-9);
        std::printf ("  %-10s %6.1f dB\n", preview::timbreName (t), a);
        levels.push_back (a);
        REQUIRE (a > -40.0);     // audible
    }

    const double lo = *std::min_element (levels.begin(), levels.end()), hi = *std::max_element (levels.begin(), levels.end());
    std::printf ("  spread %.1f dB\n", hi - lo);
    REQUIRE (hi - lo < 4.0);
}

TEST_CASE ("every sound is click-free and stays bounded over the whole range", "[synth][sound][clicks]")
{
    for (int t = 0; t < preview::numTimbres; ++t)
        for (int note : { 28, 48, 60, 72, 96 })
        {
            const auto x = renderNotes (t, { note }, 1.0f, 3.0, 1.0);
            float peak = 0.0f, step = 0.0f;
            for (size_t i = 1; i < x.size(); ++i)
            {
                REQUIRE (std::isfinite (x[i]));
                peak = std::max (peak, std::abs (x[i]));
                step = std::max (step, std::abs (x[i] - x[i - 1]));
            }
            INFO (preview::timbreName (t) << " note " << note);
            REQUIRE (peak < 1.0f);
            if (note <= 60 && t != preview::numTimbres - 1)   // (a plucked string starts with a noisy burst; higher up, a plain steady tone already steps this much)
                REQUIRE (step < 0.20f);
            // and it ends in silence, with no sudden stop
            REQUIRE (rms (x, 2.8, 3.0) < 0.01);
        }
}

TEST_CASE ("guitar plays the right pitch and fades when let go", "[synth][sound]")
{
    const int guitar = preview::numTimbres - 1;
    REQUIRE (juce::String (preview::timbreName (guitar)) == "Guitar");

    for (int note : { 40, 52, 64 })
    {
        const auto x = renderNotes (guitar, { note }, 0.8f, 2.0, 1.0);
        const double expected = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        const double got = pitchOf (x, 0.2, 0.6);
        INFO ("note " << note << " expected " << expected << " got " << got);
        REQUIRE (std::abs (got - expected) / expected < 0.03);
    }

    const auto x = renderNotes (guitar, { 52 }, 0.8f, 2.5, 1.0);
    REQUIRE (rms (x, 0.05, 0.3) > rms (x, 0.9, 1.0));   // a plucked string dies away
    REQUIRE (rms (x, 1.8, 2.5) < 0.2 * rms (x, 0.05, 0.3));
}

TEST_CASE ("octave shift moves only the sound by whole octaves", "[synth][sound]")
{
    const int organ = 2;
    const auto base = renderNotes (organ, { 60 }, 0.8f, 1.0, 0.8, 0);
    const auto up   = renderNotes (organ, { 60 }, 0.8f, 1.0, 0.8, +1);
    const auto down = renderNotes (organ, { 60 }, 0.8f, 1.0, 0.8, -1);
    const double p0 = pitchOf (base, 0.2, 0.7), p1 = pitchOf (up, 0.2, 0.7), p2 = pitchOf (down, 0.2, 0.7);
    REQUIRE (std::abs (p1 / p0 - 2.0) < 0.03);
    REQUIRE (std::abs (p2 / p0 - 0.5) < 0.03);
}
