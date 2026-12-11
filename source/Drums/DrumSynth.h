#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

// =============================================================================
// A tiny synthesised percussion voice bank: drums for the groove preview and the
// sounds of the metronome. No samples -- every sound is a few oscillators and
// some filtered noise with a decay envelope, so it is real-time safe (fixed
// voice pool, no allocation) and adds nothing to the plugin's size.
//
// Audio thread only. Hits are triggered and rendered in the same call chain.
// =============================================================================

namespace drums
{
    enum class Sound
    {
        Kick = 0, Snare, HatClosed, HatOpen, Clap, Rim, Tom, Cowbell, Wood, Click, Beep
    };

    inline constexpr int numKits = 5;
    const char* kitName (int index) noexcept;

    class DrumSynth
    {
    public:
        DrumSynth() = default;

        void prepare (double sampleRate) noexcept;
        void reset() noexcept;

        // velocity 0..1; gain is a linear scale applied to this hit; kit 0..numKits-1 shapes
        // the sound (ignored by the metronome sounds). `accent` raises a Beep's pitch.
        void trigger (Sound sound, float velocity, float gain, int kit, bool accent = false) noexcept;

        // Adds the mix of all sounding voices into every channel of `buffer`.
        void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;

        // Fades every sounding hit out over ~15 ms (used when the transport stops, so a long
        // tail does not ring on after Stop).
        void damp() noexcept;

        bool isSilent() const noexcept;

    private:
        struct Voice
        {
            bool active = false;
            Sound sound = Sound::Kick;
            juce::uint64 age = 0;       // when triggered, for stealing
            int t = 0;                  // samples since trigger
            double phase = 0.0, phase2 = 0.0;
            float baseFreq = 100.0f, freq2 = 0.0f;
            float pitchDrop = 0.0f, pitchRate = 0.0f;   // freq = base * (1 + drop * exp(-t * rate))
            float ampDecay = 0.1f;                       // seconds (time constant)
            float noiseAmount = 0.0f, noiseDecay = 0.1f;
            float tone = 0.5f;                           // 0 = dark noise .. 1 = bright noise
            float lpCoeff = 1.0f;                        // 1 = no smoothing
            float lpState = 0.0f;
            float noiseLp = 0.0f;
            float level = 1.0f;
            float clapBursts = 0.0f;
            float dampGain = 1.0f, dampStep = 0.0f;
            juce::uint32 rng = 1;
        };

        static constexpr int maxVoices = 24;
        std::array<Voice, maxVoices> voices {};
        double sampleRate = 44100.0;
        juce::uint64 counter = 0;
        juce::uint32 seed = 0x12345u;
    };
}
