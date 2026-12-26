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
            float kickFreq, kickDecay, kickDrop, kickDrive;
            float snareTone, snareNoiseDecay;
            float hatDecay;          // multiplier
            float hatBright;         // 0..1 (moves the hat's high-pass up)
            float tomFreq;
            float lp;                // output smoothing: 1 = bright, small = dark / dusty
            float noiseBright;
        };

        //                    kickF kickD  drop drive snrF snrND hatD  hatB tomF   lp    nb
        constexpr Kit kits[numKits] = {
            /* Dusty    */ { 54.0f, 0.24f, 3.2f, 1.6f, 175.0f, 0.15f, 1.1f, 0.25f, 105.0f, 0.30f, 0.35f },
            /* 808      */ { 47.0f, 0.62f, 2.6f, 1.15f, 190.0f, 0.20f, 1.5f, 0.60f, 85.0f, 0.90f, 0.55f },
            /* Acoustic */ { 60.0f, 0.17f, 4.5f, 1.4f, 205.0f, 0.17f, 1.2f, 0.55f, 125.0f, 0.75f, 0.65f },
            /* Electro  */ { 58.0f, 0.13f, 6.0f, 2.2f, 235.0f, 0.11f, 0.7f, 0.95f, 150.0f, 1.00f, 0.95f },
            /* Brush    */ { 56.0f, 0.20f, 3.0f, 1.3f, 150.0f, 0.26f, 1.5f, 0.20f, 112.0f, 0.24f, 0.25f }
        };

        // The 808 hi-hat's six inharmonic square oscillators.
        constexpr float hatRatios[6] = { 1.0f, 1.4471f, 1.6170f, 1.9265f, 2.5028f, 2.6637f };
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
        const float vel = juce::jlimit (0.0f, 1.0f, velocity);

        Voice v;
        v.active = true;
        v.sound = sound;
        v.age = ++counter;
        v.level = (0.25f + 0.75f * vel) * gain;   // quieter hits are also a bit softer, not just lower
        v.accent = accent;
        seed = seed * 1664525u + 1013904223u;
        v.rng = seed | 1u;
        v.bright = k.noiseBright;
        v.lp = 1.0f;

        switch (sound)
        {
            case Sound::Kick:
                v.freq = k.kickFreq; v.drop = k.kickDrop; v.decay = k.kickDecay; v.drive = k.kickDrive; v.lp = juce::jmax (0.5f, k.lp);
                v.filterA.set (2600.0f, 0.7f, sampleRate);   // shapes the beater click
                v.lifetime = k.kickDecay * 7.0f; break;
            case Sound::Snare:
                v.freq = k.snareTone; v.decay = 0.075f; v.noiseDecay = k.snareNoiseDecay; v.drive = 1.4f; v.lp = juce::jmax (0.35f, k.lp);
                v.filterA.set (1700.0f + 1800.0f * k.noiseBright, 0.8f, sampleRate);
                v.lifetime = k.snareNoiseDecay * 7.5f; break;
            case Sound::HatClosed:
                v.freq = 205.3f; v.noiseDecay = 0.034f * k.hatDecay; v.drive = 1.0f; v.lp = juce::jmax (0.4f, k.lp);
                v.filterA.set (6200.0f + 3200.0f * k.hatBright, 0.9f, sampleRate);
                v.lifetime = v.noiseDecay * 8.0f; break;
            case Sound::HatOpen:
                v.freq = 205.3f; v.noiseDecay = 0.20f * k.hatDecay; v.drive = 1.0f; v.lp = juce::jmax (0.4f, k.lp);
                v.filterA.set (5600.0f + 3000.0f * k.hatBright, 0.8f, sampleRate);
                v.lifetime = v.noiseDecay * 8.0f; break;
            case Sound::Clap:
                v.noiseDecay = 0.11f; v.lp = juce::jmax (0.45f, k.lp);
                v.filterA.set (1150.0f + 500.0f * k.noiseBright, 1.4f, sampleRate);
                v.lifetime = 0.9f; break;
            case Sound::Rim:
                v.freq = 1720.0f; v.decay = 0.014f; v.lifetime = 0.2f; break;
            case Sound::Tom:
                v.freq = k.tomFreq; v.drop = 0.9f; v.decay = 0.23f; v.drive = 1.2f; v.lp = juce::jmax (0.5f, k.lp);
                v.lifetime = 1.6f; break;
            case Sound::Cowbell:
                v.freq = 562.0f; v.decay = 0.14f; v.filterA.set (2400.0f, 1.1f, sampleRate); v.lifetime = 1.3f; break;
            case Sound::Wood:
                v.freq = accent ? 1320.0f : 980.0f; v.decay = 0.022f; v.lifetime = 0.3f; break;
            case Sound::Click:
                v.freq = accent ? 2100.0f : 1500.0f; v.decay = 0.005f; v.noiseDecay = 0.0015f; v.lifetime = 0.1f; break;
            case Sound::Beep:
                v.freq = accent ? 1500.0f : 1000.0f; v.decay = 0.05f; v.lifetime = 0.5f; break;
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
                const float attack = 1.0f - std::exp (-time / 0.0007f);   // 0.7 ms: no click at the start
                float out = 0.0f;

                float noise = 0.0f;
                v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                noise = static_cast<float> (static_cast<juce::int32> (v.rng)) * (1.0f / 2147483648.0f);

                float low = 0.0f, high = 0.0f, band = 0.0f;

                switch (v.sound)
                {
                    case Sound::Kick:
                    {
                        const float f = v.freq * (1.0f + v.drop * std::exp (-time / 0.028f));
                        v.phase[0] += static_cast<double> (f) * invSr;
                        v.phase[0] -= std::floor (v.phase[0]);
                        float body = std::sin (twoPi * static_cast<float> (v.phase[0]));
                        body = std::tanh (body * v.drive) / std::tanh (v.drive);
                        band = v.filterA.run (noise, low, high);
                        const float click = low * std::exp (-time / 0.0045f) * (0.22f + 0.25f * v.bright);
                        out = body * std::exp (-time / v.decay) * attack + click;
                        break;
                    }
                    case Sound::Snare:
                    {
                        const float f = v.freq * (1.0f + 0.55f * std::exp (-time / 0.012f));
                        v.phase[0] += static_cast<double> (f) * invSr;
                        v.phase[0] -= std::floor (v.phase[0]);
                        v.phase[1] += static_cast<double> (f * 1.62f) * invSr;
                        v.phase[1] -= std::floor (v.phase[1]);
                        const float tone = (std::sin (twoPi * static_cast<float> (v.phase[0])) * 0.75f
                                            + std::sin (twoPi * static_cast<float> (v.phase[1])) * 0.25f) * std::exp (-time / v.decay);
                        band = v.filterA.run (noise, low, high);
                        const float snap = high * (std::exp (-time / v.noiseDecay) * 0.85f + std::exp (-time / 0.004f) * 0.5f);
                        out = std::tanh ((tone * 0.62f + snap) * v.drive) * 0.8f * attack;
                        break;
                    }
                    case Sound::HatClosed:
                    case Sound::HatOpen:
                    {
                        float metal = 0.0f;
                        for (int o = 0; o < 6; ++o)
                        {
                            v.phase[o] += static_cast<double> (v.freq * hatRatios[o]) * invSr;
                            v.phase[o] -= std::floor (v.phase[o]);
                            metal += v.phase[o] < 0.5 ? 1.0f : -1.0f;
                        }
                        band = v.filterA.run (metal * 0.16f + noise * 0.22f, low, high);
                        const float env = std::exp (-time / v.noiseDecay);
                        out = (high * 0.8f + band * 0.25f) * env * attack * 0.75f;
                        break;
                    }
                    case Sound::Clap:
                    {
                        band = v.filterA.run (noise, low, high);
                        const float burstPeriod = 0.0095f;
                        float env;
                        if (time < burstPeriod * 3.0f)
                            env = std::exp (-std::fmod (time, burstPeriod) / 0.0032f);
                        else
                            env = std::exp (-(time - burstPeriod * 3.0f) / (v.noiseDecay * 0.55f)) * 0.9f;
                        out = (band * 1.7f + high * 0.35f) * env;
                        break;
                    }
                    case Sound::Rim:
                    {
                        v.phase[0] += static_cast<double> (v.freq) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        v.phase[1] += static_cast<double> (v.freq * 0.46f) * invSr; v.phase[1] -= std::floor (v.phase[1]);
                        out = (std::sin (twoPi * static_cast<float> (v.phase[0])) * 0.6f + std::sin (twoPi * static_cast<float> (v.phase[1])) * 0.5f)
                                  * std::exp (-time / v.decay) * attack
                              + noise * std::exp (-time / 0.002f) * 0.25f;
                        break;
                    }
                    case Sound::Tom:
                    {
                        const float f = v.freq * (1.0f + v.drop * std::exp (-time / 0.045f));
                        v.phase[0] += static_cast<double> (f) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        out = std::tanh (std::sin (twoPi * static_cast<float> (v.phase[0])) * v.drive) * std::exp (-time / v.decay) * attack * 0.9f
                              + noise * std::exp (-time / 0.006f) * 0.12f;
                        break;
                    }
                    case Sound::Cowbell:
                    {
                        v.phase[0] += static_cast<double> (v.freq) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        v.phase[1] += static_cast<double> (v.freq * 1.5036f) * invSr; v.phase[1] -= std::floor (v.phase[1]);
                        const float sq = (v.phase[0] < 0.5 ? 1.0f : -1.0f) + (v.phase[1] < 0.5 ? 1.0f : -1.0f);
                        band = v.filterA.run (sq * 0.5f, low, high);
                        out = band * (std::exp (-time / 0.012f) * 0.7f + std::exp (-time / v.decay) * 0.45f) * attack * 0.9f;
                        break;
                    }
                    case Sound::Wood:
                    {
                        v.phase[0] += static_cast<double> (v.freq * (1.0f + 0.04f * std::exp (-time / 0.003f))) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        v.phase[1] += static_cast<double> (v.freq * 2.38f) * invSr; v.phase[1] -= std::floor (v.phase[1]);
                        out = (std::sin (twoPi * static_cast<float> (v.phase[0])) + std::sin (twoPi * static_cast<float> (v.phase[1])) * 0.35f * std::exp (-time / 0.008f))
                              * std::exp (-time / v.decay) * attack;
                        break;
                    }
                    case Sound::Click:
                    {
                        v.phase[0] += static_cast<double> (v.freq) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        out = std::sin (twoPi * static_cast<float> (v.phase[0])) * std::exp (-time / v.decay) * 0.9f * attack
                              + noise * std::exp (-time / v.noiseDecay) * 0.18f;
                        break;
                    }
                    case Sound::Beep:
                    {
                        v.phase[0] += static_cast<double> (v.freq) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        const float s = std::sin (twoPi * static_cast<float> (v.phase[0]));
                        const float s2 = std::sin (twoPi * 2.0f * static_cast<float> (v.phase[0]));
                        const float rise = 1.0f - std::exp (-time / 0.0015f);
                        out = (s + 0.14f * s2) * std::exp (-time / v.decay) * rise * 0.85f;
                        break;
                    }
                }

                v.lpState += (out - v.lpState) * v.lp;
                float result = v.lpState * v.level * v.dampGain;

                if (v.dampStep > 0.0f)
                {
                    v.dampGain -= v.dampStep;
                    if (v.dampGain <= 0.0f) { v.active = false; break; }
                }

                for (int ch = 0; ch < channels; ++ch)
                    buffer.getWritePointer (ch)[startSample + i] += result;

                ++v.t;

                if (time > v.lifetime)
                {
                    v.active = false;
                    break;
                }
            }
        }
    }
}
