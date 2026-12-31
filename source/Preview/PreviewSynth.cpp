#include "PreviewSynth.h"
#include <cmath>

namespace preview
{
    namespace
    {
        enum Kind { Piano, EPiano, Organ, Pad, Pluck, Strings, Bell, Synth, Sub, Guitar };

        // The instrument model, its amplitude envelope and a level that makes all ten equally loud.
        struct Timbre
        {
            const char* name;
            int kind;
            float attack, decay, sustain, release;
            float gain;
        };

        constexpr Timbre timbres[numTimbres] =
        {
            { "Soft Piano", Piano,   0.006f, 3.00f, 0.12f, 0.35f, 0.59f },
            { "E-Piano",    EPiano,  0.006f, 2.50f, 0.15f, 0.30f, 0.95f },
            { "Organ",      Organ,   0.012f, 0.05f, 0.90f, 0.15f, 1.07f },
            { "Pad",        Pad,     0.600f, 0.30f, 0.85f, 1.40f, 1.33f },
            { "Pluck",      Pluck,   0.006f, 0.50f, 0.02f, 0.20f, 1.80f },
            { "Strings",    Strings, 0.250f, 0.20f, 0.85f, 0.60f, 1.80f },
            { "Bell",       Bell,    0.006f, 2.20f, 0.05f, 0.90f, 1.43f },
            { "Synth",      Synth,   0.010f, 0.30f, 0.70f, 0.25f, 1.15f },
            { "Sub",        Sub,     0.010f, 0.10f, 0.90f, 0.15f, 0.87f },
            { "Guitar",     Guitar,  0.006f, 0.05f, 1.00f, 0.20f, 1.28f },
        };

        // No envelope may start or end faster than this: a note that begins in 1-2 ms clicks, and one that stops
        // in a few ms sounds chopped. These are the smallest values that take both away.
        constexpr float minAttack = 0.006f;    // 6 ms
        constexpr float minRelease = 0.15f;    // 150 ms

        const Timbre& timbreAt (int index) noexcept
        {
            return timbres[juce::jlimit (0, numTimbres - 1, index)];
        }

        constexpr float twoPiF = 6.2831853f;

        inline float cents (float c) noexcept { return std::pow (2.0f, c / 1200.0f); }
        inline float timeConstant (float seconds, double sr) noexcept { return std::exp (-1.0f / (seconds * static_cast<float> (sr))); }

        // sum of w[k] * sin ((k+1) * 2 pi ph), k < n, from one sine and one cosine (Chebyshev recurrence).
        inline float harmonics (double ph, const float* w, int n) noexcept
        {
            const float th = twoPiF * static_cast<float> (ph);
            const float c2 = 2.0f * std::cos (th);
            float sk = std::sin (th), skm1 = 0.0f, sum = 0.0f;

            for (int k = 0; k < n; ++k)
            {
                sum += w[k] * sk;
                const float next = c2 * sk - skm1;
                skm1 = sk;
                sk = next;
            }

            return sum;
        }

        inline float polyBlep (float t, float dt) noexcept
        {
            if (t < dt)         { t /= dt; return t + t - t * t - 1.0f; }
            if (t > 1.0f - dt)  { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
            return 0.0f;
        }

        inline float sawWave (double ph, double dt) noexcept
        {
            return 2.0f * static_cast<float> (ph) - 1.0f - polyBlep (static_cast<float> (ph), static_cast<float> (dt));
        }

        inline float squareWave (double ph, double dt) noexcept
        {
            float other = static_cast<float> (ph) + 0.5f;
            if (other >= 1.0f) other -= 1.0f;
            return (ph < 0.5 ? 1.0f : -1.0f) + polyBlep (static_cast<float> (ph), static_cast<float> (dt)) - polyBlep (other, static_cast<float> (dt));
        }

        inline float nextNoise (juce::uint32& state) noexcept
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<float> (static_cast<juce::int32> (state)) * (1.0f / 2147483648.0f);
        }
    }

    const char* timbreName (int index) noexcept { return timbreAt (index).name; }

    namespace
    {
        constexpr float bodyHz[4] = { 98.0f, 195.0f, 400.0f, 2300.0f };
        constexpr float bodyQ[4] = { 5.0f, 5.0f, 4.0f, 2.0f };
        constexpr float bodyAmt[4] = { 1.9f, 1.5f, 0.9f, 0.25f };
    }

    void PreviewSynth::prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate;
        gainSmoothed.reset (sampleRate, 0.02);

        bodyLpA = 1.0f - std::exp (-6.2831853f * 1400.0f / static_cast<float> (sampleRate));

        for (int i = 0; i < 4; ++i)
        {
            bodyG[i] = std::tan (3.14159265f * juce::jmin (bodyHz[i], 0.45f * static_cast<float> (sampleRate)) / static_cast<float> (sampleRate));
            bodyK[i] = 1.0f / bodyQ[i];
        }

        for (auto& v : voices)
        {
            v.adsr.setSampleRate (sampleRate);
            v.adsr.setParameters (adsrParams);
        }

        *toneFilter.coefficients = *juce::dsp::IIR::Coefficients<float>::makeLowPass (sampleRate, juce::jmin (6500.0, sampleRate * 0.45), 0.7f);
        toneFilter.prepare (juce::dsp::ProcessSpec { sampleRate, static_cast<juce::uint32> (maxBlockSize), 1 });

        scratchMono.setSize (1, juce::jmax (1, maxBlockSize), false, true, true);

        reset();
    }

    void PreviewSynth::reset() noexcept
    {
        holdCount.fill (0);
        for (auto& v : voices)
        {
            v.active = false;
            v.held = false;
            v.midiNote = -1;
            v.glideLeft = 0;
            v.pendingOff = 0;
            v.sinceOff = 0;
            v.lastLevel = 0.0f;
            v.adsr.reset();
        }

        for (auto& g : ghosts)
            g.active = false;

        gainSmoothed.reset (sampleRate, 0.02);
        toneFilter.reset();
        polyGain = 1.0f;
    }

    PreviewSynth::Voice* PreviewSynth::findVoiceForNote (int midiNote) noexcept
    {
        for (auto& v : voices)
            if (v.active && v.midiNote == midiNote)
                return &v;

        return nullptr;
    }

    void PreviewSynth::fadeOutAsGhost (const Voice& v) noexcept
    {
        if (v.lastLevel < 1.0e-5f)
            return;   // already silent, nothing to fade

        Ghost* target = nullptr;

        for (auto& g : ghosts)
        {
            if (! g.active) { target = &g; break; }
            if (target == nullptr || g.level < target->level)
                target = &g;
        }

        target->active = true;
        target->v = v;                       // the whole voice, so it goes on sounding exactly as it did
        target->v.held = true;               // (a string keeps ringing while it fades)
        target->gain = v.gain * v.roleLevel;
        target->level = v.lastLevel;
        target->step = v.lastLevel / static_cast<float> (stealFadeSamples);
    }

    PreviewSynth::Voice* PreviewSynth::takeVoiceForNewNote() noexcept
    {
        for (auto& v : voices)
            if (! v.active)
                return &v;

        // Every voice is busy (many fast chords, each still ringing out).
        // Steal the quietest voice that is already releasing, else the oldest
        // held one, and let its sound fade out in a ghost rather than cut it.
        Voice* best = nullptr;

        for (auto& v : voices)
            if (! v.held && (best == nullptr || v.lastLevel < best->lastLevel))
                best = &v;

        if (best == nullptr)
            for (auto& v : voices)
                if (best == nullptr || v.age < best->age)
                    best = &v;

        fadeOutAsGhost (*best);
        return best;
    }

    void PreviewSynth::setVoiceFrequency (Voice& v, double freq) noexcept
    {
        v.curFreq = freq;

        for (int i = 0; i < 4; ++i)
            v.inc[i] = freq * static_cast<double> (v.ratio[i]) / sampleRate;

        v.ksLen = juce::jlimit (4.0f, 4000.0f, static_cast<float> (sampleRate / freq) - v.ksS);
    }

    void PreviewSynth::setupVoice (Voice& v, int timbre, float vel, double freq) noexcept
    {
        const auto& t = timbreAt (timbre);
        v.kind = t.kind;
        v.gain = t.gain;
        v.ic1 = v.ic2 = 0.0f;
        v.lfoPh = 0.0f;
        v.noise = static_cast<juce::uint32> (v.midiNote * 2654435761u + 12345u + static_cast<juce::uint32> (ageCounter) * 40503u);
        for (int i = 0; i < 4; ++i) { v.ratio[i] = 1.0f; v.amp[i] = 0.0f; v.dec[i] = 1.0f; v.ph[i] = 0.0; }
        v.aux = 0.0f;
        v.auxCoef = 1.0f;
        const auto randomPhase = [&] (int i) { v.ph[i] = 0.5 + 0.5 * static_cast<double> (nextNoise (v.noise)); };

        switch (t.kind)
        {
            case Piano:
                v.ratio[1] = cents (1.2f);               // a second string, a hair out of tune: the slow shimmer of a real piano
                v.aux = 0.5f + 0.45f * vel;              // a hard hit is bright ...
                v.auxCoef = timeConstant (0.9f, sampleRate);   // ... and mellows as it rings
                break;

            case EPiano:
                v.ratio[2] = 14.0f;
                v.amp[1] = 1.0f; v.dec[1] = timeConstant (0.70f, sampleRate);   // the "bark" of the tine fades into a mellow tone
                v.amp[2] = 1.0f; v.dec[2] = timeConstant (0.05f, sampleRate);   // the metallic tick of the hit
                break;

            case Organ:
                v.ratio[1] = 0.5f;
                v.ratio[2] = cents (6.0f);
                randomPhase (2);
                break;

            case Pad:
                v.ratio[1] = cents (9.0f); v.ratio[2] = cents (-9.0f); v.ratio[3] = 0.5f;
                randomPhase (0); randomPhase (1); randomPhase (2);
                v.auxCoef = timeConstant (1.0f, sampleRate);   // the filter slowly opens
                break;

            case Strings:
                v.ratio[1] = cents (7.0f); v.ratio[2] = cents (-7.0f);
                randomPhase (0); randomPhase (1); randomPhase (2);
                v.auxCoef = timeConstant (0.35f, sampleRate);
                v.dec[0] = timeConstant (0.5f, sampleRate);    // vibrato fades in after the note starts
                break;

            case Pluck:
                v.ratio[1] = cents (7.0f);
                randomPhase (0); randomPhase (1);
                v.aux = 1.0f; v.auxCoef = timeConstant (0.20f, sampleRate);   // the filter snaps shut
                break;

            case Bell:
                v.ratio[1] = 2.76f; v.ratio[2] = 5.40f; v.ratio[3] = 8.93f;
                v.amp[0] = 1.0f; v.amp[1] = 0.55f; v.amp[2] = 0.30f; v.amp[3] = 0.18f;
                v.dec[0] = timeConstant (2.4f, sampleRate); v.dec[1] = timeConstant (1.2f, sampleRate);
                v.dec[2] = timeConstant (0.6f, sampleRate); v.dec[3] = timeConstant (0.3f, sampleRate);
                break;

            case Synth:
                v.ratio[1] = cents (9.0f); v.ratio[2] = 0.5f;
                randomPhase (0); randomPhase (1);
                v.aux = 1.0f; v.auxCoef = timeConstant (0.35f, sampleRate);
                break;

            case Sub:
                break;

            case Guitar:
            {
                v.ksS = 0.5f;
                v.ksPrev = 0.0f;
                for (float& b : v.body) b = 0.0f;
                break;
            }
        }

        setVoiceFrequency (v, freq);

        if (t.kind == Guitar)
        {
            // The string is plucked: a burst of noise, softened for a soft touch and combed by where the pick lands.
            const int n = juce::jlimit (4, 4000, static_cast<int> (v.ksLen + 0.5f));
            v.ks.fill (0.0f);
            const float soft = 0.05f + 0.16f * vel;
            float lp = 0.0f, lp2 = 0.0f, sum = 0.0f;

            for (int i = 0; i < n; ++i)
            {
                lp += soft * (nextNoise (v.noise) - lp);
                lp2 += soft * (lp - lp2);
                v.ks[static_cast<size_t> (i)] = lp2;
            }

            const int pick = juce::jmax (1, static_cast<int> (static_cast<float> (n) * 0.17f));
            for (int i = n - 1; i >= pick; --i)
                v.ks[static_cast<size_t> (i)] -= 0.85f * v.ks[static_cast<size_t> (i - pick)];

            for (int i = 0; i < n; ++i) sum += v.ks[static_cast<size_t> (i)];
            const float mean = sum / static_cast<float> (n);
            float energy = 0.0f;
            for (int i = 0; i < n; ++i) { v.ks[static_cast<size_t> (i)] -= mean; energy += v.ks[static_cast<size_t> (i)] * v.ks[static_cast<size_t> (i)]; }
            const float norm = 0.35f / std::sqrt (juce::jmax (1.0e-9f, energy / static_cast<float> (n)));
            for (int i = 0; i < n; ++i) v.ks[static_cast<size_t> (i)] *= norm;

            v.ksW = n;
            v.ksLenCur = v.ksLen;
            const float t60 = juce::jlimit (0.8f, 4.0f, 3.2f * std::pow (110.0f / static_cast<float> (freq), 0.3f));
            v.ksRho = std::exp (-6.9f / (t60 * static_cast<float> (freq)));
            v.ksRhoRel = std::exp (-6.9f / (0.14f * static_cast<float> (freq)));   // a finger on the string: gone in ~0.15 s
            v.ksRhoCur = v.ksRho;
        }
    }

    float PreviewSynth::osc (Voice& v) noexcept
    {
        const float sr = static_cast<float> (sampleRate);
        const auto adv = [&v] (int i, double mul = 1.0) { v.ph[i] += v.inc[i] * mul; if (v.ph[i] >= 1.0) v.ph[i] -= 1.0; };
        const int maxHarm = juce::jlimit (1, 8, static_cast<int> (0.46 / juce::jmax (1.0e-6, v.inc[0])));

        // low-pass (state-variable filter), cutoff in Hz, k = 1 / Q
        const auto lowpass = [&v, sr] (float in, float fc, float k)
        {
            fc = juce::jlimit (30.0f, 0.45f * sr, fc);
            const float g = std::tan (3.14159265f * fc / sr);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = in - v.ic2;
            const float v1 = a1 * v.ic1 + a2 * v3;
            const float v2 = v.ic2 + a2 * v.ic1 + a3 * v3;
            v.ic1 = 2.0f * v1 - v.ic1;
            v.ic2 = 2.0f * v2 - v.ic2;
            return v2;
        };

        const float f0 = static_cast<float> (v.curFreq);

        switch (v.kind)
        {
            case Piano:
            {
                static constexpr float base[8] = { 1.0f, 0.60f, 0.40f, 0.26f, 0.16f, 0.10f, 0.06f, 0.04f };
                float w[8];
                float f = 1.0f;
                for (int k = 0; k < 8; ++k) { w[k] = base[k] * f; f *= v.aux; }
                v.aux = 0.42f + (v.aux - 0.42f) * v.auxCoef;

                static constexpr float w2[3] = { 0.80f, 0.30f, 0.12f };
                const float a = harmonics (v.ph[0], w, maxHarm);
                const float b = harmonics (v.ph[1], w2, juce::jmin (3, maxHarm));
                adv (0); adv (1);
                return (a + 0.55f * b) * 0.7f;
            }

            case EPiano:
            {
                const float i1 = 0.3f + 1.7f * (0.4f + 0.6f * v.velocitySmoothed) * v.amp[1];
                const float y = std::sin (twoPiF * static_cast<float> (v.ph[0]) + i1 * std::sin (twoPiF * static_cast<float> (v.ph[1])))
                              + 0.2f * (0.3f + v.velocitySmoothed) * v.amp[2] * std::sin (twoPiF * static_cast<float> (v.ph[2]));
                v.amp[1] *= v.dec[1];
                v.amp[2] *= v.dec[2];
                adv (0); adv (1); if (v.inc[2] < 0.45) adv (2);
                return y * 0.9f;
            }

            case Organ:
            {
                static constexpr float w[8] = { 1.0f, 0.80f, 0.45f, 0.38f, 0.0f, 0.22f, 0.0f, 0.12f };
                static constexpr float wc[3] = { 0.7f, 0.4f, 0.2f };
                const float a = harmonics (v.ph[0], w, maxHarm);
                const float sub = 0.55f * std::sin (twoPiF * static_cast<float> (v.ph[1]));
                const float ch = harmonics (v.ph[2], wc, juce::jmin (3, maxHarm));
                v.lfoPh += 6.2f / sr; if (v.lfoPh >= 1.0f) v.lfoPh -= 1.0f;   // a slow, light rotary shimmer
                adv (0); adv (1); adv (2, 1.0 + 0.0025 * std::sin (twoPiF * v.lfoPh));
                return (a + sub + 0.5f * ch) * 0.4f;
            }

            case Pad:
            {
                v.lfoPh += 0.3f / sr; if (v.lfoPh >= 1.0f) v.lfoPh -= 1.0f;
                v.aux = 1.0f - (1.0f - v.aux) * v.auxCoef;
                const float cutoff = (400.0f + 2600.0f * v.aux + 1.5f * f0) * (1.0f + 0.12f * std::sin (twoPiF * v.lfoPh));
                const float raw = (sawWave (v.ph[0], v.inc[0]) + sawWave (v.ph[1], v.inc[1]) + sawWave (v.ph[2], v.inc[2])) * 0.33f
                                + 0.45f * std::sin (twoPiF * static_cast<float> (v.ph[3]));
                adv (0); adv (1); adv (2); adv (3);
                return lowpass (raw, cutoff, 1.4f) * 0.8f;
            }

            case Strings:
            {
                v.lfoPh += 5.2f / sr; if (v.lfoPh >= 1.0f) v.lfoPh -= 1.0f;
                v.amp[0] = 1.0f - (1.0f - v.amp[0]) * v.dec[0];               // vibrato depth ramps 0 -> 1
                v.aux = 1.0f - (1.0f - v.aux) * v.auxCoef;
                const double vib = 1.0 + 0.0035 * v.amp[0] * std::sin (twoPiF * v.lfoPh);
                const float cutoff = f0 * 3.0f + 1400.0f * (0.4f + 0.6f * v.aux);
                const float raw = (sawWave (v.ph[0], v.inc[0]) + sawWave (v.ph[1], v.inc[1]) + sawWave (v.ph[2], v.inc[2])) * 0.33f;
                adv (0, vib); adv (1, vib); adv (2, vib);
                return lowpass (raw, cutoff, 1.2f) * 0.9f;
            }

            case Pluck:
            {
                v.aux *= v.auxCoef;
                const float cutoff = 700.0f + f0 + 4200.0f * (0.4f + 0.6f * v.velocitySmoothed) * v.aux;
                const float raw = (sawWave (v.ph[0], v.inc[0]) + sawWave (v.ph[1], v.inc[1])) * 0.5f;
                adv (0); adv (1);
                return lowpass (raw, cutoff, 0.9f);
            }

            case Bell:
            {
                float y = 0.0f;
                for (int i = 0; i < 4; ++i)
                {
                    if (v.inc[i] < 0.45)
                        y += v.amp[i] * std::sin (twoPiF * static_cast<float> (v.ph[i]));
                    v.amp[i] *= v.dec[i];
                    adv (i);
                }
                return y * 0.45f;
            }

            case Synth:
            {
                v.aux *= v.auxCoef;
                const float cutoff = 900.0f + f0 + 3200.0f * v.aux;
                const float raw = (sawWave (v.ph[0], v.inc[0]) + sawWave (v.ph[1], v.inc[1])) * 0.4f + 0.35f * squareWave (v.ph[2], v.inc[2]);
                adv (0); adv (1); adv (2);
                return lowpass (raw, cutoff, 0.8f);
            }

            case Sub:
            {
                static constexpr float w[3] = { 1.0f, 0.28f, 0.10f };
                const float y = harmonics (v.ph[0], w, juce::jmin (3, maxHarm));
                adv (0);
                return std::tanh (1.4f * y) * 0.75f;
            }

            case Guitar:
            default:
            {
                v.ksLenCur += (v.ksLen - v.ksLenCur) * 0.002f;
                float rp = static_cast<float> (v.ksW) - v.ksLenCur;
                if (rp < 0.0f) rp += 4096.0f;
                const int i0 = static_cast<int> (rp);
                const float frac = rp - static_cast<float> (i0);
                const float x = v.ks[static_cast<size_t> (i0 & 4095)] * (1.0f - frac) + v.ks[static_cast<size_t> ((i0 + 1) & 4095)] * frac;

                v.ksRhoCur += ((v.held ? v.ksRho : v.ksRhoRel) - v.ksRhoCur) * 0.002f;
                const float lp = (1.0f - v.ksS) * x + v.ksS * v.ksPrev;
                v.ksPrev = x;
                v.ks[static_cast<size_t> (v.ksW)] = lp * v.ksRhoCur;
                v.ksW = (v.ksW + 1) & 4095;

                // The body of the guitar: a few resonances (the air and the top plate) that the string rings
                // into. This is what makes a plucked string sound like a guitar and not like a wire.
                // a darker, rounder copy of the string carries the weight; the raw string is only the sparkle on top
                v.body[8] += bodyLpA * (x - v.body[8]);
                v.body[9] += bodyLpA * (v.body[8] - v.body[9]);
                float out = 0.30f * x + 0.9f * v.body[9];

                for (int i = 0; i < 4; ++i)
                {
                    const float g = bodyG[i], k = bodyK[i];
                    const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                    float& s1 = v.body[2 * i];
                    float& s2 = v.body[2 * i + 1];
                    const float v3 = x - s2;
                    const float v1 = a1 * s1 + a2 * v3;
                    const float v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2.0f * v1 - s1;
                    s2 = 2.0f * v2 - s2;
                    out += bodyAmt[i] * k * v1 * 2.0f;
                }

                return std::tanh (out * 1.1f) * 1.25f;   // a touch of warmth, and the loud first moment is rounded off
            }
        }
    }

    int PreviewSynth::legatoWindow() const noexcept
    {
        return static_cast<int> ((0.010 + 0.15 * legatoAmount) * sampleRate);
    }

    void PreviewSynth::noteOn (int midiNote, float velocity01, int timbre, int role) noexcept
    {
        role = juce::jlimit (0, 2, role);
        timbre = juce::jlimit (0, numTimbres - 1, timbre);
        if (midiNote >= 0 && midiNote < 128)
            ++holdCount[static_cast<size_t> (midiNote)];
        const int shifted = juce::jlimit (0, 127, midiNote + 12 * roleOctave[static_cast<size_t> (role)]);
        const double freq = 440.0 * std::pow (2.0, (shifted - 69) / 12.0);

        Voice* existing = findVoiceForNote (midiNote);
        Voice* voice = nullptr;
        bool joined = false;
        double slideFrom = -1.0;

        if (role >= 1 && (legatoOn || glideOn))
        {
            // The line's most recent voice (still sounding, held or releasing), if it is the same sound.
            Voice* previous = nullptr;
            for (auto& v : voices)
                if (v.active && v.role == role && v.timbreIndex == timbre && v.lastLevel > 1.0e-4f && (previous == nullptr || v.age > previous->age))
                    previous = &v;

            if (previous != nullptr)
            {
                const int window = legatoWindow();

                if (legatoOn && (previous->held || previous->sinceOff < window))
                {
                    voice = previous;
                    joined = true;
                }

                if (glideOn)
                    slideFrom = previous->curFreq;
            }
        }

        // The same pitch struck again (by anything, with any sound): the old voice finishes in a ghost and a fresh voice
        // starts, so neither the level nor the waveform ever jumps.
        if (existing != nullptr && existing != voice)
        {
            fadeOutAsGhost (*existing);
            existing->active = false;
            existing->held = false;
            existing->lastLevel = 0.0f;
        }

        bool freshVoice = false;

        if (voice == nullptr)
        {
            voice = takeVoiceForNewNote();
            freshVoice = true;
            voice->velocitySmoothed = 0.0f;
            voice->lastLevel = 0.0f;
            voice->adsr.reset();
        }

        const auto& t = timbreAt (timbre);
        const bool wasHeld = voice->held;

        voice->active = true;
        voice->held = true;
        voice->pendingOff = 0;
        voice->sinceOff = 0;
        voice->midiNote = midiNote;
        voice->age = ++ageCounter;
        voice->velocity = juce::jlimit (0.0f, 1.0f, velocity01);
        voice->role = role;
        voice->timbreIndex = timbre;

        // A new voice starts at its part's level; a voice that is joined keeps gliding (a snap here would be a click).
        if (freshVoice)
        {
            voice->roleLevel = roleGain[static_cast<size_t> (role)];
            voice->targetFreq = freq;
            setupVoice (*voice, timbre, voice->velocity, slideFrom > 0.0 ? slideFrom : freq);
        }

        voice->targetFreq = freq;

        if (slideFrom > 0.0 && std::abs (slideFrom - freq) > 1.0e-6)
        {
            const double ms = 30.0 * std::pow (800.0 / 30.0, static_cast<double> (glideAmount));
            const int samples = juce::jmax (1, static_cast<int> (ms * 0.001 * sampleRate));
            setVoiceFrequency (*voice, slideFrom);
            voice->glideLeft = samples;
            voice->glideMul = std::pow (freq / slideFrom, 1.0 / samples);
        }
        else
        {
            voice->glideLeft = 0;
            setVoiceFrequency (*voice, freq);
        }

        const float baseRelease = juce::jmax (t.release, minRelease);
        const float release = (role >= 1 && legatoOn) ? baseRelease * (1.0f + 2.0f * legatoAmount) : baseRelease;
        voice->adsr.setParameters (juce::ADSR::Parameters { juce::jmax (t.attack, minAttack), t.decay, t.sustain, release });

        // A joined note that was still held carries straight on (no new attack); everything else attacks from
        // wherever the envelope is, so nothing ever jumps.
        if (! (joined && wasHeld))
            voice->adsr.noteOn();
    }

    void PreviewSynth::noteOff (int midiNote) noexcept
    {
        // Another part (chords / bass / melody) still holds this pitch: it goes on.
        if (midiNote >= 0 && midiNote < 128)
        {
            auto& count = holdCount[static_cast<size_t> (midiNote)];
            if (count > 0 && --count > 0)
                return;
        }

        if (auto* voice = findVoiceForNote (midiNote))
        {
            if (voice->held && voice->role >= 1 && legatoOn)
            {
                // Legato: wait a moment before really letting go, so a note that follows straight away can take
                // this voice over without any new attack.
                voice->pendingOff = juce::jmax (1, legatoWindow());
                return;
            }

            if (voice->held)
                voice->releaseFrom = voice->envLast;
            voice->held = false;
            voice->adsr.noteOff();
        }
    }

    void PreviewSynth::allNotesOff() noexcept
    {
        holdCount.fill (0);
        for (auto& v : voices)
            if (v.active)
            {
                v.pendingOff = 0;
                if (v.held)
                    v.releaseFrom = v.envLast;
                v.held = false;
                v.adsr.noteOff();
            }
    }

    void PreviewSynth::releaseHeld() noexcept
    {
        holdCount.fill (0);
        for (auto& v : voices)
            if (v.active && v.held && v.pendingOff <= 0)   // (a legato voice waiting out its join window lets go by itself)
            {
                v.releaseFrom = v.envLast;
                v.held = false;
                v.adsr.noteOff();
            }
    }

    void PreviewSynth::renderBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
    {
        // A host may legally deliver a block larger than the maximum it
        // announced in prepareToPlay. Render in scratch-sized chunks rather
        // than dropping the block (which would be silence).
        const int chunkSize = scratchMono.getNumSamples();

        if (chunkSize <= 0)
            return;

        for (int done = 0; done < numSamples; done += chunkSize)
            renderChunk (buffer, startSample + done, juce::jmin (chunkSize, numSamples - done));
    }

    void PreviewSynth::renderChunk (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
    {
        if (numSamples <= 0)
            return;

        scratchMono.clear (0, 0, numSamples);
        auto* mono = scratchMono.getWritePointer (0);

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                float env = v.adsr.getNextSample();
                v.envLast = env;

                // The release follows a smooth S-curve (it starts and ends with a flat slope), not a straight line:
                // a straight ramp to zero ends in a corner that is heard as the sound being cut.
                if (! v.held && v.releaseFrom > 1.0e-6f)
                {
                    const float r = juce::jlimit (0.0f, 1.0f, env / v.releaseFrom);
                    env = v.releaseFrom * (r * r * (3.0f - 2.0f * r));
                }

                // Glide the velocity so a retrigger at a different level doesn't step.
                v.velocitySmoothed += (v.velocity - v.velocitySmoothed) * 0.01f;

                v.lastLevel = env * v.velocitySmoothed;

                // 0.4 headroom per voice, ahead of the soft clipper and the
                // user's Preview Volume, so chords stack without distorting.
                v.roleLevel += (roleGain[static_cast<size_t> (v.role)] - v.roleLevel) * 0.0012f;
                mono[i] += osc (v) * v.gain * v.roleLevel * v.lastLevel * 0.4f;

                if (v.glideLeft > 0)
                {
                    --v.glideLeft;
                    setVoiceFrequency (v, v.glideLeft == 0 ? v.targetFreq : v.curFreq * v.glideMul);
                }

                if (v.pendingOff > 0 && --v.pendingOff == 0)
                {
                    if (v.held)
                        v.releaseFrom = v.envLast;
                    v.held = false;
                    v.adsr.noteOff();
                }

                if (! v.held)
                    ++v.sinceOff;

                if (! v.adsr.isActive())
                {
                    v.active = false;
                    v.held = false;
                    v.lastLevel = 0.0f;
                    break;
                }
            }
        }

        // Voices that were stolen: finish their sound with a short linear fade.
        for (auto& g : ghosts)
        {
            if (! g.active)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                mono[i] += osc (g.v) * g.gain * g.level * 0.4f;

                g.level -= g.step;

                if (g.level <= 0.0f)
                {
                    g.active = false;
                    break;
                }
            }
        }

        // Belt and braces: one bad sample must never reach the filter (its memory would keep it for ever).
        for (int i = 0; i < numSamples; ++i)
            if (! std::isfinite (mono[i]))
                mono[i] = 0.0f;
            else
                mono[i] = juce::jlimit (-16.0f, 16.0f, mono[i]);

        juce::dsp::AudioBlock<float> monoBlock (scratchMono);
        auto trimmedBlock = monoBlock.getSubBlock (0, static_cast<size_t> (numSamples));
        juce::dsp::ProcessContextReplacing<float> context (trimmedBlock);
        toneFilter.process (context);

        // More notes together = a little less level each (a chord of 6 plus melody and bass used to
        // pile up past full scale and distort). Smoothed, so it never steps.
        int sounding = 0;
        for (const auto& v : voices) if (v.active) ++sounding;
        for (const auto& g : ghosts) if (g.active) ++sounding;
        const float polyTarget = 1.0f / std::sqrt (1.0f + 0.18f * static_cast<float> (juce::jmax (0, sounding - 1)));

        // Then a soft-knee limiter that is exactly linear below 0.6 (no colouring of normal playing) and
        // eases into the ceiling above it, followed by the smoothed volume.
        constexpr float knee = 0.6f, room = 0.4f;
        for (int i = 0; i < numSamples; ++i)
        {
            polyGain += (polyTarget - polyGain) * 0.0004f;
            const float x = mono[i] * polyGain;
            const float a = std::abs (x);
            const float y = a <= knee ? x : std::copysign (knee + room * std::tanh ((a - knee) / room), x);
            mono[i] = y * gainSmoothed.getNextValue();
        }

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            buffer.addFrom (channel, startSample, scratchMono, 0, 0, numSamples, 1.0f);
    }
}
