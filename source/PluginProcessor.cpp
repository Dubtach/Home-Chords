#include <array>
#include "PluginProcessor.h"
#include "Progression/Variation.h"
#include "MusicTheory/TimeSignature.h"
#include "PluginEditor.h"
#include <cmath>
#include "Progression/Retune.h"
#include "MusicTheory/Voicing.h"

namespace
{
    // An external MIDI keyboard's white keys map to the 7 chord slots by
    // ordinal position within an octave -- C=slot 1, D=slot 2, ... B=slot
    // 7 -- regardless of which Key/Scale is currently selected. The white
    // keys' pitch classes (0,2,4,5,7,9,11) happen to be exactly the major
    // scale pattern, so this reads as "play C major's white keys, get
    // degrees I-VII of whatever's selected", matching how most chord-pad
    // controllers treat a keyboard. Black keys aren't mapped to anything
    // (returns -1), so they pass through this plugin harmlessly ignored.
    int whiteKeySlotForPitchClass (int pitchClass) noexcept
    {
        switch (pitchClass)
        {
            case 0:  return 0;   // C
            case 2:  return 1;   // D
            case 4:  return 2;   // E
            case 5:  return 3;   // F
            case 7:  return 4;   // G
            case 9:  return 5;   // A
            case 11: return 6;   // B
            default: return -1;  // black key
        }
    }
}

HomeChordsAudioProcessor::HomeChordsAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameters())
{
    // Cached once here (message thread, construction time -- string
    // building is fine) so processBlock never has to build a parameter-ID
    // string just to read one of these every block.
    for (int slot = 0; slot < musictheory::maxDiatonicSlots; ++slot)
    {
        qualityOverrideParams[static_cast<size_t> (slot)] = apvts.getRawParameterValue (qualityParamId (slot));
        extensionOverrideParams[static_cast<size_t> (slot)] = apvts.getRawParameterValue (extensionParamId (slot));
        colourOverrideParams[static_cast<size_t> (slot)] = apvts.getRawParameterValue (colourParamId (slot));
    }

    keyParam           = apvts.getRawParameterValue ("KEY");
    scaleParam         = apvts.getRawParameterValue ("SCALE");
    retunedKey = static_cast<int> (keyParam->load());
    retunedScale = static_cast<int> (scaleParam->load());
    sequencePlayer.setKeyTonic (getKeyTonicPitchClass());
    apvts.addParameterListener ("KEY", this);
    apvts.addParameterListener ("SCALE", this);
    octaveParam        = apvts.getRawParameterValue ("OCTAVE");
    homeOctaveParam    = apvts.getRawParameterValue ("HOME_OCTAVE");
    velocityParam      = apvts.getRawParameterValue ("VELOCITY");
    previewGainParam   = apvts.getRawParameterValue ("PREVIEW_GAIN");
    autoInversionParam = apvts.getRawParameterValue ("AUTO_INVERSION");
    keysSmoothParam = apvts.getRawParameterValue ("KEYS_SMOOTH");
    tempoParam         = apvts.getRawParameterValue ("TEMPO");
    loopEnabledParam   = apvts.getRawParameterValue ("LOOP_ENABLED");
    voicingParam       = apvts.getRawParameterValue ("VOICING");
    humanizeTimeParam  = apvts.getRawParameterValue ("HUMANIZE_TIME");
    humanizeVelParam   = apvts.getRawParameterValue ("HUMANIZE_VEL");
    timeSigParam       = apvts.getRawParameterValue ("TIME_SIG");
    layerOnParam       = apvts.getRawParameterValue ("LAYER_ON");
    layerBusyParam     = apvts.getRawParameterValue ("LAYER_BUSY");
    layerRepeatParam   = apvts.getRawParameterValue ("LAYER_REPEAT");
    layerLeapParam     = apvts.getRawParameterValue ("LAYER_LEAP");
    layerLenParam      = apvts.getRawParameterValue ("LAYER_LEN");
    layerOctParam      = apvts.getRawParameterValue ("LAYER_OCT");
    layerVelParam      = apvts.getRawParameterValue ("LAYER_VEL");
    soundChordsParam   = apvts.getRawParameterValue ("SOUND_CHORDS");
    soundMelodyParam   = apvts.getRawParameterValue ("SOUND_MELODY");
    soundBassParam     = apvts.getRawParameterValue ("SOUND_BASS");
    previewOnParam     = apvts.getRawParameterValue ("PREVIEW_ON");
    midiChannelParam   = apvts.getRawParameterValue ("MIDI_CHANNEL");
    melodyMidiParam    = apvts.getRawParameterValue ("MELODY_MIDI");
    melodyChannelParam = apvts.getRawParameterValue ("MELODY_CHANNEL");
    {
        static constexpr const char* roles[] = { "CHORDS", "MELODY", "BASS" };
        for (size_t i = 0; i < 3; ++i)
        {
            const juce::String id (roles[i]);
            soundVolParam[i]  = apvts.getRawParameterValue ("SOUND_" + id + "_VOL");
            soundMuteParam[i] = apvts.getRawParameterValue ("SOUND_" + id + "_MUTE");
            soundSoloParam[i] = apvts.getRawParameterValue ("SOUND_" + id + "_SOLO");
        }
    }
    layerOverRestParam = apvts.getRawParameterValue ("LAYER_OVERREST");
    metroOnParam       = apvts.getRawParameterValue ("METRO_ON");
    metroSoundParam    = apvts.getRawParameterValue ("METRO_SOUND");
    metroVolParam      = apvts.getRawParameterValue ("METRO_VOL");
    metroCountInParam  = apvts.getRawParameterValue ("METRO_COUNTIN");
    drumsOnParam       = apvts.getRawParameterValue ("DRUMS_ON");
    drumPatternParam   = apvts.getRawParameterValue ("DRUM_PATTERN");
    drumKitParam       = apvts.getRawParameterValue ("DRUM_KIT");
    drumSwingParam     = apvts.getRawParameterValue ("DRUM_SWING");
    drumVolParam       = apvts.getRawParameterValue ("DRUM_VOL");
    drumFillParam      = apvts.getRawParameterValue ("DRUM_FILL");
    drumMidiParam      = apvts.getRawParameterValue ("DRUM_MIDI");
    drumHumanParam     = apvts.getRawParameterValue ("DRUM_HUMAN");
    drumDensityParam   = apvts.getRawParameterValue ("DRUM_DENSITY");
    drumFillEveryParam = apvts.getRawParameterValue ("DRUM_FILL_EVERY");

    sequencePlayer.setLoopRange (0.0, 16.0);
}

juce::String HomeChordsAudioProcessor::qualityParamId (int slot)   { return "SLOT" + juce::String (slot) + "_QUALITY"; }
juce::String HomeChordsAudioProcessor::extensionParamId (int slot) { return "SLOT" + juce::String (slot) + "_EXTENSION"; }
juce::String HomeChordsAudioProcessor::colourParamId (int slot)    { return "SLOT" + juce::String (slot) + "_COLOUR"; }

juce::AudioProcessorValueTreeState::ParameterLayout HomeChordsAudioProcessor::createParameters()
{
    using FloatAttributes = juce::AudioParameterFloatAttributes;
    using IntAttributes = juce::AudioParameterIntAttributes;
    using ChoiceAttributes = juce::AudioParameterChoiceAttributes;
    using BoolAttributes = juce::AudioParameterBoolAttributes;

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "KEY", "Key", musictheory::getAllKeyNames(), 0, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "SCALE", "Scale", musictheory::getAllScaleNames(), 0, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        "OCTAVE", "Octave", -2, 2, 0, IntAttributes{}));

    // Where chords sit: the home window starts on this C (C4 by default). The Octave control moves it from there.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "HOME_OCTAVE", "Default octave", juce::StringArray { "C1", "C2", "C3", "C4", "C5", "C6" }, 3, ChoiceAttributes{}));

    // Selected chords let go by themselves after a quiet spell (unless switched off).
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "AUTO_DESEL_OFF", "Never auto-deselect", false, BoolAttributes{}));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "SELECT_DIM", "Dim unselected chords", juce::NormalisableRange<float> (0.0f, 90.0f, 1.0f), 15.0f, FloatAttributes{}.withLabel ("%")));
    params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_DRUMS_MUTE", "Sound Mute: Drums", false, BoolAttributes{}));
    params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_DRUMS_SOLO", "Sound Solo: Drums", false, BoolAttributes{}));
    params.push_back (std::make_unique<juce::AudioParameterInt> (
        "AUTO_DESEL_SECS", "Auto-deselect after", 2, 30, 7, IntAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        "VELOCITY", "Velocity", 1, 127, 100, IntAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "PREVIEW_GAIN", "Preview Volume",
        juce::NormalisableRange<float> (-48.0f, 6.0f, 0.1f), 0.0f,
        FloatAttributes{}.withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "AUTO_INVERSION", "Auto Inversion", true, BoolAttributes{}));

    // The Smooth tab beside the chord cards: whether the chords you PLAY (keys, MIDI, pad clicks) are voiced smoothly.
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "KEYS_SMOOTH", "Smooth Keys", true, BoolAttributes{}));

    // Index maps 1:1 to musictheory::NoteSpelling (0 = Auto).
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "NOTE_SPELLING", "Note Spelling", juce::StringArray { "Auto", "Sharps", "Flats" }, 0, ChoiceAttributes{}));

    // Which computer-keyboard keys trigger the 7 chord slots: 0 = Letters
    // (A S D F G H J), 1 = Numbers (1-7, the number row), 2 = Both.
    // Defaults to Both so nothing that already worked stops working.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "KEYBOARD_MODE", "Keyboard Input", juce::StringArray { "Letters", "Numbers", "Both" }, 2, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "TEMPO", "Tempo", juce::NormalisableRange<float> (20.0f, 300.0f, 0.1f), 120.0f,
        FloatAttributes{}.withLabel ("BPM")));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "TIME_SIG", "Time Signature", timesig::names(), timesig::defaultIndex, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "LOOP_ENABLED", "Loop", true, BoolAttributes{}));

    // Index maps 1:1 to musictheory::VoicingStyle.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "VOICING", "Voicing", juce::StringArray { "Close", "Open", "Wide", "Piano" }, 0, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "HUMANIZE_TIME", "Humanize Timing", juce::NormalisableRange<float> (0.0f, 30.0f, 0.1f), 0.0f,
        FloatAttributes{}.withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "HUMANIZE_VEL", "Humanize Velocity", juce::NormalisableRange<float> (0.0f, 30.0f, 0.1f), 0.0f,
        FloatAttributes{}.withLabel ("%")));

    // Timeline snap grid, in the order the editor's snap box lists them:
    // 1/16, 1/8, 1/4, 1/2 note, one bar.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "SNAP", "Snap", juce::StringArray { "1/16", "1/8", "1/4", "1/2", "Bar" }, 0, ChoiceAttributes{}));

    // Show "what could come next" hints on the chord row.
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "HINTS", "Next-Chord Hints", true, BoolAttributes{}));

    // "Generate progression" checkbox in the timeline corner: shows the Subtle / Mid / Wild buttons.
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "GENERATE_ON", "Generate Progression", false, BoolAttributes{}));

    // Default playback style for new chords (and the whole timeline when nothing is selected) (see
    // applyPlaybackField). The choice lists mirror the tables in
    // Progression/PlaybackSettings.h.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "RHYTHM", "Rhythm",
        juce::StringArray { "Sustained", "Whole", "Half", "Quarter", "Eighth", "Sixteenth", "Strum", "Arpeggio" }, 0, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "BASS_MODE", "Bass", juce::StringArray { "Root", "Third", "Fifth", "Seventh", "Auto" }, 4, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "ARP_DIR", "Arp Direction", juce::StringArray { "Up", "Down", "Up/Down", "Random" }, 0, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "ARP_RATE", "Arp Rate", juce::StringArray { "1/4", "1/8", "1/16", "1/32" }, 2, ChoiceAttributes{}));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "GATE", "Gate", juce::StringArray { "25%", "50%", "80%", "Legato" }, 2, ChoiceAttributes{}));

    // ---- Layer (a generated melody above the chords) ----------------------
    {
        juce::StringArray lengths;
        for (int i = 0; i < layer::numLengths; ++i) lengths.add (layer::lengthName (i));

        params.push_back (std::make_unique<juce::AudioParameterBool> ("LAYER_ON", "Melody", false, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("LAYER_OCT", "Melody Octave", 0, 3, 1, IntAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("LAYER_BUSY", "Melody Busyness", 0, 100, 30, IntAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("LAYER_REPEAT", "Melody Repeat", 0, 100, 60, IntAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("LAYER_LEAP", "Melody Leaps", 0, 100, 20, IntAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LAYER_LEN", "Melody Note Length", lengths, layer::Mixed, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("LAYER_VEL", "Melody Velocity", 1, 127, 80, IntAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LAYER_OVERREST", "Melody Plays Over Rests", true, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LAYER_VARY", "Melody Variation Changes Dials", false, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LAYER_VARYAMT", "Melody Variation Amount", juce::StringArray { "Subtle", "Medium", "Wild" }, 1, ChoiceAttributes{}));
    }

    // ---- Metronome --------------------------------------------------------
    {
        juce::StringArray sounds;
        for (int i = 0; i < drums::numMetroSounds; ++i) sounds.add (drums::metroSoundName (i));

        {
            juce::StringArray sounds;
            for (int i = 0; i < preview::numTimbres; ++i) sounds.add (preview::timbreName (i));
            params.push_back (std::make_unique<juce::AudioParameterChoice> ("SOUND_CHORDS", "Sound: Chords", sounds, 0, ChoiceAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterChoice> ("SOUND_MELODY", "Sound: Melody", sounds, 0, ChoiceAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterChoice> ("SOUND_BASS", "Sound: Bass", sounds, 0, ChoiceAttributes{}));

            for (const char* role : { "CHORDS", "MELODY", "BASS" })
            {
                const juce::String id (role), nice = id.substring (0, 1) + id.substring (1).toLowerCase();
                params.push_back (std::make_unique<juce::AudioParameterFloat> ("SOUND_" + id + "_VOL", "Sound Volume: " + nice,
                                                                               juce::NormalisableRange<float> (-48.0f, 6.0f, 0.1f), 0.0f, FloatAttributes{}.withLabel ("dB")));
                params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_" + id + "_MUTE", "Sound Mute: " + nice, false, BoolAttributes{}));
                params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_" + id + "_SOLO", "Sound Solo: " + nice, false, BoolAttributes{}));
                params.push_back (std::make_unique<juce::AudioParameterChoice> ("SOUND_" + id + "_OCT", "Sound Octave: " + nice,
                                                                                juce::StringArray { "Oct -2", "Oct -1", "Oct 0", "Oct +1", "Oct +2" }, 2, ChoiceAttributes{}));
            }

            params.push_back (std::make_unique<juce::AudioParameterBool> ("PREVIEW_ON", "Preview Sound", true, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterInt> ("MIDI_CHANNEL", "MIDI Output Channel", 1, 16, 1, IntAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("MELODY_MIDI", "Melody on its own MIDI channel", false, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterInt> ("MELODY_CHANNEL", "Melody MIDI Channel", 1, 16, 2, IntAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("TOOLTIPS", "Tooltips", true, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_LEGATO", "Legato", false, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterFloat> ("SOUND_LEGATO_AMT", "Legato Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, FloatAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("SOUND_GLIDE", "Glide", false, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterFloat> ("SOUND_GLIDE_AMT", "Glide Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 40.0f, FloatAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("PRESET_ADAPT", "Presets use their own chord lengths", true, BoolAttributes{}));
            params.push_back (std::make_unique<juce::AudioParameterBool> ("PRESET_KEY_AWARE", "Presets match key and scale", true, BoolAttributes{}));
        }

        params.push_back (std::make_unique<juce::AudioParameterBool> ("METRO_ON", "Metronome", false, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("METRO_SOUND", "Metronome Sound", sounds, 0, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            "METRO_VOL", "Metronome Volume", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, FloatAttributes{}.withLabel ("%")));
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            "METRO_COUNTIN", "Count-in", juce::StringArray { "Off", "1 bar", "2 bars" }, 0, ChoiceAttributes{}));
    }

    // ---- Drum loop (plays alongside the timeline through the preview output) ----
    {
        juce::StringArray patterns, kits;
        for (int i = 0; i < drums::numPatterns; ++i) patterns.add (drums::pattern (i).name);
        for (int i = 0; i < drums::numKits; ++i) kits.add (drums::kitName (i));

        params.push_back (std::make_unique<juce::AudioParameterBool> ("DRUMS_ON", "Drums", false, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("DRUM_PATTERN", "Drum Pattern", patterns, 0, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("DRUM_KIT", "Drum Kit", kits, 0, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            "DRUM_SWING", "Drum Swing", juce::NormalisableRange<float> (0.0f, 60.0f, 1.0f), 0.0f, FloatAttributes{}.withLabel ("%")));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            "DRUM_VOL", "Drum Volume", juce::NormalisableRange<float> (-36.0f, 0.0f, 0.1f), -9.0f, FloatAttributes{}.withLabel ("dB")));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("DRUM_FILL", "Drum Fill", true, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("DRUM_MIDI", "Drums to MIDI Out", false, BoolAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            "DRUM_HUMAN", "Drum Humanize", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 25.0f, FloatAttributes{}.withLabel ("%")));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            "DRUM_DENSITY", "Drum Density", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, FloatAttributes{}.withLabel ("%")));
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            "DRUM_FILL_EVERY", "Drum Fill Every", juce::StringArray { "2 bars", "4 bars", "8 bars" }, 1, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("DRUM_MATCH", "Match Drums To Groove", true, BoolAttributes{}));
    }

    // ---- Groove (what the editor's Groove box applies to the timeline) ----
    {
        juce::StringArray grooves, amounts;
        // The list has room for 64 grooves and "None" always sits at the very end (index 64), so adding grooves later never moves it.
        for (int i = 0; i < groove::grooveCapacity; ++i)
            grooves.add (i < groove::numGrooves ? juce::String (groove::grooveName (i)) : "(reserved " + juce::String (i + 1) + ")");
        grooves.add ("None");
        for (int i = 0; i < groove::numAmounts; ++i) amounts.add (groove::amountName (i));

        grooves.add ("None");   // the last choice (and the default): no groove -- the chords as they are
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("GROOVE_STYLE", "Groove", grooves, groove::noneIndex, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("GROOVE_AMOUNT", "Groove Amount", amounts, 1, ChoiceAttributes{}));   // legacy (old projects); the panel uses GROOVE_MIX now

        // The Groove options panel (all optional extras; defaults = the groove as written).
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("GROOVE_MIX", "Groove Amount %", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, FloatAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("GROOVE_SWING", "Groove Swing", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, FloatAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("GROOVE_HUMAN", "Groove Humanize", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, FloatAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("GROOVE_BASS", "Groove Bass", juce::StringArray { "Groove's own", "Root", "3rd", "5th" }, 0, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("GROOVE_FILL", "Groove Fill", juce::StringArray { "Off", "Every 2 bars", "Every 4 bars", "Every 8 bars" }, 0, ChoiceAttributes{}));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("GROOVE_MATCH", "Groove Match Time Signature", true, BoolAttributes{}));
    }

    // Index 0 = "Diatonic" (no override); indices 1-6 map to
    // ChordQuality::Major..Sus4 (see getSlotQualityOverride/
    // setSlotQualityOverride for the -1 offset that encodes this).
    static const juce::StringArray qualityChoices { "Diatonic", "Major", "Minor", "Diminished", "Augmented", "Sus2", "Sus4" };
    // Index maps 1:1 to the Extension enum (0 = None).
    static const juce::StringArray extensionChoices { "None", "6", "7", "Maj7", "Add9" };

    for (int slot = 0; slot < musictheory::maxDiatonicSlots; ++slot)
    {
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            qualityParamId (slot), "Slot " + juce::String (slot + 1) + " Quality", qualityChoices, 0, ChoiceAttributes{}));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            extensionParamId (slot), "Slot " + juce::String (slot + 1) + " Extension", extensionChoices, 0, ChoiceAttributes{}));

        // 0 = the plain diatonic chord; 1..10 = borrowed/colour chord 1..10 for the key.
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            colourParamId (slot), "Slot " + juce::String (slot + 1) + " Colour Chord",
            juce::StringArray { "Diatonic", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" }, 0, ChoiceAttributes{}));
    }

    return { params.begin(), params.end() };
}

int HomeChordsAudioProcessor::getKeyTonicPitchClass() const noexcept
{
    return static_cast<int> (keyParam->load());
}

musictheory::ScaleType HomeChordsAudioProcessor::getScaleType() const noexcept
{
    const auto index = static_cast<int> (scaleParam->load());
    return static_cast<musictheory::ScaleType> (juce::jlimit (0, musictheory::numScaleTypes - 1, index));
}

double HomeChordsAudioProcessor::getBeatsPerBar() const noexcept
{
    return timesig::info (static_cast<int> (apvts.getRawParameterValue ("TIME_SIG")->load())).beats;
}

musictheory::VoicingStyle HomeChordsAudioProcessor::getVoicingStyle() const noexcept
{
    return static_cast<musictheory::VoicingStyle> (
        juce::jlimit (0, musictheory::numVoicingStyles - 1, static_cast<int> (voicingParam->load())));
}

bool HomeChordsAudioProcessor::shouldSpellWithFlats() const noexcept
{
    const auto spelling = static_cast<musictheory::NoteSpelling> (
        juce::jlimit (0, 2, static_cast<int> (apvts.getRawParameterValue ("NOTE_SPELLING")->load())));

    switch (spelling)
    {
        case musictheory::NoteSpelling::Sharps: return false;
        case musictheory::NoteSpelling::Flats:  return true;
        default:                                return musictheory::prefersFlats (getKeyTonicPitchClass(), getScaleType());
    }
}

std::vector<musictheory::ColorChord> HomeChordsAudioProcessor::getCurrentColorChords() const
{
    const auto spelling = static_cast<musictheory::NoteSpelling> (
        juce::jlimit (0, 2, static_cast<int> (apvts.getRawParameterValue ("NOTE_SPELLING")->load())));

    return musictheory::buildColorChords (getKeyTonicPitchClass(), getScaleType(), spelling);
}

int HomeChordsAudioProcessor::getMelodyMidiChannel() const noexcept
{
    // 0 = the melody shares the chords' channel (the default).
    const int own = juce::jlimit (1, 16, static_cast<int> (melodyChannelParam->load()));
    return melodyMidiParam->load() >= 0.5f && own != juce::jlimit (1, 16, static_cast<int> (midiChannelParam->load())) ? own : 0;
}

midiexport::ExportSettings HomeChordsAudioProcessor::getExportSettings() const
{
    midiexport::ExportSettings settings;
    settings.bpm = static_cast<double> (tempoParam->load());
    settings.beatsPerBar = static_cast<int> (std::ceil (getBeatsPerBar()));
    {
        const auto& ts = timesig::info (static_cast<int> (apvts.getRawParameterValue ("TIME_SIG")->load()));
        settings.timeSigNumerator = ts.numerator;
        settings.timeSigDenominator = ts.denominator;
    }
    settings.rootOctaveOffset = getEffectiveOctave();
    settings.voicing = getVoicingStyle();
    settings.keyTonic = getKeyTonicPitchClass();
    settings.autoInversion = autoInversionParam->load() >= 0.5f;
    settings.humanizeTimingMs = humanizeTimeParam->load();
    settings.humanizeVelocity = humanizeVelParam->load() * 0.01f;
    settings.layer = getLayerSettings();
    settings.midiChannel = juce::jlimit (1, 16, static_cast<int> (midiChannelParam->load()));
    settings.melodyChannel = getMelodyMidiChannel();

    // The drum loop goes into the file as its own track when the drums are on.
    {
        auto& rs = settings.drumSettings;
        settings.exportDrums = drumsOnParam->load() >= 0.5f;
        rs.pattern = static_cast<int> (drumPatternParam->load());
        rs.kit = static_cast<int> (drumKitParam->load());
        rs.swing = drumSwingParam->load() * 0.01f;
        rs.fill = drumFillParam->load() >= 0.5f;
        rs.humanize = drumHumanParam->load() * 0.01f;
        rs.density = drumDensityParam->load() * 0.01f;
        rs.fillEvery = 2 << juce::jlimit (0, 2, static_cast<int> (drumFillEveryParam->load()));
        rs.beatsPerBar = getBeatsPerBar();
    }
    return settings;
}

std::vector<musictheory::ChordDefinition> HomeChordsAudioProcessor::getCurrentDiatonicChords() const
{
    // Spelling is purely a display concern (the audio thread deals in
    // pitch classes, never note names), so it only needs to be read here
    // on the message-thread path -- an override's chord name inherits the
    // already-spelled rootName from the diatonic definition it's built on.
    const auto spelling = static_cast<musictheory::NoteSpelling> (
        juce::jlimit (0, 2, static_cast<int> (apvts.getRawParameterValue ("NOTE_SPELLING")->load())));

    auto chords = musictheory::buildDiatonicChords (getKeyTonicPitchClass(), getScaleType(), spelling);
    const auto colourChords = musictheory::buildColorChords (getKeyTonicPitchClass(), getScaleType(), spelling);

    for (int slot = 0; slot < static_cast<int> (chords.size()); ++slot)
    {
        auto& chord = chords[static_cast<size_t> (slot)];

        musictheory::SlotOverride slotOverride;
        slotOverride.qualityOverride = getSlotQualityOverride (slot);
        slotOverride.extension = getSlotExtensionOverride (slot);

        const int colour = getSlotColourIndex (slot);

        if (colour < 0 || colour >= static_cast<int> (colourChords.size()))
        {
            chord = musictheory::applyOverride (chord, slotOverride);
            continue;
        }

        // A borrowed chord replaces the diatonic one on this card.
        const auto& borrowed = colourChords[static_cast<size_t> (colour)];
        chord.rootPitchClass = borrowed.rootPitchClass;
        chord.rootName = borrowed.rootName;
        chord.quality = borrowed.quality;
        chord.romanNumeral = borrowed.label;
        chord.chordName = borrowed.chordName;
        chord.shape = borrowed.shape;

        if (slotOverride.isActive())
        {
            const auto quality = slotOverride.qualityOverride >= 0
                                     ? static_cast<musictheory::ChordQuality> (slotOverride.qualityOverride)
                                     : borrowed.quality;

            chord.quality = quality;
            chord.shape = musictheory::buildOverriddenShape (borrowed.rootPitchClass, quality, slotOverride.extension);
            chord.chordName = borrowed.rootName + musictheory::chordQualitySuffix (quality)
                                                + musictheory::extensionSuffix (slotOverride.extension);
            chord.romanNumeral = borrowed.label + musictheory::extensionSuffix (slotOverride.extension);
        }
    }

    return chords;
}

musictheory::RtChordShape HomeChordsAudioProcessor::effectiveShape (int slot, const musictheory::RtChordShape& diatonicShape,
                                                                     int tonicPitchClass, musictheory::ScaleType scale) const noexcept
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return diatonicShape;

    auto base = diatonicShape;

    const int colour = static_cast<int> (colourOverrideParams[static_cast<size_t> (slot)]->load()) - 1;
    if (colour >= 0 && colour < musictheory::numColorChords (scale))
        base = musictheory::colorChordShape (colour, tonicPitchClass, scale);

    musictheory::SlotOverride slotOverride;
    slotOverride.qualityOverride = static_cast<int> (qualityOverrideParams[static_cast<size_t> (slot)]->load()) - 1;
    slotOverride.extension = static_cast<musictheory::Extension> (
        static_cast<int> (extensionOverrideParams[static_cast<size_t> (slot)]->load()));

    return musictheory::applyOverride (base, slotOverride);
}

int HomeChordsAudioProcessor::getSlotQualityOverride (int slot) const noexcept
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return -1;

    return static_cast<int> (qualityOverrideParams[static_cast<size_t> (slot)]->load()) - 1;
}

musictheory::Extension HomeChordsAudioProcessor::getSlotExtensionOverride (int slot) const noexcept
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return musictheory::Extension::None;

    return static_cast<musictheory::Extension> (static_cast<int> (extensionOverrideParams[static_cast<size_t> (slot)]->load()));
}

void HomeChordsAudioProcessor::setSlotQualityOverride (int slot, int qualityOrMinus1)
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return;

    const int clampedQuality = juce::jlimit (-1, 5, qualityOrMinus1);

    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (qualityParamId (slot))))
        *param = clampedQuality + 1;
}

void HomeChordsAudioProcessor::setSlotExtensionOverride (int slot, musictheory::Extension extension)
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return;

    const int index = juce::jlimit (0, musictheory::numExtensions - 1, static_cast<int> (extension));

    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (extensionParamId (slot))))
        *param = index;
}

int HomeChordsAudioProcessor::getSlotColourIndex (int slot) const noexcept
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return -1;

    const int index = static_cast<int> (colourOverrideParams[static_cast<size_t> (slot)]->load()) - 1;
    return index < musictheory::numColorChords (getScaleType()) ? index : -1;   // a stale index from another scale reads as "none"
}

void HomeChordsAudioProcessor::setSlotColourIndex (int slot, int indexOrMinus1)
{
    if (slot < 0 || slot >= musictheory::maxDiatonicSlots)
        return;

    const int clamped = juce::jlimit (-1, 9, indexOrMinus1);

    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (colourParamId (slot))))
        *param = clamped + 1;
}

void HomeChordsAudioProcessor::clearSlotOverride (int slot)
{
    setSlotQualityOverride (slot, -1);
    setSlotExtensionOverride (slot, musictheory::Extension::None);
    setSlotColourIndex (slot, -1);
}

bool HomeChordsAudioProcessor::makeEventFromSlot (int slot, progression::ChordEvent& out) const
{
    const auto chords = getCurrentDiatonicChords();

    if (slot < 0 || slot >= static_cast<int> (chords.size()))
        return false;

    const auto& chord = chords[static_cast<size_t> (slot)];
    const int colour = getSlotColourIndex (slot);

    // The extension a card actually plays: its own override if set, else the
    // borrowed chord's own (e.g. the 7th in V/V), else none.
    auto extension = getSlotExtensionOverride (slot);

    if (extension == musictheory::Extension::None && colour >= 0 && getSlotQualityOverride (slot) < 0)
    {
        const auto palette = getCurrentColorChords();
        if (colour < static_cast<int> (palette.size()))
            extension = palette[static_cast<size_t> (colour)].extension;
    }

    progression::ChordEvent event;
    event.scaleDegree = colour >= 0 ? -1 : chord.scaleDegree;   // a borrowed chord isn't a diatonic degree; hints skip it
    event.rootPitchClass = chord.rootPitchClass;
    event.quality = chord.quality;
    event.extension = extension;
    event.velocity = static_cast<int> (velocityParam->load());
    event.startBeats = 0.0;
    event.lengthBeats = getBeatsPerBar();
    getPlaybackSettings().applyTo (event);

    // With the Smooth tab off the chords you play are root position, so a chord you drag onto the timeline or record keeps that sound
    // (its bass is set to Root: the footer Smooth voicing button turns amber, as for any chord set by hand).
    if (keysSmoothParam->load() < 0.5f)
        event.bassMode = progression::BassMode::Root;

    out = event;
    return true;
}

void HomeChordsAudioProcessor::addChordFromSlotToTimeline (int slot)
{
    progression::ChordEvent event;

    if (! makeEventFromSlot (slot, event))
        return;

    event.startBeats = progression.getTotalLengthBeats();

    undoManager.beginNewTransaction ("Add chord");
    undoManager.perform (new progression::AddChordAction (progression, event));
    fitLoopToProgression();
}

progression::PlaybackSettings HomeChordsAudioProcessor::getPlaybackSettings() const
{
    const auto value = [this] (const char* id) { return static_cast<int> (apvts.getRawParameterValue (id)->load()); };

    // New chords always start with the bass left to Smooth voicing (Auto): the bass note is only ever set per chord.
    return progression::PlaybackSettings::fromChoices (value ("RHYTHM"), progression::choiceFromBass (progression::BassMode::InversionBass),
                                                       value ("ARP_DIR"), value ("ARP_RATE"), value ("GATE"));
}

bool HomeChordsAudioProcessor::restoreMixedRhythm (const std::vector<juce::Uuid>& scope)
{
    std::vector<progression::ChordEvent> changed;

    for (int i = 0; i < progression.size(); ++i)
    {
        auto event = progression.getEvent (i);

        if (! scope.empty() && ! progression::layout::containsId (scope, event.id))
            continue;

        for (const auto& b : mixedBackup)
            if (b.id == event.id)
            {
                if (event.rhythm != b.rhythm || event.arpMode != b.arpMode || event.arpRateBeats != b.arpRateBeats || event.arpGate != b.arpGate)
                {
                    event.rhythm = b.rhythm;
                    event.arpMode = b.arpMode;
                    event.arpRateBeats = b.arpRateBeats;
                    event.arpGate = b.arpGate;
                    changed.push_back (event);
                }
                break;
            }
    }

    if (changed.empty())
        return false;

    undoManager.beginNewTransaction ("Restore mixed rhythm");

    for (const auto& event : changed)
        undoManager.perform (new progression::UpdateChordAction (progression, event.id, event));

    return true;
}

void HomeChordsAudioProcessor::applyPlaybackField (progression::PlaybackField field, int choice, const std::vector<juce::Uuid>& scope)
{
    // With nothing selected the change is global: it also becomes the default
    // for chords added later. With a selection it touches only those chords.
    if (scope.empty())
    {
        static constexpr const char* ids[] = { "RHYTHM", "BASS_MODE", "ARP_DIR", "ARP_RATE", "GATE" };

        if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ids[static_cast<int> (field)])))
            *param = choice;
    }

    if (field == progression::PlaybackField::Rhythm)
    {
        // Chords with different rhythms are about to get one: remember theirs, so "Mixed" can bring them back.
        std::vector<MixedBackup> backup;
        bool differ = false;

        for (int i = 0; i < progression.size(); ++i)
        {
            const auto& e = progression.getEvent (i);

            if (! scope.empty() && ! progression::layout::containsId (scope, e.id))
                continue;

            if (! backup.empty() && e.rhythm != backup.front().rhythm)
                differ = true;

            backup.push_back ({ e.id, e.rhythm, e.arpMode, e.arpRateBeats, e.arpGate });
        }

        if (differ)
            mixedBackup = std::move (backup);
    }

    std::vector<progression::ChordEvent> changed;

    // Picking a bass note by hand takes a chord away from Smooth voicing; it keeps the octave Smooth had chosen.
    std::vector<progression::VoicePlanHolder> plan;
    if (field == progression::PlaybackField::Bass && choice != progression::choiceFromBass (progression::BassMode::InversionBass))
        plan = getSmoothPlan();

    for (int i = 0; i < progression.size(); ++i)
    {
        auto event = progression.getEvent (i);

        if (! scope.empty() && ! progression::layout::containsId (scope, event.id))
            continue;

        if (progression::fieldChoice (event, field) == choice && event.voicingSet)
            continue;

        if (! plan.empty() && ! event.isVoicingModified() && static_cast<size_t> (i) < plan.size())
            event.octaveOffset = juce::jlimit (-3, 3, event.octaveOffset + plan[static_cast<size_t> (i)].octaveShift);

        const auto before = event;
        progression::applyField (event, field, choice);

        if (event.bassMode != before.bassMode || event.octaveOffset != before.octaveOffset || event.voicingSet != before.voicingSet
            || event.rhythm != before.rhythm || event.arpMode != before.arpMode || event.arpRateBeats != before.arpRateBeats
            || event.arpGate != before.arpGate)
            changed.push_back (event);
    }

    if (changed.empty())
        return;

    undoManager.beginNewTransaction (scope.empty() ? "Change playback style" : "Change playback style (selection)");

    for (const auto& event : changed)
        undoManager.perform (new progression::UpdateChordAction (progression, event.id, event));
}

void HomeChordsAudioProcessor::applyVoiceField (progression::VoiceField field, double value, const std::vector<juce::Uuid>& scope)
{
    std::vector<progression::ChordEvent> changed;

    // Setting the octave by hand takes a chord away from Smooth voicing; it keeps the bass note Smooth had chosen.
    std::vector<progression::VoicePlanHolder> plan;
    if (field == progression::VoiceField::Octave)
        plan = getSmoothPlan();

    for (int i = 0; i < progression.size(); ++i)
    {
        auto event = progression.getEvent (i);

        if (! progression::layout::containsId (scope, event.id))
            continue;

        const auto before = event;

        if (field == progression::VoiceField::Octave && ! event.isVoicingModified() && static_cast<size_t> (i) < plan.size())
            event.bassMode = progression::bassFromChoice (plan[static_cast<size_t> (i)].inversion);

        progression::applyVoiceField (event, field, value);

        if (field == progression::VoiceField::Octave && event.octaveOffset != before.octaveOffset)
            event.voicingSet = true;

        if (event.octaveOffset != before.octaveOffset || event.bassMode != before.bassMode || event.voicingSet != before.voicingSet || event.spread != before.spread || event.velocity != before.velocity
            || event.humanTimeMs != before.humanTimeMs || event.humanVel != before.humanVel)
            changed.push_back (event);
    }

    if (changed.empty())
        return;

    // Dragging a dial makes many tiny changes: keep them in one undo step.
    static const char* names[] = { "Octave", "Spread", "Velocity", "Humanize time", "Humanize velocity" };
    const auto name = juce::String ("Change ") + names[static_cast<int> (field)] + " (selection)";

    if (lastVoiceUndoName != name || juce::Time::getMillisecondCounter() - lastVoiceUndoMs > 700)
        undoManager.beginNewTransaction (name);

    lastVoiceUndoName = name;
    lastVoiceUndoMs = juce::Time::getMillisecondCounter();

    for (const auto& event : changed)
        undoManager.perform (new progression::UpdateChordAction (progression, event.id, event));
}

std::vector<progression::VoicePlanHolder> HomeChordsAudioProcessor::getSmoothPlan() const
{
    std::vector<timeline::SequencePlayer::VoicePlan> plan;
    sequencePlayer.voiceForDisplay (progression.getEvents(), getEffectiveOctave(), &plan);

    std::vector<progression::VoicePlanHolder> out;
    for (const auto& p : plan)
        out.push_back ({ p.inversion, p.octaveShift, p.smoothed });
    return out;
}

bool HomeChordsAudioProcessor::hasModifiedVoicing() const
{
    for (int i = 0; i < progression.size(); ++i)
    {
        const auto event = progression.getEvent (i);
        if (! event.rest && event.isVoicingModified())
            return true;
    }

    return false;
}

void HomeChordsAudioProcessor::resmoothAll()
{
    std::vector<progression::ChordEvent> changed;

    for (int i = 0; i < progression.size(); ++i)
    {
        auto event = progression.getEvent (i);

        if (! event.isVoicingModified())
            continue;

        event.voicingSet = false;
        event.bassMode = progression::BassMode::InversionBass;
        event.octaveOffset = 0;
        changed.push_back (event);
    }

    if (changed.empty())
        return;

    undoManager.beginNewTransaction ("Re-smooth voicing");

    for (const auto& event : changed)
        undoManager.perform (new progression::UpdateChordAction (progression, event.id, event));
}

void HomeChordsAudioProcessor::detectHostTempoOnce() noexcept
{
    if (tempoDetected.load (std::memory_order_relaxed))
        return;

    if (auto* hostPlayHead = getPlayHead())
        if (const auto position = hostPlayHead->getPosition())
            if (const auto bpm = position->getBpm())
            {
                tempoDetected.store (true, std::memory_order_relaxed);

                if (*bpm >= 20.0 && *bpm <= 300.0)
                {
                    detectedTempo.store (static_cast<float> (*bpm), std::memory_order_relaxed);
                    triggerAsyncUpdate();   // the parameter is set on the message thread
                }
            }
}

layer::Settings HomeChordsAudioProcessor::getLayerSettings() const
{
    layer::Settings s;
    s.on = layerOnParam->load() >= 0.5f;
    s.octave = static_cast<int> (layerOctParam->load());
    s.busy = static_cast<int> (layerBusyParam->load());
    s.repeat = static_cast<int> (layerRepeatParam->load());
    s.leaps = static_cast<int> (layerLeapParam->load());
    s.length = static_cast<int> (layerLenParam->load());
    s.velocity = static_cast<int> (layerVelParam->load());
    s.seed = layerSeed.load (std::memory_order_relaxed);
    s.overRests = layerOverRestParam->load() >= 0.5f;

    // The key and the time signature: the melody stays in the scale and phrases follow the bar.
    std::array<int, 8> intervals {};
    const int count = musictheory::getScaleIntervals (getScaleType(), intervals);
    const int tonic = getKeyTonicPitchClass();
    s.scaleMask = 0;
    for (int i = 0; i < count; ++i)
        s.scaleMask |= 1 << (((tonic + intervals[static_cast<size_t> (i)]) % 12 + 12) % 12);
    s.beatsPerBar = getBeatsPerBar();
    s.pulse = timesig::info (juce::jlimit (0, timesig::count - 1, static_cast<int> (apvts.getRawParameterValue ("TIME_SIG")->load()))).clickBeats;
    return s;
}

// Everything the layer's notes depend on (other than the chords themselves), folded into one number so the
// audio thread can notice a change cheaply.
juce::uint32 HomeChordsAudioProcessor::computeLayerKey() const noexcept
{
    juce::uint32 h = 2166136261u;
    const auto mix = [&h] (int v) { h = (h ^ static_cast<juce::uint32> (v)) * 16777619u; };
    mix (layerOnParam->load() >= 0.5f ? 1 : 0);
    mix (static_cast<int> (layerBusyParam->load()));
    mix (static_cast<int> (layerRepeatParam->load()));
    mix (static_cast<int> (layerLeapParam->load()));
    mix (static_cast<int> (layerLenParam->load()));
    mix (static_cast<int> (layerOctParam->load()));
    mix (layerOverRestParam->load() >= 0.5f ? 1 : 0);
    mix (getKeyTonicPitchClass());
    mix (static_cast<int> (getScaleType()));
    mix (static_cast<int> (getBeatsPerBar() * 100.0));
    mix (static_cast<int> (apvts.getRawParameterValue ("TIME_SIG")->load()));
    mix (static_cast<int> (layerVelParam->load()));
    mix (layerSeed.load (std::memory_order_relaxed));
    mix (getEffectiveOctave());
    mix (static_cast<int> (voicingParam->load()));
    mix (static_cast<int> (autoInversionParam->load()));
    return h;
}

void HomeChordsAudioProcessor::layerResetToDefaults()
{
    for (const char* id : { "LAYER_OCT", "LAYER_BUSY", "LAYER_REPEAT", "LAYER_LEAP", "LAYER_LEN", "LAYER_VEL",
                            "LAYER_OVERREST", "LAYER_VARY", "LAYER_VARYAMT" })
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->getDefaultValue());

    rebuildLayer();
}

void HomeChordsAudioProcessor::layerNewVariation()
{
    // Optionally the dials move too (by Subtle / Medium / Wild), so a variation can be busier, calmer, more repeated...
    if (apvts.getRawParameterValue ("LAYER_VARY")->load() >= 0.5f)
    {
        static constexpr int reach[] = { 10, 25, 45 };
        const int amount = reach[juce::jlimit (0, 2, static_cast<int> (apvts.getRawParameterValue ("LAYER_VARYAMT")->load()))];
        auto& random = juce::Random::getSystemRandom();

        for (const char* id : { "LAYER_BUSY", "LAYER_REPEAT", "LAYER_LEAP" })
            if (auto* p = dynamic_cast<juce::AudioParameterInt*> (apvts.getParameter (id)))
            {
                const int next = juce::jlimit (p->getRange().getStart(), p->getRange().getEnd(),
                                               p->get() + random.nextInt (juce::Range<int> (-amount, amount + 1)));
                p->beginChangeGesture();
                *p = next;
                p->endChangeGesture();
            }
    }

    layerSeed.store (layerSeed.load (std::memory_order_relaxed) % 100000 + 1, std::memory_order_relaxed);
    rebuildLayer();
}

void HomeChordsAudioProcessor::layerStepVariation (int direction)
{
    const int seed = layerSeed.load (std::memory_order_relaxed);
    layerSeed.store ((seed - 1 + (direction < 0 ? -1 : 1) + 100000) % 100000 + 1, std::memory_order_relaxed);
    rebuildLayer();
}

void HomeChordsAudioProcessor::rebuildLayer()
{
    const auto settings = getLayerSettings();
    sequencePlayer.setLayerOn (settings.on);
    layerBuiltRevision.store (progression.getRevision(), std::memory_order_relaxed);
    layerKey.store (computeLayerKey(), std::memory_order_relaxed);

    const auto events = progression.getEvents();
    const auto voiced = sequencePlayer.voiceForDisplay (events, getEffectiveOctave());
    sequencePlayer.setLayerNotes (layer::generate (events, voiced, settings));
}

void HomeChordsAudioProcessor::parameterChanged (const juce::String&, float)
{
    sequencePlayer.setKeyTonic (getKeyTonicPitchClass());
    keyScaleDirty.store (true, std::memory_order_relaxed);
    triggerAsyncUpdate();
}

void HomeChordsAudioProcessor::retuneTimelineToKeyScale()
{
    const int key = static_cast<int> (keyParam->load());
    const int scale = static_cast<int> (scaleParam->load());

    if (key == retunedKey && scale == retunedScale)
        return;

    const auto events = progression.getEvents();
    const auto moved = progression::retuneEvents (events, retunedKey, static_cast<musictheory::ScaleType> (retunedScale),
                                                  key, static_cast<musictheory::ScaleType> (scale));
    retunedKey = key;
    retunedScale = scale;

    bool any = false;
    for (size_t i = 0; i < events.size(); ++i)
        any = any || moved[i].rootPitchClass != events[i].rootPitchClass || moved[i].quality != events[i].quality
                  || moved[i].scaleDegree != events[i].scaleDegree;

    if (! any)
        return;

    undoManager.beginNewTransaction ("Change key / scale");

    for (const auto& event : moved)
        undoManager.perform (new progression::UpdateChordAction (progression, event.id, event));
}

void HomeChordsAudioProcessor::handleAsyncUpdate()
{
    if (keyScaleDirty.exchange (false, std::memory_order_relaxed))
        retuneTimelineToKeyScale();

    if (layerDirty.exchange (false, std::memory_order_relaxed))
        rebuildLayer();

    const float bpm = detectedTempo.exchange (0.0f, std::memory_order_relaxed);

    if (bpm > 0.0f)
        if (auto* parameter = apvts.getParameter ("TEMPO"))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (std::round (bpm * 10.0f) / 10.0f));
}

// The chords that belong to the user: when a groove is on, the chords as they were before it (so a copy is made
// from the plain chords, never from slices), otherwise what is on the timeline. Never the generated copy.
std::vector<progression::ChordEvent> HomeChordsAudioProcessor::plainChords() const
{
    std::vector<progression::ChordEvent> base;
    const bool grooved = isGrooveApplied() && lastGrooveIndex >= 0 && lastGrooveIndex < groove::numGrooves;

    if (grooved)
    {
        for (const auto& e : grooveSource)
            if (! e.generated)
                base.push_back (e);
    }
    else
    {
        for (const auto& e : progression.getEvents())
            if (! e.generated)
                base.push_back (e);
    }

    return base;
}

groove::Options HomeChordsAudioProcessor::grooveOptions() const
{
    const auto value = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    groove::Options options;
    options.amount = value ("GROOVE_MIX");
    options.swing = value ("GROOVE_SWING");
    options.humanize = value ("GROOVE_HUMAN");
    options.bass = static_cast<int> (value ("GROOVE_BASS"));
    options.fillBars = std::array<int, 4> { 0, 2, 4, 8 }[static_cast<size_t> (juce::jlimit (0, 3, static_cast<int> (value ("GROOVE_FILL"))))];
    options.beatsPerBar = getBeatsPerBar();
    options.matchTimeSig = value ("GROOVE_MATCH") >= 0.5f;
    return options;
}

// Lays the chords out as: your chords, then `copy` (timed like your chords, moved to start after the last one).
// A groove that is on stays on: the plain chords and the copy are grooved together, so None still gives back
// exactly your chords (and the copy, plain).
void HomeChordsAudioProcessor::rebuildWithCopy (std::vector<progression::ChordEvent> copy, const juce::String& undoName, bool joinUndo)
{
    const bool grooved = isGrooveApplied() && lastGrooveIndex >= 0 && lastGrooveIndex < groove::numGrooves;
    auto source = plainChords();

    if (source.empty())
        return;

    double begin = source.front().startBeats, end = 0.0;
    for (const auto& e : source)
    {
        begin = juce::jmin (begin, e.startBeats);
        end = juce::jmax (end, e.endBeats());
    }

    const double shift = end - begin;
    for (auto& e : copy)
    {
        e.startBeats += shift;
        e.generated = true;
        source.push_back (e);
    }

    if (! joinUndo)
        undoManager.beginNewTransaction (undoName);

    if (! grooved)
    {
        undoManager.perform (new progression::SetEventsAction (progression, std::move (source)));
    }
    else
    {
        bool coversAll = grooveScope.empty();
        if (! coversAll)
        {
            coversAll = true;
            for (const auto& e : grooveSource)
                coversAll = coversAll && progression::layout::containsId (grooveScope, e.id);
        }

        std::vector<juce::Uuid> scope;
        if (coversAll)
        {
            if (! grooveScope.empty())
                for (const auto& e : source)
                    scope.push_back (e.id);
        }
        else
        {
            scope = grooveScope;
        }

        auto result = groove::apply (source, lastGrooveIndex, grooveOptions(), lastGrooveSeed, scope);
        grooveSource = source;
        grooveScope = scope;
        undoManager.perform (new progression::SetEventsAction (progression, std::move (result)));
        grooveResultRevision = progression.getRevision();
        grooveResultShape = currentShape();
    }

    fitLoopToProgression();
}

bool HomeChordsAudioProcessor::generateProgression (int amount, bool joinUndo)
{
    const auto base = plainChords();

    bool anyChord = false;
    for (const auto& e : base)
        anyChord = anyChord || ! e.rest;

    if (! anyChord)
        return false;

    auto copy = progression::varyProgression (base, static_cast<int> (keyParam->load()), static_cast<musictheory::ScaleType> (static_cast<int> (scaleParam->load())),
                                              static_cast<progression::VariationAmount> (juce::jlimit (0, 2, amount)),
                                              static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt()));

    lastGenAmount = juce::jlimit (0, 2, amount);
    hiddenCopy.clear();
    hiddenRegenerate = false;
    rebuildWithCopy (std::move (copy), "Generate progression", joinUndo);
    return true;
}

bool HomeChordsAudioProcessor::hasGenerated() const
{
    for (const auto& e : progression.getEvents())
        if (e.generated)
            return true;
    return false;
}

// Unticking the box: the copy leaves the timeline but is kept, so ticking brings the same one back.
bool HomeChordsAudioProcessor::hideGenerated()
{
    if (! hasGenerated())
        return false;

    const bool grooved = isGrooveApplied() && lastGrooveIndex >= 0 && lastGrooveIndex < groove::numGrooves;
    const auto base = plainChords();
    double begin = base.empty() ? 0.0 : base.front().startBeats, end = 0.0;
    for (const auto& e : base)
    {
        begin = juce::jmin (begin, e.startBeats);
        end = juce::jmax (end, e.endBeats());
    }

    hiddenCopy.clear();
    for (const auto& e : (grooved ? grooveSource : progression.getEvents()))
        if (e.generated)
        {
            auto kept = e;
            kept.startBeats -= (end - begin);
            hiddenCopy.push_back (kept);
        }

    hiddenRegenerate = false;
    rebuildWithCopy ({}, "Hide generated progression", false);
    return true;
}

// Ticking the box: the hidden copy comes back (or, if the chords were replaced meanwhile, a fresh one is made).
bool HomeChordsAudioProcessor::showGenerated()
{
    if (hasGenerated())
        return false;

    if (! hiddenCopy.empty())
    {
        auto copy = std::move (hiddenCopy);
        hiddenCopy.clear();
        rebuildWithCopy (std::move (copy), "Show generated progression", false);
        return true;
    }

    if (hiddenRegenerate && lastGenAmount >= 0)
    {
        hiddenRegenerate = false;
        return generateProgression (lastGenAmount);
    }

    return false;
}

// The chords were replaced (a preset, the dice): a copy that was showing is made again from the new chords, in the same
// amount; one that was hidden is dropped and will be made fresh when the box is ticked.
void HomeChordsAudioProcessor::afterTimelineReplaced (bool hadCopy)
{
    if (hadCopy && lastGenAmount >= 0)
    {
        generateProgression (lastGenAmount, true);
    }
    else if (! hiddenCopy.empty())
    {
        hiddenCopy.clear();
        hiddenRegenerate = true;
    }
}

// The user edited the copy by hand: it is now ordinary chords (the memories forget the label too).
// The timeline was cleared: the groove goes back to None (nothing to remember or restore any more).
void HomeChordsAudioProcessor::forgetGroove()
{
    grooveSource.clear();
    grooveScope.clear();
    grooveResultShape.clear();
    lastGrooveIndex = -1;
    grooveResultRevision = progression.getRevision();
}

void HomeChordsAudioProcessor::adoptGenerated()
{
    for (auto& e : grooveSource)
        e.generated = false;

    hiddenCopy.clear();
    hiddenRegenerate = false;
}

void HomeChordsAudioProcessor::resetToFactory()
{
    if (isRecording())
        stopRecording();

    setSequencePlaying (false);

    // The timeline and everything that remembers it.
    progression.clear();
    undoManager.clearUndoHistory();
    grooveSource.clear();
    grooveScope.clear();
    grooveResultShape.clear();
    grooveResultRevision = progression.getRevision();
    mixedBackup.clear();
    hiddenCopy.clear();
    hiddenRegenerate = false;
    lastGenAmount = -1;
    lastGrooveIndex = -1;
    lastVoiceUndoName.clear();
    lastVoiceUndoMs = 0;
    recordedEvents.clear();
    recordTransactionOpen = false;
    recordHoldSlot = -1;
    recordCursor = 0.0;
    startMarkerBeats.store (-1.0, std::memory_order_relaxed);
    layerSeed.store (1, std::memory_order_relaxed);

    // Every parameter. Two passes: a few listeners (time signature -> drum pattern, groove -> drums) may
    // nudge another parameter while the first pass runs, so the second pass puts those back too.
    for (int pass = 0; pass < 2; ++pass)
        for (auto* parameter : getParameters())
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                if (std::abs (p->getValue() - p->getDefaultValue()) > 1.0e-6f)
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->getDefaultValue());
                    p->endChangeGesture();
                }

    // The (empty) timeline already belongs to the default key and scale: nothing to re-map.
    retunedKey = static_cast<int> (keyParam->load());
    retunedScale = static_cast<int> (scaleParam->load());

    fitLoopToProgression();
    sequencerSeekRequestBeats.store (0.0, std::memory_order_relaxed);
    sequencePlayer.setPositionBeats (0.0);
    rebuildLayer();
}

void HomeChordsAudioProcessor::replaceTimeline (const progression::ProgressionModel& model, const juce::String& undoName)
{
    const auto settings = getPlaybackSettings();

    auto events = model.getEvents();
    progression::layout::pack (events);

    for (auto& event : events)
    {
        event.velocity = static_cast<int> (velocityParam->load());
        settings.applyTo (event);
    }

    undoManager.beginNewTransaction (undoName);
    undoManager.perform (new progression::SetEventsAction (progression, std::move (events)));
    fitLoopToProgression();
}

void HomeChordsAudioProcessor::fitLoopToProgression()
{
    // The loop always spans exactly the chords: it follows every add, delete,
    // reorder and resize, so there is never anything to drag by hand.
    const double end = progression.getTotalLengthBeats();
    const double wanted = end > 0.0 ? end : getBeatsPerBar() * 4.0;

    if (sequencePlayer.getLoopStartBeats() != 0.0 || sequencePlayer.getLoopEndBeats() != wanted)
        sequencePlayer.setLoopRange (0.0, wanted);
}

void HomeChordsAudioProcessor::setSequencePlaying (bool shouldPlay)
{
    if (shouldPlay)
    {
        const bool wantsCountIn = metroOnParam->load() >= 0.5f
                                  && metroCountInParam->load() >= 0.5f && ! sequencePlayer.isPlaying() && ! isCountingIn();

        if (wantsCountIn)
        {
            // The clicks come first; the audio thread starts the sequencer when they are done.
            countInActive.store (true, std::memory_order_relaxed);
            countInRequestBeats.store (static_cast<double> (static_cast<int> (metroCountInParam->load())) * getBeatsPerBar(),
                                       std::memory_order_relaxed);
            return;
        }

        sequencePlayer.setPlaying (true);
        return;
    }

    sequencePlayer.setPlaying (false);
    countInActive.store (false, std::memory_order_relaxed);
    countInRequestBeats.store (0.0, std::memory_order_relaxed);
    sequencerReleaseRequested.store (true, std::memory_order_relaxed);

    // Stopping returns to the start marker; with no marker, to the beginning of the timeline. The next Play starts from there.
    const double marker = startMarkerBeats.load (std::memory_order_relaxed);
    const double home = marker >= 0.0 ? marker : sequencePlayer.getLoopStartBeats();
    sequencerSeekRequestBeats.store (home, std::memory_order_relaxed);
    sequencePlayer.setPositionBeats (home);
}

void HomeChordsAudioProcessor::setStartMarker (double beats)
{
    beats = juce::jmax (0.0, beats);
    startMarkerBeats.store (beats, std::memory_order_relaxed);
    seekSequencer (beats);
}

void HomeChordsAudioProcessor::playFromStart()
{
    startMarkerBeats.store (-1.0, std::memory_order_relaxed);
    seekSequencer (sequencePlayer.getLoopStartBeats());
    setSequencePlaying (true);
}

std::vector<HomeChordsAudioProcessor::GrooveShape> HomeChordsAudioProcessor::currentShape() const
{
    std::vector<GrooveShape> shape;
    shape.reserve (static_cast<size_t> (progression.size()));

    for (int i = 0; i < progression.size(); ++i)
    {
        const auto& e = progression.getEvent (i);
        shape.push_back ({ e.id, e.startBeats, e.lengthBeats });
    }

    return shape;
}

bool HomeChordsAudioProcessor::grooveShapeMatches() const
{
    if (progression.size() != static_cast<int> (grooveResultShape.size()))
        return false;

    for (int i = 0; i < progression.size(); ++i)
    {
        const auto& e = progression.getEvent (i);
        const auto& s = grooveResultShape[static_cast<size_t> (i)];

        if (e.id != s.id || e.startBeats != s.start || e.lengthBeats != s.length)
            return false;
    }

    return true;
}

bool HomeChordsAudioProcessor::applyGroove (int grooveIndex, juce::uint32 seed, const std::vector<juce::Uuid>& scope)
{
    if (progression.isEmpty())
        return false;

    if (grooveIndex >= groove::numGrooves)
    {
        // "None": take the groove off again -- back to the chords as they were before it, if the timeline
        // is still the untouched groove result (an edited timeline is left alone).
        if (grooveSource.empty() || ! grooveShapeMatches())
            return false;

        auto original = grooveSource;

        // None means plain chords: sustained, whatever rhythm was clicked in while the groove was on.
        for (auto& e : original)
            e.rhythm = progression::RhythmPattern::Sustained;

        if (auto* rhythmParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("RHYTHM")))
            *rhythmParam = static_cast<int> (progression::RhythmPattern::Sustained);

        undoManager.perform (new progression::SetEventsAction (progression, std::move (original)));
        fitLoopToProgression();
        grooveSource.clear();
        grooveResultShape.clear();
        lastGrooveIndex = -1;
        grooveResultRevision = progression.getRevision();
        return true;
    }

    const auto sameScope = [&]
    {
        if (scope.size() != grooveScope.size())
            return false;
        for (const auto& id : scope)
            if (! progression::layout::containsId (grooveScope, id))
                return false;
        return true;
    };

    // Re-applying to an untouched grooved timeline (another groove / amount / variation) starts
    // from the chords as they were before, and stays in the same undo step, so one Ctrl+Z
    // gets back to the original however many grooves were tried.
    const bool reuse = ! grooveSource.empty() && grooveShapeMatches() && sameScope();
    const bool untouched = progression.getRevision() == grooveResultRevision;   // false once the grooved chords were edited by hand

    const auto source = reuse ? grooveSource : progression.getEvents();
    const auto options = grooveOptions();
    auto result = groove::apply (source, grooveIndex, options, seed, scope);

    grooveSource = source;
    grooveScope = scope;
    lastGrooveIndex = grooveIndex;
    lastGrooveSeed = seed;

    if (! reuse || ! untouched)
        undoManager.beginNewTransaction (juce::String ("Groove: ") + groove::grooveName (grooveIndex));

    undoManager.perform (new progression::SetEventsAction (progression, std::move (result)));
    fitLoopToProgression();

    grooveResultRevision = progression.getRevision();
    grooveResultShape = currentShape();
    return true;
}

void HomeChordsAudioProcessor::startRecording()
{
    if (isRecording())
        return;

    setSequencePlaying (false);
    recordedEvents.clear();
    recordTransactionOpen = false;
    recordCursor = 0.0;
    recordHoldSlot = -1;
    recordRestWasHeld = false;
    recordHeadUi.store (0.0, std::memory_order_relaxed);
    recordBeatUi.store (0.0, std::memory_order_relaxed);
    sequencePlayer.setPositionBeats (0.0);
    sequencerSeekRequestBeats.store (0.0, std::memory_order_relaxed);

    if (metroOnParam->load() >= 0.5f && metroCountInParam->load() >= 0.5f)
    {
        countInActive.store (true, std::memory_order_relaxed);
        countInRequestBeats.store (static_cast<double> (static_cast<int> (metroCountInParam->load())) * getBeatsPerBar(),
                                   std::memory_order_relaxed);
    }

    recordWanted.store (true, std::memory_order_relaxed);
}

void HomeChordsAudioProcessor::stopRecording()
{
    if (! isRecording())
        return;

    const double now = recordBeatUi.load (std::memory_order_relaxed);
    const bool wasRunning = recordRunningUi.load (std::memory_order_relaxed);

    recordWanted.store (false, std::memory_order_relaxed);
    setSequencePlaying (false);   // also cancels a count-in and releases the notes

    // A key still held when recording stops counts up to now.
    if (wasRunning && recordHoldSlot != -1)
    {
        recordHoldEvent.startBeats = recordCursor;
        recordHoldEvent.lengthBeats = heldLengthBeats (now);
        recordedEvents.push_back (recordHoldEvent);
        recordCursor += recordHoldEvent.lengthBeats;
        recordHoldSlot = -1;
    }

    if (wasRunning && ! recordedEvents.empty())
        applyRecorded (now, true);

    recordedEvents.clear();
    recordTransactionOpen = false;
    recordHoldSlot = -1;
    recordCursor = 0.0;
    sequencerSeekRequestBeats.store (0.0, std::memory_order_relaxed);
    sequencePlayer.setPositionBeats (0.0);
}

double HomeChordsAudioProcessor::heldLengthBeats (double nowBeat) const
{
    return juce::jmax (1.0, std::round (nowBeat - recordHoldStartBeat));
}

void HomeChordsAudioProcessor::applyRecorded (double /*nowBeat*/, bool finalise)
{
    // The finished chords, plus the one that is being held (it grows while the key is down).
    auto events = recordedEvents;

    if (recordHoldSlot != -1)
    {
        auto held = recordHoldEvent;
        held.startBeats = recordCursor;
        held.lengthBeats = heldLengthBeats (recordBeatUi.load (std::memory_order_relaxed));
        events.push_back (held);
    }

    if (events.empty())
        return;

    if (! recordTransactionOpen)
    {
        undoManager.beginNewTransaction ("Record chords");
        recordTransactionOpen = true;
    }
    else if (progression.getEvents().size() == events.size())
    {
        bool same = true;
        const auto current = progression.getEvents();
        for (size_t i = 0; i < current.size() && same; ++i)
            same = current[i].id == events[i].id && std::abs (current[i].lengthBeats - events[i].lengthBeats) < 1.0e-9;
        if (same)
            return;
    }

    undoManager.perform (new progression::SetEventsAction (progression, events));

    if (finalise)
        fitLoopToProgression();
}

void HomeChordsAudioProcessor::recordTick (juce::uint32 triggeredSlots, juce::uint32 heldSlots, bool restHeld)
{
    if (! isRecording() || ! recordRunningUi.load (std::memory_order_relaxed))
        return;

    const double beat = recordBeatUi.load (std::memory_order_relaxed);

    const bool restPressed = restHeld && ! recordRestWasHeld;
    recordRestWasHeld = restHeld;

    // The newest press wins: a chord key (or the rest key) pressed while another is still down ends the old one right there.
    int pressedSlot = -1;

    if (triggeredSlots != 0)
    {
        pressedSlot = 0;
        while ((triggeredSlots & (1u << static_cast<unsigned> (pressedSlot))) == 0)
            ++pressedSlot;
    }

    const bool newPress = pressedSlot >= 0 || restPressed;

    // Something is being held: ended by a release, or by a new press.
    if (recordHoldSlot != -1)
    {
        const bool stillDown = recordHoldSlot == -2 ? restHeld
                                                    : (heldSlots & (1u << static_cast<unsigned> (recordHoldSlot))) != 0;

        if (! stillDown || newPress)
        {
            recordHoldEvent.startBeats = recordCursor;
            recordHoldEvent.lengthBeats = heldLengthBeats (beat);
            recordedEvents.push_back (recordHoldEvent);
            recordCursor += recordHoldEvent.lengthBeats;
            recordHoldSlot = -1;
        }
    }

    // Nothing held: wait for the next press.
    if (recordHoldSlot == -1)
    {
        progression::ChordEvent event;

        if (pressedSlot >= 0 && makeEventFromSlot (pressedSlot, event))
        {
            recordHoldSlot = pressedSlot;
            recordHoldEvent = event;
            recordHoldStartBeat = beat;
        }
        else if (restHeld && restPressed && makeEventFromSlot (0, event))
        {
            event.rest = true;
            event.enabled = false;
            recordHoldSlot = -2;
            recordHoldEvent = event;
            recordHoldStartBeat = beat;
        }
    }

    recordHeadUi.store (recordCursor + (recordHoldSlot != -1 ? heldLengthBeats (beat) : 0.0), std::memory_order_relaxed);
    applyRecorded (beat, false);
}

void HomeChordsAudioProcessor::seekSequencer (double beats)
{
    beats = juce::jmax (0.0, beats);
    sequencerReleaseRequested.store (true, std::memory_order_relaxed);
    sequencerSeekRequestBeats.store (beats, std::memory_order_relaxed);
    sequencePlayer.setPositionBeats (beats);   // so a stopped playhead moves at once
}

void HomeChordsAudioProcessor::restartSequencer()
{
    startMarkerBeats.store (-1.0, std::memory_order_relaxed);   // back to start forgets the marker
    sequencePlayer.setPositionBeats (sequencePlayer.getLoopStartBeats());
    sequencerReleaseRequested.store (true, std::memory_order_relaxed);
    sequencerSeekRequestBeats.store (sequencePlayer.getLoopStartBeats(), std::memory_order_relaxed);
}

void HomeChordsAudioProcessor::prepareToPlay (double newSampleRate, int samplesPerBlock)
{
    sampleRate = newSampleRate;
    keyboardEngine.reset();
    noteLedger.reset();   // the engines above forgot their notes, so the shared reference counts must be forgotten too -- stale counts would suppress future Note Ons
    sequencePlayer.prepare (sampleRate);
    rebuildLayer();
    previewSynth.prepare (sampleRate, samplesPerBlock);
    rhythmEngine.prepare (sampleRate);
    countInActive.store (false, std::memory_order_relaxed);
    countInLeftBeats = 0.0;
    midiActivityForUi.store (0.0f, std::memory_order_relaxed);
}

void HomeChordsAudioProcessor::releaseResources()
{
    // No MidiBuffer is available here to send final Note Offs through, so
    // this only clears internal state. The editor releases every held
    // keyboard/mouse slot when it loses keyboard focus or is closed --
    // see PluginEditor. A host that hard-kills the plugin mid-chord is the
    // one case this can't fully cover; hosts generally send their own
    // all-notes-off in that situation.
    keyboardEngine.reset();
    noteLedger.reset();
    sequencePlayer.reset();
    previewSynth.reset();
    rhythmEngine.reset();
}

bool HomeChordsAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono() || mainOut == juce::AudioChannelSet::stereo();
}

void HomeChordsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();

    buffer.clear();

    if (numSamples <= 0)
    {
        midi.clear();
        return;
    }

    // Incoming MIDI keyboard input: white keys (by pitch class) trigger
    // the same slots a computer-keyboard key or mouse click would, mapped
    // by ordinal position -- see whiteKeySlotForPitchClass above. This is
    // audio-thread-safe: setSlotHeldFromMidi only touches plain members
    // this same thread owns, plus one atomic (triggeredMask) that's safe
    // to write from any thread.
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (message.isNoteOn() || message.isNoteOff())
        {
            const int slot = whiteKeySlotForPitchClass (message.getNoteNumber() % 12);
            if (slot >= 0)
                keyboardEngine.setSlotHeldFromMidi (slot, message.isNoteOn());
        }
    }

    midi.clear();   // don't pass the raw incoming notes through to output

    const int tonicPitchClass = getKeyTonicPitchClass();
    const auto scaleType = getScaleType();
    const int octaveOffset = getEffectiveOctave();
    const int velocity = static_cast<int> (velocityParam->load());
    const float previewGainDb = previewGainParam->load();
    const bool autoInversion = autoInversionParam->load() >= 0.5f;
    const int midiChannel = juce::jlimit (1, 16, static_cast<int> (midiChannelParam->load()));

    sequencePlayer.setLayerChannel (getMelodyMidiChannel());

    if (midiChannel != lastMidiChannel)
    {
        // The output channel was changed: let go of anything still held on the old one (proper Note Offs, so the
        // built-in sound lets go too), then start clean.
        keyboardEngine.allNotesOff (midi, noteLedger, lastMidiChannel);
        sequencePlayer.releaseAllNotes (midi, noteLedger, lastMidiChannel);
        midi.addEvent (juce::MidiMessage::allNotesOff (lastMidiChannel), 0);
        noteLedger.reset();
        keyboardEngine.reset();
        previewSynth.allNotesOff();
        lastMidiChannel = midiChannel;
    }

    // Recomputed fresh every block from the current Key/Scale parameters
    // rather than cached -- this is cheap (a handful of fixed-size array
    // writes) and sidesteps needing any cross-thread chord cache at all.
    const auto diatonicShapes = musictheory::buildDiatonicShapes (tonicPitchClass, scaleType);

    // Apply each slot's colour chord / quality / extension override (if any)
    // on top of the diatonic shape. This is the
    // one place processBlock and getCurrentDiatonicChords (the UI's view)
    // both go through effectiveShape(), so what's heard always matches
    // what's shown, override or not.
    musictheory::DiatonicShapeSet finalShapes;
    finalShapes.count = diatonicShapes.count;
    for (int slot = 0; slot < diatonicShapes.count; ++slot)
        finalShapes.shapes[static_cast<size_t> (slot)] = effectiveShape (slot, diatonicShapes.shapes[static_cast<size_t> (slot)],
                                                                          tonicPitchClass, scaleType);

    keyboardEngine.renderBlockStart (midi, noteLedger, finalShapes, octaveOffset, velocity, midiChannel, keysSmoothParam->load() >= 0.5f, getVoicingStyle(),
                                     tonicPitchClass);

    // Chords played live (keys, cards, MIDI in) are voiced like the timeline's: the lowest note is the bass part and
    // the rest are chord notes. (Without this a pitch keeps whatever part the timeline last gave it.)
    {
        int lowest = 128;
        for (const auto metadata : midi)
            if (metadata.getMessage().isNoteOn())
                lowest = juce::jmin (lowest, metadata.getMessage().getNoteNumber());

        for (const auto metadata : midi)
            if (metadata.getMessage().isNoteOn())
                sequencePlayer.setPitchRole (metadata.getMessage().getNoteNumber(), metadata.getMessage().getNoteNumber() == lowest ? 1 : 0);
    }

    // Sequencer: sync its tempo/loop settings from the parameters, apply
    // any pending stop-release or seek request, then let it advance and
    // trigger this block's timeline events (if playing).
    sequencePlayer.setHumanize (humanizeTimeParam->load(), humanizeVelParam->load() * 0.01f);
    sequencePlayer.setVoicingStyle (getVoicingStyle());
    sequencePlayer.setAutoInversion (autoInversion);
    sequencePlayer.setKeyTonic (getKeyTonicPitchClass());

    // The timeline runs on its own transport (Play / Stop / Loop in the footer). The tempo is the
    // plugin's own: it is set from the host's tempo once when a fresh instance opens (see
    // detectHostTempoOnce) and after that it is whatever the user dialled in.
    detectHostTempoOnce();
    sequencePlayer.setTempoBpm (tempoParam->load());
    sequencePlayer.setLooping (loopEnabledParam->load() >= 0.5f);

    if (sequencerReleaseRequested.exchange (false, std::memory_order_relaxed))
        sequencePlayer.releaseAllNotes (midi, noteLedger, midiChannel);

    const double pendingSeek = sequencerSeekRequestBeats.exchange (-1.0, std::memory_order_relaxed);
    if (pendingSeek >= 0.0)
        sequencePlayer.setPositionBeats (pendingSeek);

    // Count-in: start / cancel requests from the message thread.
    {
        const double request = countInRequestBeats.exchange (-1.0, std::memory_order_relaxed);

        if (request > 0.0)
        {
            countInTotalBeats = countInLeftBeats = request;
            sequencePlayer.setPlaying (false);
        }
        else if (request == 0.0)
        {
            countInLeftBeats = 0.0;
        }
    }

    // The Layer follows the chords: when they (or its own settings) change, ask the message thread to rebuild it.
    {
        const auto key = computeLayerKey();
        const auto revision = progression.getRevision();

        if (key != layerKey.load (std::memory_order_relaxed) || revision != layerBuiltRevision.load (std::memory_order_relaxed))
        {
            layerKey.store (key, std::memory_order_relaxed);
            layerBuiltRevision.store (revision, std::memory_order_relaxed);
            layerDirty.store (true, std::memory_order_relaxed);
            triggerAsyncUpdate();
        }
    }

    // Recording: the record clock starts here (no count-in) or when the count-in is over.
    if (! recordWanted.load (std::memory_order_relaxed))
    {
        if (recordRunning)
        {
            recordRunning = false;
            recordRunningUi.store (false, std::memory_order_relaxed);
            sequencerReleaseRequested.store (true, std::memory_order_relaxed);
        }
    }
    else if (! recordRunning && countInLeftBeats <= 0.0 && ! countInActive.load (std::memory_order_relaxed))
    {
        recordRunning = true;
        recordBeat = 0.0;
        recordBeatUi.store (0.0, std::memory_order_relaxed);
        recordRunningUi.store (true, std::memory_order_relaxed);
    }

    double blockStartBeat = sequencePlayer.getPositionBeats();
    const bool seqWasPlaying = sequencePlayer.isPlaying();

    // While recording the timeline is not played back (the user's own chords are the sound);
    // only the record clock runs, so the metronome / drums follow it.
    if (countInLeftBeats <= 0.0 && ! recordRunning)
        sequencePlayer.advanceAndRender (progression, midi, noteLedger, midiChannel, numSamples, octaveOffset, &keyboardEngine);

    const bool seqPlayingNow = sequencePlayer.isPlaying() || recordRunning;
    double blockEndBeat = sequencePlayer.getPositionBeats();

    if (recordRunning)
    {
        blockStartBeat = recordBeat;
        recordBeat += static_cast<double> (numSamples) * juce::jmax (20.0, sequencePlayer.getTempoBpm()) / 60.0 / sampleRate;
        blockEndBeat = recordBeat;
        recordBeatUi.store (recordBeat, std::memory_order_relaxed);
        sequencePlayer.setPositionBeats (recordHeadUi.load (std::memory_order_relaxed));   // the playhead sits where the next chord goes
    }
    juce::ignoreUnused (seqWasPlaying);

    bool anyNoteThisBlock = false;
    bool drumsSilent = false;   // set by the mute/solo block below

    previewSynth.setLegato (apvts.getRawParameterValue ("SOUND_LEGATO")->load() >= 0.5f, apvts.getRawParameterValue ("SOUND_LEGATO_AMT")->load() / 100.0f);
    previewSynth.setGlide (apvts.getRawParameterValue ("SOUND_GLIDE")->load() >= 0.5f, apvts.getRawParameterValue ("SOUND_GLIDE_AMT")->load() / 100.0f);
    previewSynth.setGain (previewOnParam->load() >= 0.5f ? juce::Decibels::decibelsToGain (previewGainDb) : 0.0f);

    {
        // Mute / solo / volume for the Chords, Melody and Bass sounds (what you hear, not the MIDI that is sent).
        const bool drumsMuted = apvts.getRawParameterValue ("SOUND_DRUMS_MUTE")->load() >= 0.5f;
        const bool drumsSolo = apvts.getRawParameterValue ("SOUND_DRUMS_SOLO")->load() >= 0.5f;
        const bool anySolo = drumsSolo || soundSoloParam[0]->load() >= 0.5f || soundSoloParam[1]->load() >= 0.5f || soundSoloParam[2]->load() >= 0.5f;
        drumsSilent = drumsMuted || (anySolo && ! drumsSolo);
        constexpr int roleOfSlot[3] = { 0, 2, 1 };   // slot order is Chords, Melody, Bass

        for (size_t i = 0; i < 3; ++i)
        {
            const bool silent = soundMuteParam[i]->load() >= 0.5f || (anySolo && soundSoloParam[i]->load() < 0.5f);
            const float db = soundVolParam[i]->load();
            previewSynth.setRoleGain (roleOfSlot[i], silent || db <= -47.9f ? 0.0f : juce::Decibels::decibelsToGain (db));
            static const char* const octIds[3] = { "SOUND_CHORDS_OCT", "SOUND_MELODY_OCT", "SOUND_BASS_OCT" };
            previewSynth.setRoleOctave (roleOfSlot[i], juce::roundToInt (apvts.getRawParameterValue (octIds[i])->load()) - 2);
        }
    }

    // Drums muted / soloed away (or back): the whole drum sound, tails included, glides there over ~20 ms.
    rhythmEngine.getSynth().setMasterGain (drumsSilent ? 0.0f : 1.0f);
    drumsWereSilent = drumsSilent;

    // Render up to each MIDI event and apply it exactly where it falls, so fast
    // arpeggios keep their timing instead of snapping to the block start.
    int rendered = 0;

    for (const auto metadata : midi)
    {
        const int at = juce::jlimit (rendered, numSamples, metadata.samplePosition);

        if (at > rendered)
        {
            previewSynth.renderBlock (buffer, rendered, at - rendered);
            rendered = at;
        }

        const auto message = metadata.getMessage();

        if (message.isNoteOn())
        {
            const int role = sequencePlayer.roleOfPitch (message.getNoteNumber());
            const auto* soundParam = role == 2 ? soundMelodyParam : (role == 1 ? soundBassParam : soundChordsParam);
            previewSynth.noteOn (message.getNoteNumber(), message.getFloatVelocity(), static_cast<int> (soundParam->load()), role);
            anyNoteThisBlock = true;
        }
        else if (message.isNoteOff())
        {
            previewSynth.noteOff (message.getNoteNumber());
        }
    }

    if (rendered < numSamples)
        previewSynth.renderBlock (buffer, rendered, numSamples - rendered);

    // Safety net: with no MIDI note sounding any more (chords, bass or melody) nothing may stay held in the built-in
    // sound, whatever happened to a Note Off on the way.
    if (! noteLedger.isAnythingSounding() && ! sequencePlayer.isLayerSounding())
        previewSynth.releaseHeld();

    // Metronome + drum loop, locked to the playhead (after the preview synth so the drum
    // MIDI notes we may add below never reach it).
    {
        drums::RhythmSettings rs;
        rs.metroOn = metroOnParam->load() >= 0.5f;
        rs.metroSound = static_cast<int> (metroSoundParam->load());
        rs.metroVolume = metroVolParam->load() * 0.01f * 0.6f;
        rs.drumsOn = drumsOnParam->load() >= 0.5f;
        rs.pattern = static_cast<int> (drumPatternParam->load());
        rs.kit = static_cast<int> (drumKitParam->load());
        rs.swing = drumSwingParam->load() * 0.01f;
        rs.drumGain = juce::Decibels::decibelsToGain (drumVolParam->load());   // (muted / soloed away: the master level above takes it to silence; MIDI still goes out)
        rs.fill = drumFillParam->load() >= 0.5f;
        rs.midiOut = drumMidiParam->load() >= 0.5f;
        rs.humanize = drumHumanParam->load() * 0.01f;
        rs.density = drumDensityParam->load() * 0.01f;
        rs.fillEvery = 2 << juce::jlimit (0, 2, static_cast<int> (drumFillEveryParam->load()));   // 2, 4, 8
        {
            const auto& ts = timesig::info (static_cast<int> (timeSigParam->load()));
            rs.beatsPerBar = ts.beats;
            rs.clickBeats = ts.clickBeats;
        }

        const double bps = juce::jmax (20.0, sequencePlayer.getTempoBpm()) / 60.0 / sampleRate;

        if (countInLeftBeats > 0.0)
        {
            // Counting in: clicks only; the sequencer starts once they are done.
            const int samplesLeft = static_cast<int> (std::ceil (countInLeftBeats / bps));
            const int n = juce::jmin (numSamples, samplesLeft);
            const double startBeat = countInTotalBeats - countInLeftBeats;
            rhythmEngine.renderCountIn (rs, buffer, 0, n, startBeat, bps);

            if (n < numSamples)
                rhythmEngine.renderAudio (buffer, n, numSamples - n);

            countInLeftBeats -= static_cast<double> (n) * bps;

            if (countInLeftBeats <= 1.0e-9)
            {
                countInLeftBeats = 0.0;
                if (! recordWanted.load (std::memory_order_relaxed))
                    sequencePlayer.setPlaying (true);   // the timeline starts with the next block
                countInActive.store (false, std::memory_order_relaxed);
            }
        }
        else if (seqPlayingNow && (rs.metroOn || rs.drumsOn))
        {
            const double advanced = static_cast<double> (numSamples) * bps;
            auto* midiTarget = rs.midiOut ? &midi : nullptr;

            if (blockEndBeat >= blockStartBeat - 1.0e-6 && blockEndBeat - blockStartBeat <= advanced * 1.5 + 0.01)
            {
                rhythmEngine.renderSpan (rs, buffer, midiTarget, 0, numSamples, blockStartBeat, bps);
            }
            else
            {
                // The playhead wrapped (loop) or jumped inside this block: render both halves.
                const int firstPart = juce::jlimit (0, numSamples, static_cast<int> (std::lround ((sequencePlayer.getLoopEndBeats() - blockStartBeat) / bps)));
                rhythmEngine.renderSpan (rs, buffer, midiTarget, 0, firstPart, blockStartBeat, bps);
                rhythmEngine.renderSpan (rs, buffer, midiTarget, firstPart, numSamples - firstPart,
                                         juce::jmax (0.0, blockEndBeat - static_cast<double> (numSamples - firstPart) * bps), bps);
            }
        }
        else
        {
            if (rhythmWasRunning)
                rhythmEngine.damp();   // the transport just stopped: fade the hits out quickly

            rhythmEngine.renderAudio (buffer, 0, numSamples);
        }

        rhythmWasRunning = countInLeftBeats > 0.0 || seqPlayingNow;

        // Keep the combined mix out of clipping (a soft knee, transparent for quiet signals).
        if (rs.metroOn || rs.drumsOn || rhythmWasRunning)
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto* data = buffer.getWritePointer (ch);
                for (int i = 0; i < numSamples; ++i)
                    if (std::abs (data[i]) > 0.8f)
                        data[i] = std::copysign (0.8f + 0.2f * std::tanh ((std::abs (data[i]) - 0.8f) / 0.2f), data[i]);
            }
    }

    float activity = midiActivityForUi.load (std::memory_order_relaxed);
    activity = anyNoteThisBlock ? 1.0f : activity * 0.90f;
    midiActivityForUi.store (activity, std::memory_order_relaxed);
}

void HomeChordsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    // The real progression, plus the loop range (session/editing state, not
    // something that needs host automation, so it isn't an APVTS
    // parameter). A state restored by setStateInformation leaves its
    // PROGRESSION child inside apvts.state, so drop any such stale copy
    // first -- otherwise every save appends another, and the *first* (oldest)
    // one wins on the next load.
    for (auto stale = state.getChildWithName ("PROGRESSION"); stale.isValid(); stale = state.getChildWithName ("PROGRESSION"))
        state.removeChild (stale, nullptr);

    state.appendChild (progression.toValueTree(), nullptr);
    state.setProperty ("startMarker", startMarkerBeats.load (std::memory_order_relaxed), nullptr);
    state.setProperty ("genAmount", lastGenAmount, nullptr);
    state.setProperty ("genRegen", hiddenRegenerate, nullptr);
    for (auto stale = state.getChildWithName ("HIDDEN_COPY"); stale.isValid(); stale = state.getChildWithName ("HIDDEN_COPY"))
        state.removeChild (stale, nullptr);
    {
        juce::ValueTree hidden ("HIDDEN_COPY");
        for (const auto& e : hiddenCopy)
            hidden.appendChild (e.toValueTree(), nullptr);
        state.appendChild (hidden, nullptr);
    }
    state.setProperty ("layerSeed", layerSeed.load (std::memory_order_relaxed), nullptr);
    state.setProperty ("timeSigLib", 2, nullptr);   // 2 = time signatures listed in order (2/4 ... 12/8)
    state.setProperty ("grooveLib", 3, nullptr);   // 3 = "None" fixed at groove::noneIndex (1 = first nine grooves, 2 = seventeen)
    state.setProperty ("loopStartBeats", sequencePlayer.getLoopStartBeats(), nullptr);
    state.setProperty ("loopEndBeats", sequencePlayer.getLoopEndBeats(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HomeChordsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto state = juce::ValueTree::fromXml (*xml);
            tempoDetected.store (true, std::memory_order_relaxed);   // a saved session keeps its own tempo
            apvts.replaceState (state);
            // Projects saved before the Smooth tab had one switch for everything: the keys follow it, as they always did.
            {
                bool hasKeysSmooth = false;
                for (const auto& child : state)
                    if (child.getProperty ("id").toString() == "KEYS_SMOOTH")
                        hasKeysSmooth = true;

                if (! hasKeysSmooth)
                    if (auto* kp = apvts.getParameter ("KEYS_SMOOTH"))
                        kp->setValueNotifyingHost (autoInversionParam->load() >= 0.5f ? 1.0f : 0.0f);
            }
            // Older projects stored "None" right after the last groove (9, then 17): move it to the fixed None index.
            {
                const int lib = static_cast<int> (state.getProperty ("grooveLib", 1));
                if (auto* gp = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("GROOVE_STYLE")))
                    if ((lib <= 1 && gp->getIndex() == 9) || (lib == 2 && gp->getIndex() == 17))
                        *gp = groove::noneIndex;
            }
            // Older projects stored the time signature in the previous list order.
            // (Only when the project really stored one: a missing value is the default, 4/4, and must stay that.)
            bool hasTimeSig = false;
            for (const auto& child : state)
                if (child.getProperty ("id").toString() == "TIME_SIG")
                    hasTimeSig = true;

            if (hasTimeSig && static_cast<int> (state.getProperty ("timeSigLib", 1)) < 2)
                if (auto* tp = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("TIME_SIG")))
                    *tp = timesig::fromLegacyIndex (tp->getIndex());
            progression = progression::ProgressionModel::fromValueTree (state.getChildWithName ("PROGRESSION"));
            retunedKey = static_cast<int> (keyParam->load());      // a loaded session's chords already belong to its key
            retunedScale = static_cast<int> (scaleParam->load());
            layerSeed.store (static_cast<int> (state.getProperty ("layerSeed", 1)), std::memory_order_relaxed);
            lastGenAmount = static_cast<int> (state.getProperty ("genAmount", -1));
            hiddenRegenerate = static_cast<bool> (state.getProperty ("genRegen", false));
            hiddenCopy.clear();
            for (const auto& child : state.getChildWithName ("HIDDEN_COPY"))
                hiddenCopy.push_back (progression::ChordEvent::fromValueTree (child));
            grooveSource.clear();
            grooveScope.clear();
            grooveResultShape.clear();
            lastGrooveIndex = -1;
            startMarkerBeats.store (static_cast<double> (state.getProperty ("startMarker", -1.0)), std::memory_order_relaxed);
            rebuildLayer();

            // Undo history refers to the progression that was just replaced.
            undoManager.clearUndoHistory();

            // Sessions saved before Rhythm/Bass/Arp/Gate became global have no
            // such parameters: adopt the first chord's style as the global one
            // so opening the editor doesn't flatten the whole timeline to defaults.
            bool hasGlobalStyle = false;
            for (const auto& child : state)
                if (child.getProperty ("id").toString() == "RHYTHM")
                    hasGlobalStyle = true;

            if (! hasGlobalStyle && ! progression.isEmpty())
            {
                const auto& first = progression.getEvent (0);
                const auto nearest = [] (const auto& table, double value)
                {
                    int best = 0;
                    for (size_t i = 1; i < table.size(); ++i)
                        if (std::abs (table[i] - value) < std::abs (table[static_cast<size_t> (best)] - value))
                            best = static_cast<int> (i);
                    return best;
                };

                const auto setChoice = [this] (const char* id, int index)
                {
                    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
                        *param = index;
                };

                setChoice ("RHYTHM", static_cast<int> (first.rhythm));
                setChoice ("BASS_MODE", juce::jmax (0, progression::choiceFromBass (first.bassMode)));
                setChoice ("ARP_DIR", static_cast<int> (first.arpMode));
                setChoice ("ARP_RATE", nearest (progression::arpRateBeatsByChoice, first.arpRateBeats));
                setChoice ("GATE", nearest (progression::gateByChoice, first.arpGate));
            }

            // Sessions from before the timeline became gap-free may have overlaps
            // or holes: close them up, and span the loop over the result.
            auto restored = progression.getEvents();
            progression::layout::pack (restored);
            progression.setEvents (std::move (restored));
            fitLoopToProgression();
        }
    }
}

juce::AudioProcessorEditor* HomeChordsAudioProcessor::createEditor()
{
    return new HomeChordsAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HomeChordsAudioProcessor();
}
