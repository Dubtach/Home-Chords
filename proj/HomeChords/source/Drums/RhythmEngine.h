#pragma once

#include "DrumSynth.h"
#include "DrumPatterns.h"
#include <atomic>

// =============================================================================
// Metronome + drum loop. Stateless with respect to the beat: every block it is
// told where the timeline playhead is (in beats) and works out which clicks and
// drum steps fall inside the block, so it is always locked to the sequencer --
// loops, host locates and tempo changes included -- and never drifts.
//
// Settings are atomics written by the message thread / processBlock.
// Audio thread: render(); message thread: the setters.
// =============================================================================

namespace drums
{
    struct RhythmSettings
    {
        // Metronome
        bool metroOn = false;
        int metroSound = 0;            // Click, Wood, Cowbell, Beep, Hi-hat
        float metroVolume = 0.7f;      // 0..1 linear
        // Drums
        bool drumsOn = false;
        int pattern = 0;
        int kit = 0;
        float swing = 0.0f;            // 0..0.6, delays every second 16th
        float drumGain = 0.35f;        // linear
        bool fill = true;
        int fillEvery = 4;             // a fill closes every Nth bar (2, 4 or 8)
        float humanize = 0.0f;         // 0..1: tiny timing and velocity differences
        float density = 1.0f;          // 0..1: thins out hats, ghost notes and percussion (kick, snare and clap stay)
        bool midiOut = false;
        double beatsPerBar = 4.0;      // quarter-note beats in a bar (3.5 for 7/8 ...)
        double clickBeats = 1.0;       // metronome click spacing in quarter-note beats
    };

    inline constexpr int numMetroSounds = 5;
    const char* metroSoundName (int index) noexcept;

    class RhythmEngine
    {
    public:
        void prepare (double sampleRate) noexcept { synth.prepare (sampleRate); sr = sampleRate; }
        void reset() noexcept { synth.reset(); }
        void damp() noexcept { synth.damp(); }

        // Renders the block's hits. [startBeat, startBeat + beatsAdvanced) is the span the
        // playhead covers during this block; `playing` false renders only tails of earlier hits.
        // When the playhead wrapped (loop) or jumped inside the block, pass the two spans via
        // renderSpan twice -- see PluginProcessor.
        // `midi`, when non-null and settings.midiOut, receives the drum hits as GM notes on channel 10.
        void renderSpan (const RhythmSettings& s, juce::AudioBuffer<float>& buffer, juce::MidiBuffer* midi,
                         int sampleBase, int sampleCount, double startBeat, double beatsPerSample) noexcept;

        // Count-in clicks: `beatIndexStart` is the running beat count since the count-in began.
        void renderCountIn (const RhythmSettings& s, juce::AudioBuffer<float>& buffer,
                            int sampleBase, int sampleCount, double startBeat, double beatsPerSample) noexcept;

        // Mixes the sounding tails into the buffer for the given range.
        void renderAudio (juce::AudioBuffer<float>& buffer, int start, int count) noexcept { synth.render (buffer, start, count); }

        // Plays the hit(s) of a single step now (used by the editor's pattern preview is not needed here).
        DrumSynth& getSynth() noexcept { return synth; }

        // True when bar `bar` is a fill bar (every 4th).
        static bool isFillBar (long long bar, int every = 4) noexcept { every = juce::jmax (1, every); return (bar % every) == every - 1; }

    private:
        DrumSynth synth;
        double sr = 44100.0;

        void triggerMetro (const RhythmSettings& s, bool accent) noexcept;
    };
}
