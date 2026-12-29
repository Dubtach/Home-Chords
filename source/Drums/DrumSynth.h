#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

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

    inline constexpr int numKits = 12;   // the first five are the originals (their order never changes)
    const char* kitName (int index) noexcept;

    class DrumSynth
    {
    public:
        DrumSynth() = default;

        void prepare (double sampleRate) noexcept;
        void reset() noexcept;

        // velocity 0..1; gain is a linear scale applied to this hit; kit 0..numKits-1 shapes
        // the sound (-1 = neutral and bright: used by the metronome). `accent` raises a Beep's pitch.
        void trigger (Sound sound, float velocity, float gain, int kit, bool accent = false) noexcept;

        // Adds the mix of all sounding voices into every channel of `buffer`.
        void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;

        // Fades every sounding hit out over ~15 ms (used when the transport stops, so a long
        // tail does not ring on after Stop).
        void damp() noexcept;
        // Mute / solo: the whole drum sound (the hits that are already ringing too) glides to this level over about 20 ms.
        void setMasterGain (float g) noexcept { masterTarget = g; }

        bool isSilent() const noexcept;

    private:
        // A state-variable filter (topology-preserving), enough for the noise / tone shaping below.
        struct Svf
        {
            float a1 = 0, a2 = 0, a3 = 0, k = 1, ic1 = 0, ic2 = 0;

            void set (float cutoff, float q, double sampleRate) noexcept
            {
                const float g = std::tan (3.14159265f * juce::jmin (cutoff, static_cast<float> (sampleRate) * 0.45f) / static_cast<float> (sampleRate));
                k = 1.0f / q;
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
            }

            // Returns band-pass; low / high through the references.
            float run (float in, float& low, float& high) noexcept
            {
                const float v3 = in - ic2;
                const float v1 = a1 * ic1 + a2 * v3;
                const float v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0f * v1 - ic1;
                ic2 = 2.0f * v2 - ic2;
                low = v2;
                high = in - k * v1 - v2;
                return v1;
            }
        };

        struct Voice
        {
            bool active = false;
            bool isMetro = false;   // the metronome / count-in click: not part of the drums' mute / solo
            Sound sound = Sound::Kick;
            juce::uint64 age = 0;       // when triggered, for stealing
            int t = 0;                  // samples since trigger
            double phase[6] = { 0, 0, 0, 0, 0, 0 };
            float freq = 100.0f;        // main pitch (Hz)
            float drop = 0.0f;          // pitch envelope depth (multiples of freq)
            float decay = 0.1f;         // main envelope time constant (s)
            float noiseDecay = 0.05f;
            float drive = 1.0f;         // saturation amount (>1 = more)
            float bright = 0.5f;        // 0..1 tone of the noise parts
            float lp = 1.0f;            // output one-pole low-pass coefficient (1 = off)
            float sat = 1.0f;           // output soft-saturation drive of the kit
            int crush = 1;              // sample-hold factor (lo-fi kits)
            int crushCount = 0;
            float crushHold = 0.0f;
            float kitMix = 0.5f;        // kit-specific mix parameter (tone layer / metal amount)
            float kitHp = 7000.0f;      // kit-specific filter frequency (Hz)
            float click = 0.2f;         // kick beater click amount
            float lpState = 0.0f;
            float lpState2 = 0.0f;
            float level = 1.0f;
            float dampGain = 1.0f, dampStep = 0.0f;
            float lifetime = 1.0f;      // seconds until it is inaudible
            bool accent = false;
            Svf filterA, filterB;
            juce::uint32 rng = 1;
        };

        static constexpr int maxVoices = 64;
        std::array<Voice, maxVoices> voices {};
        double sampleRate = 44100.0;
        float masterGain = 1.0f, masterTarget = 1.0f;
        juce::uint64 counter = 0;
        juce::uint32 seed = 0x12345u;
    };
}
