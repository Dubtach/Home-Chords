#include "RhythmEngine.h"
#include <cmath>

namespace drums
{
    const char* metroSoundName (int index) noexcept
    {
        static constexpr const char* names[numMetroSounds] = { "Click", "Wood block", "Cowbell", "Beep", "Hi-hat" };
        return names[juce::jlimit (0, numMetroSounds - 1, index)];
    }

    void RhythmEngine::triggerMetro (const RhythmSettings& s, bool accent) noexcept
    {
        static constexpr Sound sounds[numMetroSounds] = { Sound::Click, Sound::Wood, Sound::Cowbell, Sound::Beep, Sound::HatClosed };
        const float v = accent ? 1.0f : 0.62f;
        synth.trigger (sounds[juce::jlimit (0, numMetroSounds - 1, s.metroSound)], v, s.metroVolume, -1, accent);
    }

    // Plays every sound due in this span, then renders the span's audio (mixing tails of earlier hits).
    void RhythmEngine::renderSpan (const RhythmSettings& s, juce::AudioBuffer<float>& buffer, juce::MidiBuffer* midi,
                                   int sampleBase, int sampleCount, double startBeat, double beatsPerSample) noexcept
    {
        if (sampleCount <= 0)
            return;

        const double endBeat = startBeat + beatsPerSample * sampleCount;
        const double beatsPerBar = juce::jmax (1.0, s.beatsPerBar);
        const double click = juce::jmax (0.25, s.clickBeats);
        const int steps = stepsPerBar (beatsPerBar);
        int done = 0;

        struct Due { double beat; int kind; int a; int b; };   // kind 0 metro, 1 drum step
        std::array<Due, 160> due {};
        int numDue = 0;

        // Metronome: one click per beat, bar downbeat accented.
        if (s.metroOn)
        {
            for (long long n = static_cast<long long> (std::ceil (startBeat / click - 1.0e-9)); static_cast<double> (n) * click < endBeat - 1.0e-9; ++n)
                if (numDue < 160)
                {
                    const double t = static_cast<double> (n) * click;
                    const double inBar = std::fmod (t, beatsPerBar);
                    due[static_cast<size_t> (numDue++)] = { t, 0, static_cast<int> (inBar < 1.0e-6 || inBar > beatsPerBar - 1.0e-6), 0 };
                }
        }

        // Drums: one slot per 16th, odd 16ths pushed late by the swing amount.
        if (s.drumsOn)
        {
            const long long first = static_cast<long long> (std::floor (startBeat * 4.0)) - 1;
            const long long last = static_cast<long long> (std::ceil (endBeat * 4.0)) + 1;

            for (long long k = first; k <= last; ++k)
            {
                if (k < 0)
                    continue;

                const double t = static_cast<double> (k) * 0.25 + ((k & 1) != 0 ? static_cast<double> (s.swing) * 0.125 : 0.0);

                if (t < startBeat - 1.0e-9 || t >= endBeat - 1.0e-9)
                    continue;

                // Humanize: each step sits up to +-6 ms off the grid (the same every pass, from a hash of the step).
                double when = t;
                if (s.humanize > 0.001f)
                {
                    juce::uint32 h = static_cast<juce::uint32> (k) * 2654435761u + 977u;
                    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                    const double ms = (static_cast<double> (h & 0xFFFFu) / 65535.0 - 0.5) * 12.0 * static_cast<double> (s.humanize);
                    when += ms * 0.001 * sr * beatsPerSample;
                }

                if (numDue < 160)
                    due[static_cast<size_t> (numDue++)] = { when, 1, static_cast<int> (k), 0 };
            }
        }

        // Sort the (few) due items by time.
        for (int i = 1; i < numDue; ++i)
            for (int j = i; j > 0 && due[static_cast<size_t> (j)].beat < due[static_cast<size_t> (j - 1)].beat; --j)
                std::swap (due[static_cast<size_t> (j)], due[static_cast<size_t> (j - 1)]);

        for (int i = 0; i < numDue; ++i)
        {
            const auto& d = due[static_cast<size_t> (i)];
            const int at = juce::jlimit (0, sampleCount - 1, static_cast<int> (std::lround ((d.beat - startBeat) / beatsPerSample)));

            if (at > done)
            {
                synth.render (buffer, sampleBase + done, at - done);
                done = at;
            }

            if (d.kind == 0)
            {
                triggerMetro (s, d.a != 0);
                continue;
            }

            const long long k = d.a;
            const long long stepsPerBarL = static_cast<long long> (steps);
            const long long bar = k / (stepsPerBarL * 1) ;   // k counts 16ths; a bar holds `steps` of them
            const int step = static_cast<int> (k % stepsPerBarL);
            const bool fillNow = s.fill && isFillBar (bar, s.fillEvery) && step >= steps - 4;

            for (int row = 0; row < numRows; ++row)
            {
                int vel = fillNow ? fillVelocity (row, step - (steps - 4)) : hitVelocity (s.pattern, row, step);

                if (vel <= 0)
                    continue;

                // Same hash every time for the same bar / step / row: thinning and humanizing repeat exactly on every pass.
                const auto noise01 = [&] (juce::uint32 salt)
                {
                    juce::uint32 h = static_cast<juce::uint32> (bar * 131 + step * 17 + row * 7) * 2654435761u + salt * 40503u;
                    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                    return static_cast<float> (h & 0xFFFFu) / 65535.0f;
                };

                if (! fillNow && s.density < 0.999f)
                {
                    const bool core = row == 0 || row == 1 || row == 4;       // kick, snare, clap
                    const bool ghost = vel < 80;
                    if ((! core || ghost) && noise01 (1) >= s.density)
                        continue;
                }

                if (s.humanize > 0.001f)
                    vel = juce::jlimit (1, 127, static_cast<int> (std::lround (vel * (1.0f + (noise01 (2) - 0.5f) * 0.36f * s.humanize))));

                synth.trigger (rowSound[row], static_cast<float> (vel) / 127.0f, s.drumGain, s.kit);

                if (s.midiOut && midi != nullptr)
                {
                    const int note = gmNote (row);
                    const int offAt = juce::jmin (sampleBase + sampleCount - 1, sampleBase + at + static_cast<int> (sr * 0.04));
                    midi->addEvent (juce::MidiMessage::noteOn (10, note, static_cast<juce::uint8> (vel)), sampleBase + at);
                    midi->addEvent (juce::MidiMessage::noteOff (10, note), juce::jmax (sampleBase + at, offAt));
                }
            }
        }

        if (done < sampleCount)
            synth.render (buffer, sampleBase + done, sampleCount - done);
    }

    void RhythmEngine::renderCountIn (const RhythmSettings& s, juce::AudioBuffer<float>& buffer,
                                      int sampleBase, int sampleCount, double startBeat, double beatsPerSample) noexcept
    {
        // Count-in clicks always sound (it is the metronome's job), regardless of the drums.
        RhythmSettings local = s;
        local.metroOn = true;
        local.drumsOn = false;
        renderSpan (local, buffer, nullptr, sampleBase, sampleCount, startBeat, beatsPerSample);
    }
}
