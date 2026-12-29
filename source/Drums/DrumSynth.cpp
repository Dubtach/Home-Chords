#include "DrumSynth.h"
#include <cmath>

namespace drums
{
    const char* kitName (int index) noexcept
    {
        static constexpr const char* names[numKits] = { "Dusty", "808", "Acoustic", "Electro", "Brush",
                                                        "909", "Lo-fi Tape", "Rock Room", "Jazz Club", "Trap Heavy",
                                                        "Modern Pop", "Boom Crunch" };
        return names[juce::jlimit (0, numKits - 1, index)];
    }

    namespace
    {
        constexpr float twoPi = 6.28318530717958647692f;

        // Everything that makes one kit sound like itself.
        struct Kit
        {
            float kickF, kickDecay, kickDrop, kickDrive, kickClick;
            float snareF, snareNoiseDecay, snareToneDecay, snareHp, snareToneMix;
            float hatDecay;          // multiplier
            float hatHp;             // Hz: where the hats' high-pass sits
            float hatMetal;          // 0..1: metallic oscillators vs plain noise
            float tomF;
            float clapBp;            // Hz
            float toneHz;            // the kit's overall brightness (one-pole low-pass)
            int crush;               // sample-hold factor (1 = clean)
            float sat;               // soft saturation on the output (1 = barely)
        };

        constexpr Kit kits[numKits] = {
            //            kickF  kD    drop drv  clk   snrF  snND  snTD  snHP  snMix hatD hatHP  metal tom   clap  tone   crush sat
            /* Dusty    */ { 52.f, .26f, 2.6f, 1.7f, .15f, 170.f, .17f, .10f, 1500.f, .80f, 1.1f, 5200.f, .45f, 100.f, 1000.f,  6000.f, 1, 1.5f },
            /* 808      */ { 45.f, .75f, 2.4f, 1.1f, .12f, 185.f, .20f, .11f, 1800.f, .85f, 1.4f, 7500.f, .90f,  82.f, 1150.f, 16000.f, 1, 1.0f },
            /* Acoustic */ { 62.f, .17f, 3.8f, 1.3f, .35f, 200.f, .15f, .07f, 2200.f, .55f, 1.2f, 7000.f, .35f, 120.f, 1300.f, 13000.f, 1, 1.1f },
            /* Electro  */ { 58.f, .14f, 5.5f, 2.0f, .30f, 230.f, .11f, .06f, 3000.f, .50f, 0.7f, 9000.f, 1.0f, 150.f, 1500.f, 18000.f, 1, 1.3f },
            /* Brush    */ { 55.f, .20f, 2.5f, 1.2f, .08f, 150.f, .30f, .05f, 1300.f, .20f, 1.6f, 4500.f, .15f, 112.f, 1000.f,  5000.f, 1, 1.0f },
            /* 909      */ { 55.f, .30f, 4.0f, 1.9f, .25f, 190.f, .16f, .09f, 2400.f, .70f, 1.0f, 8200.f, .95f, 110.f, 1300.f, 18000.f, 1, 1.25f },
            /* Lo-fi    */ { 50.f, .22f, 2.8f, 1.8f, .10f, 165.f, .16f, .09f, 1400.f, .75f, 1.0f, 4800.f, .35f,  95.f,  950.f,  4200.f, 3, 1.8f },
            /* Rock     */ { 64.f, .21f, 3.4f, 1.35f, .40f, 215.f, .22f, .08f, 1900.f, .50f, 1.3f, 6800.f, .30f, 130.f, 1250.f, 12000.f, 1, 1.2f },
            /* Jazz     */ { 66.f, .15f, 3.0f, 1.1f, .20f, 195.f, .24f, .06f, 1700.f, .35f, 1.4f, 6000.f, .25f, 135.f, 1100.f,  9000.f, 1, 1.0f },
            /* Trap     */ { 40.f, 1.1f, 2.0f, 1.3f, .10f, 210.f, .14f, .08f, 2800.f, .60f, 0.6f, 9500.f, 1.0f,  90.f, 1400.f, 18000.f, 1, 1.15f },
            /* Pop      */ { 56.f, .22f, 4.2f, 1.6f, .28f, 220.f, .15f, .07f, 2600.f, .60f, 0.9f, 8500.f, .70f, 125.f, 1450.f, 17000.f, 1, 1.25f },
            /* Crunch   */ { 53.f, .30f, 3.0f, 2.4f, .20f, 175.f, .19f, .10f, 1600.f, .80f, 1.1f, 5600.f, .50f, 100.f, 1050.f,  7500.f, 2, 2.0f }
        };

        // The neutral kit (metronome): bright, clean.
        constexpr Kit neutralKit = { 55.f, .2f, 3.f, 1.2f, .2f, 190.f, .17f, .08f, 2200.f, .6f, 1.0f, 7000.f, .6f, 120.f, 1200.f, 20000.f, 1, 1.0f };

        // The 808 hi-hat's six square oscillators (Hz), the famous inharmonic set.
        constexpr float hatFreqs[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };

        // Band-limited square: PolyBLEP removes the aliasing a plain square makes (that is what made the old hats sound harsh).
        inline float polyBlep (float t, float dt) noexcept
        {
            if (t < dt)         { t /= dt; return t + t - t * t - 1.0f; }
            if (t > 1.0f - dt)  { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
            return 0.0f;
        }

        inline float squareBL (double& phase, float freq, float invSr) noexcept
        {
            const float dt = freq * invSr;
            const float t = static_cast<float> (phase);
            float v = t < 0.5f ? 1.0f : -1.0f;
            v += polyBlep (t, dt);
            float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
            v -= polyBlep (t2, dt);
            phase += static_cast<double> (dt);
            phase -= std::floor (phase);
            return v;
        }

        inline float softClip (float x) noexcept { return std::tanh (x); }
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
        // A closed hat chokes an open one, like a real hi-hat pedal.
        if (sound == Sound::HatClosed)
            for (auto& o : voices)
                if (o.active && o.sound == Sound::HatOpen && o.dampStep <= 0.0f)
                    o.dampStep = static_cast<float> (1.0 / (0.012 * sampleRate));

        // A hit that would be silent (muted / soloed away) takes no voice: it must not push a sounding hit out.
        if (velocity * gain <= 1.0e-5f)
            return;

        Voice* slot = nullptr;

        for (auto& v : voices)
            if (! v.active) { slot = &v; break; }

        if (slot == nullptr)
        {
            // Every voice is busy: take over one that is already fading out, else the oldest.
            for (auto& v : voices)
                if (v.dampStep > 0.0f && (slot == nullptr || v.dampGain < slot->dampGain))
                    slot = &v;

            if (slot == nullptr)
            {
                slot = &voices[0];
                for (auto& v : voices)
                    if (v.age < slot->age) slot = &v;
            }
        }

        const Kit& k = kitIndex < 0 ? neutralKit : kits[juce::jlimit (0, numKits - 1, kitIndex)];
        const float vel = juce::jlimit (0.0f, 1.0f, velocity);

        Voice v;
        v.active = true;
        v.isMetro = kitIndex < 0;
        v.sound = sound;
        v.age = ++counter;
        seed = seed * 1664525u + 1013904223u;
        v.rng = seed | 1u;

        // Each hit differs a hair from the last (pitch and level), so repeated hits do not sound like a machine gun.
        const float r1 = static_cast<float> ((seed >> 8) & 0xFFFF) / 65535.0f - 0.5f;
        const float r2 = static_cast<float> ((seed >> 4) & 0xFFFF) / 65535.0f - 0.5f;
        const float pitchJit = 1.0f + 0.03f * r1;
        const float levelJit = 1.0f + 0.14f * r2;

        // Soft hits are darker as well as quieter.
        const float darkness = 0.45f + 0.55f * vel;
        const auto lpCoef = [this] (float hz) { return 1.0f - std::exp (-twoPi * juce::jmin (hz, static_cast<float> (sampleRate) * 0.45f) / static_cast<float> (sampleRate)); };

        v.level = (0.22f + 0.78f * vel) * gain * levelJit;
        v.accent = accent;
        v.sat = k.sat;
        v.crush = k.crush;
        v.lp = lpCoef (k.toneHz * darkness);
        v.kitMix = k.snareToneMix;
        v.kitHp = k.hatHp;
        v.click = k.kickClick;
        v.bright = k.hatMetal;

        switch (sound)
        {
            case Sound::Kick:
                v.freq = k.kickF * pitchJit; v.drop = k.kickDrop; v.decay = k.kickDecay; v.drive = k.kickDrive;
                v.lp = lpCoef (juce::jmax (3500.0f, k.toneHz) * darkness);
                v.filterA.set (3200.0f, 0.7f, sampleRate);          // the beater click
                v.lifetime = k.kickDecay * 6.5f + 0.05f; break;
            case Sound::Snare:
                v.freq = k.snareF * pitchJit; v.decay = k.snareToneDecay; v.noiseDecay = k.snareNoiseDecay; v.drive = 1.5f;
                v.filterA.set (k.snareHp, 0.75f, sampleRate);
                v.filterB.set (7200.0f, 0.7f, sampleRate);           // takes the hiss off the top of the noise
                v.lifetime = k.snareNoiseDecay * 7.5f + 0.05f; break;
            case Sound::HatClosed:
                v.freq = pitchJit; v.noiseDecay = 0.040f * k.hatDecay; v.drive = 1.0f;
                v.lp = lpCoef (juce::jlimit (5500.0f, 11000.0f, k.toneHz * 0.6f) * (0.65f + 0.35f * vel));
                v.filterA.set (k.hatHp, 0.8f, sampleRate);
                v.filterB.set (juce::jlimit (5500.0f, 11000.0f, k.toneHz * 0.7f), 0.6f, sampleRate);   // top roll-off
                v.lifetime = v.noiseDecay * 8.0f + 0.03f; break;
            case Sound::HatOpen:
                v.freq = pitchJit; v.noiseDecay = 0.24f * k.hatDecay; v.drive = 1.0f;
                v.lp = lpCoef (juce::jlimit (5500.0f, 10500.0f, k.toneHz * 0.6f) * (0.65f + 0.35f * vel));
                v.filterA.set (k.hatHp * 0.9f, 0.75f, sampleRate);
                v.filterB.set (juce::jlimit (5500.0f, 10500.0f, k.toneHz * 0.7f), 0.6f, sampleRate);
                v.lifetime = v.noiseDecay * 7.0f + 0.05f; break;
            case Sound::Clap:
                v.noiseDecay = 0.12f;
                v.filterA.set (k.clapBp * pitchJit, 1.3f, sampleRate);
                v.lifetime = 0.8f; break;
            case Sound::Rim:
                v.freq = 1720.0f * pitchJit; v.decay = 0.014f; v.lifetime = 0.2f; v.lp = 1.0f; break;
            case Sound::Tom:
                v.freq = k.tomF * pitchJit; v.drop = 0.9f; v.decay = 0.26f; v.drive = 1.2f;
                v.lp = lpCoef (juce::jmax (3500.0f, k.toneHz) * darkness);
                v.lifetime = 1.6f; break;
            case Sound::Cowbell:
                v.freq = 562.0f; v.decay = 0.14f; v.filterA.set (2400.0f, 1.1f, sampleRate); v.lifetime = 1.3f; v.lp = 1.0f; break;
            case Sound::Wood:
                v.freq = accent ? 1320.0f : 980.0f; v.decay = 0.022f; v.lifetime = 0.3f; v.lp = 1.0f; break;
            case Sound::Click:
                v.freq = accent ? 2100.0f : 1500.0f; v.decay = 0.005f; v.noiseDecay = 0.0015f; v.lifetime = 0.1f; v.lp = 1.0f; break;
            case Sound::Beep:
                v.freq = accent ? 1500.0f : 1000.0f; v.decay = 0.05f; v.lifetime = 0.5f; v.lp = 1.0f; break;
        }

        // The metronome sounds are clean: no saturation, no crush.
        if (sound == Sound::Wood || sound == Sound::Click || sound == Sound::Beep || sound == Sound::Cowbell)
        {
            v.sat = 1.0f; v.crush = 1;
        }

        *slot = v;
    }

    void DrumSynth::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
    {
        const int channels = buffer.getNumChannels();
        if (channels == 0 || numSamples <= 0)
            return;

        const float invSr = 1.0f / static_cast<float> (sampleRate);

        // The master level glides (muting / soloing the drums fades them, it never cuts them): a linear ramp across this block.
        const float gStart = masterGain;
        masterGain += (masterTarget - masterGain) * juce::jmin (1.0f, static_cast<float> (numSamples) * invSr / 0.02f);
        const float gStep = (masterGain - gStart) / static_cast<float> (numSamples);

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                const float time = static_cast<float> (v.t) * invSr;
                const float attack = 1.0f - std::exp (-time / 0.0007f);   // 0.7 ms: no click at the start
                float out = 0.0f;

                v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                const float noise = static_cast<float> (static_cast<juce::int32> (v.rng)) * (1.0f / 2147483648.0f);

                float low = 0.0f, high = 0.0f, band = 0.0f;

                switch (v.sound)
                {
                    case Sound::Kick:
                    {
                        // Two-stage pitch fall (a quick "thump" then the slow settle), a soft-clipped sine body, and a short click.
                        const float fall = std::exp (-time / 0.018f) * 0.7f + std::exp (-time / 0.07f) * 0.3f;
                        const float f = v.freq * (1.0f + v.drop * fall);
                        v.phase[0] += static_cast<double> (f) * invSr;
                        v.phase[0] -= std::floor (v.phase[0]);
                        float body = std::sin (twoPi * static_cast<float> (v.phase[0]));
                        body = std::tanh (body * v.drive) / std::tanh (v.drive);
                        band = v.filterA.run (noise, low, high);
                        const float click = high * std::exp (-time / 0.0028f) * v.click * 1.4f;
                        out = body * std::exp (-time / v.decay) * attack * 0.95f + click;
                        break;
                    }
                    case Sound::Snare:
                    {
                        // Two tones (the shell), noise through a high-pass (the wires) plus a short crack on top.
                        const float f = v.freq * (1.0f + 0.35f * std::exp (-time / 0.010f));
                        v.phase[0] += static_cast<double> (f) * invSr; v.phase[0] -= std::floor (v.phase[0]);
                        v.phase[1] += static_cast<double> (f * 1.83f) * invSr; v.phase[1] -= std::floor (v.phase[1]);
                        const float tone = (std::sin (twoPi * static_cast<float> (v.phase[0])) * 0.7f
                                            + std::sin (twoPi * static_cast<float> (v.phase[1])) * 0.3f) * std::exp (-time / v.decay);
                        float low2 = 0.0f, high2 = 0.0f;
                        v.filterB.run (noise, low2, high2);                    // low2 = noise without the top octave
                        band = v.filterA.run (low2, low, high);                // high = the wires (high-passed)
                        const float wires = high * std::exp (-time / v.noiseDecay) * 1.2f;
                        const float crack = band * std::exp (-time / 0.0035f) * 1.1f;
                        out = std::tanh ((tone * v.kitMix * 0.95f + wires + crack) * v.drive) * 0.78f * attack;
                        break;
                    }
                    case Sound::HatClosed:
                    case Sound::HatOpen:
                    {
                        float metal = 0.0f;
                        for (int o = 0; o < 6; ++o)
                            metal += squareBL (v.phase[o], hatFreqs[o] * v.freq, invSr);
                        const float mixed = metal * 0.17f * v.bright + noise * (0.30f - 0.18f * v.bright);
                        band = v.filterA.run (mixed, low, high);
                        const float env = std::exp (-time / v.noiseDecay) * 0.8f + std::exp (-time / 0.006f) * 0.4f * (v.sound == Sound::HatClosed ? 1.0f : 0.5f);
                        float hl = 0.0f, hh = 0.0f;
                        v.filterB.run (high * 0.85f + band * 0.2f, hl, hh);      // 12 dB/oct low-pass on top of the high-pass
                        out = hl * env * attack * 2.7f;
                        break;
                    }
                    case Sound::Clap:
                    {
                        band = v.filterA.run (noise, low, high);
                        const float burstPeriod = 0.0105f;
                        float env;
                        if (time < burstPeriod * 3.0f)
                            env = std::exp (-std::fmod (time, burstPeriod) / 0.0034f);
                        else
                            env = std::exp (-(time - burstPeriod * 3.0f) / (v.noiseDecay * 0.5f)) * 0.9f;
                        out = (band * 1.9f + high * 0.1f) * env;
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
                        const float sq = squareBL (v.phase[0], v.freq, invSr) + squareBL (v.phase[1], v.freq * 1.5036f, invSr);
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

                // Lo-fi kits hold every Nth sample (a cheap sample-rate reducer).
                if (v.crush > 1)
                {
                    if (v.crushCount++ % v.crush == 0)
                        v.crushHold = out;
                    out = v.crushHold;
                }

                v.lpState += (out - v.lpState) * v.lp;
                v.lpState2 += (v.lpState - v.lpState2) * v.lp;   // two poles: a steeper roll-off than one
                float shaped = v.lpState2;
                if (v.sat > 1.001f)
                    shaped = std::tanh (shaped * v.sat) / std::tanh (v.sat);   // keeps the peak level, adds body

                // A short fade at the very end of a hit, so a long tail never stops with a click.
                const float tailFade = juce::jlimit (0.0f, 1.0f, (v.lifetime - time) / 0.012f);
                float result = softClip (shaped * v.level * v.dampGain * tailFade) * (v.isMetro ? 1.0f : gStart + gStep * static_cast<float> (i + 1));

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
