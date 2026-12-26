#pragma once

#include "ChordEvent.h"
#include <array>
#include <cmath>

// =============================================================================
// The playback style: Rhythm, Bass, Arp mode/rate and Gate apply to the
// selected chords, or to every chord on the timeline when nothing is selected.
// The values live on each ChordEvent (the sequencer and the MIDI exporter read
// them from there). The parameters hold the default stamped onto new chords
// and are updated whenever the whole timeline is changed at once.
//
// This header also owns the choice-list <-> value tables, so the editor's
// combo boxes, the processor's parameters and the tests all agree.
// =============================================================================

namespace progression
{
    inline constexpr int numRhythmChoices = 8;
    inline constexpr int numBassChoices = 5;       // Root, 3rd, 5th, 7th, Auto (Custom needs a pitch, so it isn't global)

    // Smooth voicing's decision for one chord (kept here so the progression layer needn't know the player).
    struct VoicePlanHolder { int inversion = 0; int octaveShift = 0; bool smoothed = false; };

    // The bass choices are what the buttons show: 0 Root, 1 3rd, 2 5th, 3 7th, 4 Auto (Smooth voicing decides).
    inline BassMode bassFromChoice (int choice) noexcept
    {
        switch (choice)
        {
            case 0:  return BassMode::Root;
            case 1:  return BassMode::Third;
            case 2:  return BassMode::Fifth;
            case 3:  return BassMode::Seventh;
            default: return BassMode::InversionBass;
        }
    }

    // -1 for a mode the buttons don't offer (a custom slash bass).
    inline int choiceFromBass (BassMode mode) noexcept
    {
        switch (mode)
        {
            case BassMode::Root:          return 0;
            case BassMode::Third:         return 1;
            case BassMode::Fifth:         return 2;
            case BassMode::Seventh:       return 3;
            case BassMode::InversionBass: return 4;
            default:                      return -1;
        }
    }
    inline constexpr int numArpModeChoices = 5;
    inline constexpr int numArpRateChoices = 4;
    inline constexpr int numGateChoices = 4;

    inline constexpr std::array<double, numArpRateChoices> arpRateBeatsByChoice { 1.0, 0.5, 0.25, 0.125 };   // 1/4 .. 1/32
    inline constexpr std::array<double, numGateChoices> gateByChoice { 0.25, 0.5, 0.8, 1.0 };                // 25%, 50%, 80%, legato

    // The voicing / feel controls that can differ per chord. With chords selected, the footer's
    // Octave, Spread and Vel / Hum / Var controls edit these on the selection.
    enum class VoiceField { Octave = 0, Spread, Velocity, HumanTime, HumanVel };

    inline void applyVoiceField (ChordEvent& event, VoiceField field, double value) noexcept
    {
        switch (field)
        {
            case VoiceField::Octave:    event.octaveOffset = juce::jlimit (-3, 3, static_cast<int> (std::lround (value))); break;
            case VoiceField::Spread:    event.spread = juce::jlimit (0, 3, static_cast<int> (std::lround (value))); break;
            case VoiceField::Velocity:  event.velocity = juce::jlimit (1, 127, static_cast<int> (std::lround (value))); break;
            case VoiceField::HumanTime: event.humanTimeMs = static_cast<float> (juce::jlimit (0.0, 50.0, value)); break;
            case VoiceField::HumanVel:  event.humanVel = static_cast<float> (juce::jlimit (0.0, 1.0, value)); break;
        }
    }

    // The chord's own value, or `globalValue` where it follows the global control.
    inline double voiceFieldValue (const ChordEvent& event, VoiceField field, double globalValue) noexcept
    {
        switch (field)
        {
            case VoiceField::Octave:    return event.octaveOffset;
            case VoiceField::Spread:    return event.spread >= 0 ? event.spread : globalValue;
            case VoiceField::Velocity:  return event.velocity;
            case VoiceField::HumanTime: return event.humanTimeMs >= 0.0f ? event.humanTimeMs : globalValue;
            case VoiceField::HumanVel:  return event.humanVel >= 0.0f ? event.humanVel : globalValue;
        }
        return 0.0;
    }

    // One of the five playback controls, for changing a single field.
    enum class PlaybackField { Rhythm = 0, Bass, ArpMode, ArpRate, Gate };

    // Writes one control's choice index onto an event.
    inline void applyField (ChordEvent& event, PlaybackField field, int choice) noexcept
    {
        const auto clampIndex = [] (int v, int count) { return v < 0 ? 0 : (v >= count ? count - 1 : v); };

        switch (field)
        {
            case PlaybackField::Rhythm:  event.rhythm = static_cast<RhythmPattern> (clampIndex (choice, numRhythmChoices)); break;
            case PlaybackField::Bass:
                event.bassMode = bassFromChoice (clampIndex (choice, numBassChoices));
                event.voicingSet = event.bassMode != BassMode::InversionBass;   // a chosen bass note: this chord is now yours
                break;
            case PlaybackField::ArpMode: event.arpMode = static_cast<ArpMode> (clampIndex (choice, numArpModeChoices)); break;
            case PlaybackField::ArpRate: event.arpRateBeats = arpRateBeatsByChoice[static_cast<size_t> (clampIndex (choice, numArpRateChoices))]; break;
            case PlaybackField::Gate:    event.arpGate = gateByChoice[static_cast<size_t> (clampIndex (choice, numGateChoices))]; break;
        }
    }

    // The choice index an event currently has for one control, or -1 when the
    // value isn't one the combo box offers (e.g. a custom bass note).
    inline int fieldChoice (const ChordEvent& event, PlaybackField field) noexcept
    {
        const auto nearest = [] (const auto& table, double value)
        {
            for (size_t i = 0; i < table.size(); ++i)
                if (std::abs (table[i] - value) < 1.0e-6)
                    return static_cast<int> (i);
            return -1;
        };

        switch (field)
        {
            case PlaybackField::Rhythm:  return static_cast<int> (event.rhythm);
            case PlaybackField::Bass:    return choiceFromBass (event.bassMode);
            case PlaybackField::ArpMode: return static_cast<int> (event.arpMode);
            case PlaybackField::ArpRate: return nearest (arpRateBeatsByChoice, event.arpRateBeats);
            case PlaybackField::Gate:    return nearest (gateByChoice, event.arpGate);
        }

        return -1;
    }

    struct PlaybackSettings
    {
        RhythmPattern rhythm = RhythmPattern::Sustained;
        BassMode bassMode = BassMode::InversionBass;
        ArpMode arpMode = ArpMode::Off;
        double arpRateBeats = 0.25;
        double arpGate = 0.8;

        // Builds settings from the parameters' choice indices (each clamped).
        static PlaybackSettings fromChoices (int rhythmIndex, int bassIndex, int arpModeIndex, int arpRateIndex, int gateIndex) noexcept
        {
            const auto clampIndex = [] (int v, int count) { return v < 0 ? 0 : (v >= count ? count - 1 : v); };

            PlaybackSettings s;
            s.rhythm = static_cast<RhythmPattern> (clampIndex (rhythmIndex, numRhythmChoices));
            s.bassMode = bassFromChoice (clampIndex (bassIndex, numBassChoices));
            s.arpMode = static_cast<ArpMode> (clampIndex (arpModeIndex, numArpModeChoices));
            s.arpRateBeats = arpRateBeatsByChoice[static_cast<size_t> (clampIndex (arpRateIndex, numArpRateChoices))];
            s.arpGate = gateByChoice[static_cast<size_t> (clampIndex (gateIndex, numGateChoices))];
            return s;
        }

        void applyTo (ChordEvent& event) const noexcept
        {
            event.rhythm = rhythm;
            event.bassMode = bassMode;
            event.arpMode = arpMode;
            event.arpRateBeats = arpRateBeats;
            event.arpGate = arpGate;
        }

        // True if `event` already carries exactly these settings.
        bool matches (const ChordEvent& event) const noexcept
        {
            return event.rhythm == rhythm && event.bassMode == bassMode && event.arpMode == arpMode
                && event.arpRateBeats == arpRateBeats && event.arpGate == arpGate;
        }
    };
}
