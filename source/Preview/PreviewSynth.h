#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

// =============================================================================
// A small, fixed-voice-count internal synth, so the plugin is audible on
// its own with nothing downstream listening to the MIDI it generates --
// see spec section 26 and the "press A, hear it" UX goal in section 50.
//
// Deliberately simple: one clean voice (two gently-detuned sine partials
// through an ADSR, with a shared low-pass on the mix for warmth), not the
// full Piano/EP/Organ/Synth/Pad/Pluck/Strings/Bass picker described for
// later. See STATUS.md for what's scoped out of this pass.
//
// Only ever driven from processBlock -- note events and rendering both
// happen on the audio thread in the same call, so there's no cross-thread
// hazard anywhere in this class and no atomics are needed.
// =============================================================================

namespace preview
{
    // The built-in preview sounds (simple additive voices, not samples).
    constexpr int numTimbres = 9;
    const char* timbreName (int index) noexcept;

    class PreviewSynth
    {
    public:
        PreviewSynth() = default;

        void prepare (double sampleRate, int maxBlockSize);
        void reset() noexcept;

        // role: 0 chords, 1 bass, 2 melody (each has its own level; see setRoleGain)
        void noteOn (int midiNote, float velocity01, int timbre = 0, int role = 0) noexcept;
        void noteOff (int midiNote) noexcept;
        void allNotesOff() noexcept;
        // Lets go of every voice that is still held (voices already releasing are left alone). Used as a safety net when no
        // MIDI note is sounding any more, so a lost Note Off can never leave a note ringing.
        void releaseHeld() noexcept;

        void renderBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;

        // Legato / glide shape the single-note lines (Melody and Bass); chords are left alone. `amount` is 0..1.
        //   legato: a new note takes over the line's sounding voice without a new attack, and notes ring a little
        //           longer (amount = how long a gap still counts as "joined" and how long the tail is);
        //   glide:  the pitch slides from the previous note to the new one (amount = slide time, ~30 ms .. 800 ms).
        void setLegato (bool on, float amount) noexcept { legatoOn = on; legatoAmount = juce::jlimit (0.0f, 1.0f, amount); }
        void setGlide (bool on, float amount) noexcept  { glideOn = on;  glideAmount = juce::jlimit (0.0f, 1.0f, amount); }

        void setGain (float linearGain) noexcept { gainSmoothed.setTargetValue (linearGain); }
        // Level of one role (0 = muted). Changes glide, so muting or moving a fader never clicks.
        void setRoleGain (int role, float linearGain) noexcept { roleGain[static_cast<size_t> (juce::jlimit (0, 2, role))] = linearGain; }

    private:
        // Click-free by construction:
        //   * a note that is already sounding (even one still releasing) is
        //     retriggered on the SAME voice with its phase left alone, so the
        //     waveform never jumps; only the envelope restarts, from where it is;
        //   * when every voice is busy, the one that is stolen is handed to a
        //     "ghost" that fades out over a couple of milliseconds while the
        //     new note takes the voice, so nothing is ever cut off;
        //   * velocity changes and the preview volume are smoothed;
        //   * the mix goes through a soft clipper instead of hard-clipping.
        struct Voice
        {
            bool active = false;
            bool held = false;                // false once note-off has arrived
            int midiNote = -1;
            juce::uint64 age = 0;
            double phase1 = 0.0, phase2 = 0.0, phase3 = 0.0;
            double phaseIncrement1 = 0.0, phaseIncrement2 = 0.0, phaseIncrement3 = 0.0;
            float mix2 = 0.28f, mix3 = 0.0f, gain = 1.0f;   // partial mix and level of this sound
            float ratio2 = 2.0f, ratio3 = 3.0f;
            double curFreq = 440.0, targetFreq = 440.0;     // current pitch (it slides while gliding)
            double glideMul = 1.0;                          // per-sample frequency factor while sliding
            int glideLeft = 0;
            int pendingOff = 0;                             // legato: note-off held back this many samples
            int sinceOff = 0;                               // samples since note-off (for legato joining)
            int role = 0;
            float roleLevel = 1.0f;           // glides towards the role's gain
            int timbreIndex = -1;             // the sound this voice was started with
            float envLast = 0.0f;             // the envelope's last value (where a release starts from)
            float releaseFrom = 0.0f;         // the envelope when the note was let go
            float velocity = 0.0f;            // target
            float velocitySmoothed = 0.0f;
            float lastLevel = 0.0f;           // envelope * velocity at the last sample
            juce::ADSR adsr;
        };

        struct Ghost
        {
            bool active = false;
            double phase1 = 0.0, phase2 = 0.0, phase3 = 0.0;
            double phaseIncrement1 = 0.0, phaseIncrement2 = 0.0, phaseIncrement3 = 0.0;
            float mix2 = 0.28f, mix3 = 0.0f, gain = 1.0f;
            float level = 0.0f;
            float step = 0.0f;
        };

        static constexpr int maxVoices = 96;            // enough for fast chords with long tails plus bass and melody, so voices are (almost) never stolen
        static constexpr int maxGhosts = 32;
        static constexpr int stealFadeSamples = 2048;   // ~46 ms: a stolen voice fades out, it is not chopped

        double sampleRate = 44100.0;
        juce::SmoothedValue<float> gainSmoothed { 0.7f };
        std::array<float, 3> roleGain { 1.0f, 1.0f, 1.0f };
        juce::ADSR::Parameters adsrParams { 0.008f, 0.25f, 0.55f, 0.45f };
        juce::uint64 ageCounter = 0;
        bool legatoOn = false, glideOn = false;
        float legatoAmount = 0.5f, glideAmount = 0.4f;

        juce::dsp::IIR::Filter<float> toneFilter;
        float polyGain = 1.0f;   // gentle gain-down as more notes sound together (smoothed), so stacks don't overload
        juce::AudioBuffer<float> scratchMono;

        // How many Note Ons of each pitch have not had their Note Off yet. The chords, the bass and the melody can sound the
        // same pitch at once (a melody on a chord tone, a bass doubling the root): the note must go on until the LAST of them ends.
        std::array<int, 128> holdCount {};

        std::array<Voice, maxVoices> voices;
        std::array<Ghost, maxGhosts> ghosts;

        void renderChunk (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;
        Voice* findVoiceForNote (int midiNote) noexcept;
        Voice* takeVoiceForNewNote() noexcept;
        void fadeOutAsGhost (const Voice&) noexcept;
        void setVoiceFrequency (Voice&, double freq) noexcept;
        int legatoWindow() const noexcept;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewSynth)
    };
}
