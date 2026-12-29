#include "PreviewSynth.h"
#include <cmath>

namespace preview
{
    namespace
    {
        // Up to three partials (the 1st is the note itself), an envelope and a level.
        struct Timbre
        {
            const char* name;
            float ratio2, mix2, ratio3, mix3;
            float attack, decay, sustain, release;
            float gain;
        };

        constexpr Timbre timbres[numTimbres] =
        {
            { "Soft Piano", 2.005f, 0.28f, 3.0f,  0.00f, 0.008f, 0.25f, 0.55f, 0.45f, 1.00f },
            { "E-Piano",    2.0f,   0.22f, 7.0f,  0.05f, 0.004f, 0.60f, 0.35f, 0.40f, 1.00f },
            { "Organ",      2.0f,   0.35f, 3.0f,  0.22f, 0.010f, 0.05f, 0.90f, 0.08f, 0.80f },
            { "Pad",        1.006f, 0.50f, 0.5f,  0.20f, 0.500f, 0.30f, 0.80f, 1.20f, 0.85f },
            { "Pluck",      2.0f,   0.35f, 3.0f,  0.18f, 0.002f, 0.22f, 0.04f, 0.20f, 1.10f },
            { "Strings",    1.004f, 0.45f, 2.0f,  0.25f, 0.250f, 0.20f, 0.80f, 0.50f, 0.85f },
            { "Bell",       2.76f,  0.40f, 5.4f,  0.20f, 0.001f, 0.90f, 0.08f, 0.80f, 0.95f },
            { "Synth",      3.0f,   0.30f, 5.0f,  0.18f, 0.010f, 0.15f, 0.60f, 0.20f, 0.85f },
            { "Sub",        2.0f,   0.10f, 3.0f,  0.00f, 0.010f, 0.10f, 0.90f, 0.12f, 1.15f },
        };

        // No envelope may start or end faster than this: a note that begins in 1-2 ms clicks, and one that stops
        // in a few ms sounds chopped. These are the smallest values that take both away.
        constexpr float minAttack = 0.006f;    // 6 ms
        constexpr float minRelease = 0.15f;    // 150 ms

        const Timbre& timbreAt (int index) noexcept
        {
            return timbres[juce::jlimit (0, numTimbres - 1, index)];
        }
    }

    const char* timbreName (int index) noexcept { return timbreAt (index).name; }

    void PreviewSynth::prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate;
        gainSmoothed.reset (sampleRate, 0.02);

        for (auto& v : voices)
        {
            v.adsr.setSampleRate (sampleRate);
            v.adsr.setParameters (adsrParams);
        }

        *toneFilter.coefficients = *juce::dsp::IIR::Coefficients<float>::makeLowPass (sampleRate, 4200.0f, 0.7f);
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
            v.phase1 = v.phase2 = v.phase3 = 0.0;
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
        target->phase1 = v.phase1;
        target->phase2 = v.phase2;
        target->phase3 = v.phase3;
        target->phaseIncrement1 = v.phaseIncrement1;
        target->phaseIncrement2 = v.phaseIncrement2;
        target->phaseIncrement3 = v.phaseIncrement3;
        target->mix2 = v.mix2;
        target->mix3 = v.mix3;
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
        v.phaseIncrement1 = juce::MathConstants<double>::twoPi * freq / sampleRate;
        v.phaseIncrement2 = juce::MathConstants<double>::twoPi * (freq * v.ratio2) / sampleRate;
        v.phaseIncrement3 = juce::MathConstants<double>::twoPi * (freq * v.ratio3) / sampleRate;
    }

    int PreviewSynth::legatoWindow() const noexcept
    {
        return static_cast<int> ((0.010 + 0.15 * legatoAmount) * sampleRate);
    }

    void PreviewSynth::noteOn (int midiNote, float velocity01, int timbre, int role) noexcept
    {
        role = juce::jlimit (0, 2, role);
        if (midiNote >= 0 && midiNote < 128)
            ++holdCount[static_cast<size_t> (midiNote)];
        const double freq = 440.0 * std::pow (2.0, (midiNote - 69) / 12.0);

        Voice* voice = findVoiceForNote (midiNote);

        // The same pitch is struck again with a DIFFERENT sound (e.g. the melody on a chord tone): the old voice fades out
        // on its own and a new one starts, so neither the level nor the waveform ever jumps.
        if (voice != nullptr && voice->timbreIndex != timbre)
        {
            fadeOutAsGhost (*voice);
            voice->active = false;
            voice->held = false;
            voice->lastLevel = 0.0f;
            voice = nullptr;
        }

        bool freshVoice = false;
        bool joined = false;
        double slideFrom = -1.0;

        if (voice == nullptr && role >= 1 && (legatoOn || glideOn))
        {
            // The line's most recent voice (still sounding, held or releasing).
            Voice* previous = nullptr;
            for (auto& v : voices)
                if (v.active && v.role == role && v.lastLevel > 1.0e-4f && (previous == nullptr || v.age > previous->age))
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

        if (voice == nullptr)
        {
            voice = takeVoiceForNewNote();
            freshVoice = true;
            voice->phase1 = 0.0;
            voice->phase2 = 0.0;
            voice->phase3 = 0.0;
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
        voice->ratio2 = t.ratio2;     // (Soft Piano: a touch sharp of a true octave, for a slow gentle beating)
        voice->ratio3 = t.ratio3;
        voice->mix2 = t.mix2;
        voice->mix3 = t.mix3;
        voice->gain = t.gain;
        voice->role = role;
        voice->timbreIndex = timbre;

        // A new voice starts at its part's level; a voice that is struck again keeps gliding (a snap here would be a click).
        if (freshVoice)
            voice->roleLevel = roleGain[static_cast<size_t> (role)];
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
        constexpr double twoPi = juce::MathConstants<double>::twoPi;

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

                const auto sample1 = static_cast<float> (std::sin (v.phase1));
                const auto sample2 = static_cast<float> (std::sin (v.phase2));
                const auto sample3 = static_cast<float> (std::sin (v.phase3));
                const float blended = sample1 * (1.0f - v.mix2 - v.mix3) + sample2 * v.mix2 + sample3 * v.mix3;

                v.lastLevel = env * v.velocitySmoothed;

                // 0.4 headroom per voice, ahead of the soft clipper and the
                // user's Preview Volume, so chords stack without distorting.
                v.roleLevel += (roleGain[static_cast<size_t> (v.role)] - v.roleLevel) * 0.0012f;
                mono[i] += blended * v.gain * v.roleLevel * v.lastLevel * 0.4f;

                v.phase1 += v.phaseIncrement1;
                v.phase2 += v.phaseIncrement2;
                v.phase3 += v.phaseIncrement3;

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

                if (v.phase1 >= twoPi) v.phase1 -= twoPi;
                if (v.phase2 >= twoPi) v.phase2 -= twoPi;
                if (v.phase3 >= twoPi) v.phase3 -= twoPi;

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
                const auto sample1 = static_cast<float> (std::sin (g.phase1));
                const auto sample2 = static_cast<float> (std::sin (g.phase2));
                const auto sample3 = static_cast<float> (std::sin (g.phase3));
                mono[i] += (sample1 * (1.0f - g.mix2 - g.mix3) + sample2 * g.mix2 + sample3 * g.mix3) * g.gain * g.level * 0.4f;

                g.phase1 += g.phaseIncrement1;
                g.phase2 += g.phaseIncrement2;
                g.phase3 += g.phaseIncrement3;

                if (g.phase1 >= twoPi) g.phase1 -= twoPi;
                if (g.phase2 >= twoPi) g.phase2 -= twoPi;
                if (g.phase3 >= twoPi) g.phase3 -= twoPi;

                g.level -= g.step;

                if (g.level <= 0.0f)
                {
                    g.active = false;
                    break;
                }
            }
        }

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
