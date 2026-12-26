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
        synth.trigger (sounds[juce::jlimit (0, numMetroSounds - 1, s.metroSound)], v, s.metroVolume, 0, accent);
    }

    // Plays every sound due in this span, then renders the span's audio (mixing tails of earlier hits).
    void RhythmEngine::renderSpan (const RhythmSettings& s, juce::AudioBuffer<float>& buffer, juce::MidiBuffer* midi,
                                   int sampleBase, int sampleCount, double startBeat, double beatsPerSample) noexcept
    {
        if (sampleCount <= 0)
            return;

        const double endBeat = startBeat + beatsPerSample * sampleCount;
        const int beatsPerBar = juce::jmax (1, s.beatsPerBar);
        const int steps = stepsPerBar (beatsPerBar);
        int done = 0;

        struct Due { double beat; int kind; int a; int b; };   // kind 0 metro, 1 drum step
        std::array<Due, 160> due {};
        int numDue = 0;

        // Metronome: one click per beat, bar downbeat accented.
        if (s.metroOn)
        {
            for (long long beat = static_cast<long long> (std::ceil (startBeat - 1.0e-9)); static_cast<double> (beat) < endBeat - 1.0e-9; ++beat)
                if (numDue < 160)
                    due[static_cast<size_t> (numDue++)] = { static_cast<double> (beat), 0, static_cast<int> (beat % beatsPerBar == 0), 0 };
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

                if (numDue < 160)
                    due[static_cast<size_t> (numDue++)] = { t, 1, static_cast<int> (k), 0 };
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
            const bool fillNow = s.fill && isFillBar (bar) && step >= steps - 4;

            for (int row = 0; row < numRows; ++row)
            {
                int vel = fillNow ? fillVelocity (row, step - (steps - 4)) : hitVelocity (s.pattern, row, step);

                if (vel <= 0)
                    continue;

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
