#include "DrumSynth.h"
#include <cmath>

namespace drums
{
    const char* kitName (int index) noexcept
    {
        static constexpr const char* names[numKits] = { "Dusty", "808", "Acoustic", "Electro", "Brush" };
        return names[juce::jlimit (0, numKits - 1, index)];
    }

    namespace
    {
        constexpr float twoPi = 6.28318530717958647692f;

        struct Kit
        {
            float kickFreq, kickDecay, kickDrop;   // Hz, seconds, pitch envelope depth
            float snareTone, snareNoiseDecay;      // Hz of the body, seconds
            float hatDecay;                        // multiplier
            float tomFreq;
            float smooth;                          // 1 = bright, small = dark/dusty
            float noiseTone;                       // 0..1 brightness of noise parts
        };

        constexpr Kit kits[numKits] = {
            /* Dusty    */ { 52.0f, 0.22f, 5.0f, 170.0f, 0.13f, 1.1f, 110.0f, 0.22f, 0.25f },
            /* 808      */ { 46.0f, 0.55f, 3.5f, 185.0f, 0.18f, 1.6f, 90.0f, 0.9f, 0.5f },
            /* Acoustic */ { 58.0f, 0.16f, 6.5f, 200.0f, 0.16f, 1.2f, 130.0f, 0.6f, 0.6f },
            /* Electro  */ { 60.0f, 0.12f, 9.0f, 230.0f, 0.10f, 0.7f, 150.0f, 1.0f, 0.95f },
            /* Brush    */ { 55.0f, 0.18f, 4.0f, 150.0f, 0.24f, 1.5f, 115.0f, 0.3f, 0.2f }
        };
    }

    void DrumSynth::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        reset();
    }

    void DrumSynth::reset() noexcept
    {
        for (auto& v : voices)
            v.active = false;
    }

    void DrumSynth::damp() noexcept
    {
        for (auto& v : voices)
            if (v.active)
                v.dampStep = static_cast<float> (1.0 / (0.015 * sampleRate));
    }

    bool DrumSynth::isSilent() const noexcept
    {
        for (const auto& v : voices)
            if (v.active)
                return false;
        return true;
    }

    void DrumSynth::trigger (Sound sound, float velocity, float gain, int kitIndex, bool accent) noexcept
    {
        Voice* slot = nullptr;

        for (auto& v : voices)
            if (! v.active) { slot = &v; break; }

        if (slot == nullptr)
        {
            slot = &voices[0];
            for (auto& v : voices)
                if (v.age < slot->age) slot = &v;
        }

        const auto& k = kits[juce::jlimit (0, numKits - 1, kitIndex)];

        Voice v;
        v.active = true;
        v.sound = sound;
        v.age = ++counter;
        v.level = juce::jlimit (0.0f, 1.0f, velocity) * gain;
        seed = seed * 1664525u + 1013904223u;
        v.rng = seed | 1u;
        v.lpCoeff = 1.0f;
        v.tone = k.noiseTone;

        switch (sound)
        {
            case Sound::Kick:
                v.baseFreq = k.kickFreq; v.pitchDrop = k.kickDrop; v.pitchRate = 38.0f / static_cast<float> (sampleRate);
                v.ampDecay = k.kickDecay; v.lpCoeff = juce::jmax (0.15f, k.smooth); break;
            case Sound::Snare:
                v.baseFreq = k.snareTone; v.pitchDrop = 0.4f; v.pitchRate = 60.0f / static_cast<float> (sampleRate);
                v.ampDecay = 0.07f; v.noiseAmount = 0.9f; v.noiseDecay = k.snareNoiseDecay; v.lpCoeff = juce::jmax (0.2f, k.smooth); break;
            case Sound::HatClosed:
                v.noiseAmount = 0.7f; v.noiseDecay = 0.035f * k.hatDecay; v.ampDecay = 0.0f; v.lpCoeff = juce::jmax (0.25f, k.smooth); break;
            case Sound::HatOpen:
                v.noiseAmount = 0.7f; v.noiseDecay = 0.22f * k.hatDecay; v.ampDecay = 0.0f; v.lpCoeff = juce::jmax (0.25f, k.smooth); break;
            case Sound::Clap:
                v.noiseAmount = 0.9f; v.noiseDecay = 0.09f; v.clapBursts = 3.0f; v.ampDecay = 0.0f; v.lpCoeff = juce::jmax (0.3f, k.smooth); break;
            case Sound::Rim:
                v.baseFreq = 1750.0f; v.freq2 = 820.0f; v.ampDecay = 0.018f; v.noiseAmount = 0.25f; v.noiseDecay = 0.01f; break;
            case Sound::Tom:
                v.baseFreq = k.tomFreq; v.pitchDrop = 1.0f; v.pitchRate = 18.0f / static_cast<float> (sampleRate);
                v.ampDecay = 0.2f; v.lpCoeff = juce::jmax (0.3f, k.smooth); break;
            case Sound::Cowbell:
                v.baseFreq = 560.0f; v.freq2 = 845.0f; v.ampDecay = 0.16f; break;
            case Sound::Wood:
                v.baseFreq = 1050.0f; v.freq2 = 1580.0f; v.ampDecay = 0.022f; break;
            case Sound::Click:
                v.baseFreq = 1900.0f; v.ampDecay = 0.006f; v.noiseAmount = 0.5f; v.noiseDecay = 0.003f; break;
            case Sound::Beep:
                v.baseFreq = accent ? 1500.0f : 1000.0f; v.ampDecay = 0.05f; break;
        }

        *slot = v;
    }

    void DrumSynth::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
    {
        const int channels = buffer.getNumChannels();
        if (channels == 0 || numSamples <= 0)
            return;

        const float invSr = 1.0f / static_cast<float> (sampleRate);

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                const float time = static_cast<float> (v.t) * invSr;
                float out = 0.0f;

                // tonal part
                if (v.ampDecay > 0.0f && v.baseFreq > 0.0f)
                {
                    const float f = v.baseFreq * (1.0f + v.pitchDrop * std::exp (-static_cast<float> (v.t) * v.pitchRate));
                    v.phase += static_cast<double> (f) * invSr;
                    v.phase -= std::floor (v.phase);
                    float s = std::sin (twoPi * static_cast<float> (v.phase));

                    if (v.freq2 > 0.0f)
                    {
                        v.phase2 += static_cast<double> (v.freq2) * invSr;
                        v.phase2 -= std::floor (v.phase2);
                        const float s2 = std::sin (twoPi * static_cast<float> (v.phase2));

                        if (v.sound == Sound::Cowbell)      // squarish pair: the classic 808 cowbell
                            s = (s > 0.0f ? 0.5f : -0.5f) + (s2 > 0.0f ? 0.5f : -0.5f);
                        else
                            s = 0.6f * s + 0.4f * s2;
                    }

                    out += s * std::exp (-time / v.ampDecay) * (v.sound == Sound::Beep ? 0.8f : 1.0f);
                }

                // noise part (high-passed by subtracting a one-pole low-pass)
                if (v.noiseAmount > 0.0f)
                {
                    v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                    const float n = static_cast<float> (static_cast<juce::int32> (v.rng)) * (1.0f / 2147483648.0f);
                    v.noiseLp += (n - v.noiseLp) * 0.35f;
                    const float bright = n - v.noiseLp;                 // high-passed
                    const float shaped = bright * v.tone + v.noiseLp * (1.0f - v.tone) * 0.8f;

                    float env = std::exp (-time / juce::jmax (0.0005f, v.noiseDecay));

                    if (v.clapBursts > 0.0f)
                    {
                        const float burstPeriod = 0.011f;
                        const float phaseInBurst = std::fmod (time, burstPeriod);
                        const float burstEnv = std::exp (-phaseInBurst / 0.004f);
                        env = time < burstPeriod * v.clapBursts ? burstEnv : std::exp (-(time - burstPeriod * v.clapBursts) / v.noiseDecay);
                    }

                    out += shaped * env * v.noiseAmount * 1.4f;
                }

                v.lpState += (out - v.lpState) * v.lpCoeff;
                const float result = v.lpState * v.level * v.dampGain;

                if (v.dampStep > 0.0f)
                {
                    v.dampGain -= v.dampStep;
                    if (v.dampGain <= 0.0f) { v.active = false; break; }
                }

                for (int ch = 0; ch < channels; ++ch)
                    buffer.getWritePointer (ch)[startSample + i] += result;

                ++v.t;

                // Long enough: every envelope is below -80 dB by then.
                const float longest = juce::jmax (v.ampDecay, v.noiseDecay) * 9.2f + (v.clapBursts * 0.011f);
                if (static_cast<float> (v.t) * invSr > longest)
                {
                    v.active = false;
                    break;
                }
            }
        }
    }
}
