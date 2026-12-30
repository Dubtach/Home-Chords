#include "PluginEditor.h"
#include "Midi/MidiImport.h"
#include "MusicTheory/TimeSignature.h"
#include "MusicTheory/Presets.h"
#include <algorithm>
#include <cmath>

namespace { void setChoiceParam (juce::AudioProcessorValueTreeState& apvts, const char* id, int index); }

namespace
{
    // Colour follows chord quality, not an arbitrary per-slot rainbow --
    // see the ChordCard class comment in HomeSeriesUI.h.
    juce::Colour colourForQuality (musictheory::ChordQuality quality)
    {
        switch (quality)
        {
            case musictheory::ChordQuality::Major:      return homeUI::cyan;
            case musictheory::ChordQuality::Minor:      return homeUI::purple;
            case musictheory::ChordQuality::Diminished: return homeUI::warn;
            case musictheory::ChordQuality::Augmented:  return homeUI::pink;
            case musictheory::ChordQuality::Sus2:
            case musictheory::ChordQuality::Sus4:       return homeUI::green;
            default:                                    return homeUI::slotEdge;
        }
    }

    constexpr int trackedLetterKeyCodes[musictheory::maxDiatonicSlots] = { 'A', 'S', 'D', 'F', 'G', 'H', 'J' };
    constexpr int trackedNumberKeyCodes[musictheory::maxDiatonicSlots] = { '1', '2', '3', '4', '5', '6', '7' };
    const int trackedNumpadKeyCodes[musictheory::maxDiatonicSlots] = {
        juce::KeyPress::numberPad1, juce::KeyPress::numberPad2, juce::KeyPress::numberPad3, juce::KeyPress::numberPad4,
        juce::KeyPress::numberPad5, juce::KeyPress::numberPad6, juce::KeyPress::numberPad7 };

    const juce::String letterKeyCaps[musictheory::maxDiatonicSlots] = { "A", "S", "D", "F", "G", "H", "J" };
    const juce::String numberKeyCaps[musictheory::maxDiatonicSlots] = { "1", "2", "3", "4", "5", "6", "7" };

    // The boxes that only hold a parameter (and the flat steppers in the style
    // box) share one look: gray arrows, off-white text.
    void styleComboBox (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, homeUI::slot);
        box.setColour (juce::ComboBox::textColourId, homeUI::textInk);
        box.setColour (juce::ComboBox::outlineColourId, homeUI::slotEdge);
        box.setColour (juce::ComboBox::arrowColourId, homeUI::arrowInk);
        box.setJustificationType (juce::Justification::centred);
    }

    bool isLetter (const juce::KeyPress& key, char letter)
    {
        const int code = key.getKeyCode();
        return code == letter || code == (letter + ('a' - 'A'));
    }

    juce::String sharpGlyph() { return juce::String::charToString (static_cast<juce::juce_wchar> (0x266F)); }
    juce::String flatGlyph()  { return juce::String::charToString (static_cast<juce::juce_wchar> (0x266D)); }

    // "no sharps/flats", "2 sharps" ... for a key and scale. Modes are read
    // through their parent major scale (D Dorian = C major = none).
    juce::String keySignatureText (int tonic, musictheory::ScaleType scale)
    {
        int offset = 0;   // semitones from the parent major's tonic up to this scale's tonic

        switch (scale)
        {
            case musictheory::ScaleType::Dorian:        offset = 2;  break;
            case musictheory::ScaleType::Phrygian:      offset = 4;  break;
            case musictheory::ScaleType::Lydian:        offset = 5;  break;
            case musictheory::ScaleType::Mixolydian:    offset = 7;  break;
            case musictheory::ScaleType::NaturalMinor:
            case musictheory::ScaleType::HarmonicMinor:
            case musictheory::ScaleType::MelodicMinor:
            case musictheory::ScaleType::MinorPentatonic:
            case musictheory::ScaleType::Blues:         offset = 9;  break;
            case musictheory::ScaleType::Locrian:       offset = 11; break;
            default:                                    offset = 0;  break;
        }

        static constexpr int accidentals[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };   // + sharps, - flats, by parent major
        const int count = accidentals[(tonic - offset + 120) % 12];

        if (count == 0)
            return "no " + sharpGlyph() + flatGlyph();

        return juce::String (std::abs (count)) + " " + (count > 0 ? sharpGlyph() : flatGlyph());
    }

    const juce::StringArray rhythmNames { "Sustained", "Whole", "Half", "Quarter", "Eighth", "Sixteenth", "Strum", "Arpeggio" };
}

namespace
{
    // A small question inside the plugin (not a window of its own, which hosts handle badly): a sentence and two buttons.
    // Closing it any other way counts as "no".
    class ConfirmPanel : public juce::Component
    {
    public:
        ConfirmPanel (const juce::String& message, const juce::String& yesText, std::function<void (bool)> onAnswer)
            : answer (std::move (onAnswer))
        {
            text.setText (message, juce::dontSendNotification);
            text.setJustificationType (juce::Justification::topLeft);
            text.setFont (juce::FontOptions (12.5f));
            text.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.92f));
            yes.setButtonText (yesText);
            no.setButtonText ("Cancel");
            yes.onClick = [this] { finish (true); };
            no.onClick = [this] { finish (false); };
            addAndMakeVisible (text);
            addAndMakeVisible (yes);
            addAndMakeVisible (no);
            setSize (300, 118);
        }

        ~ConfirmPanel() override
        {
            if (! answered && answer != nullptr)
            {
                answered = true;
                auto f = std::move (answer);
                f (false);
            }
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12, 10);
            auto buttons = area.removeFromBottom (26);
            text.setBounds (area);
            no.setBounds (buttons.removeFromRight (84));
            buttons.removeFromRight (8);
            yes.setBounds (buttons.removeFromRight (104));
        }

    private:
        void finish (bool value)
        {
            if (answered)
                return;

            answered = true;
            auto f = std::move (answer);
            answer = nullptr;

            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();

            if (f != nullptr)
                f (value);
        }

        juce::Label text;
        juce::TextButton yes, no;
        std::function<void (bool)> answer;
        bool answered = false;
    };
}

HomeChordsAudioProcessorEditor::HomeChordsAudioProcessorEditor (HomeChordsAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      tempoBox (*p.apvts.getParameter ("TEMPO")),
      timelineComponent (p.progression, p.sequencePlayer, p.undoManager)
{
    setWantsKeyboardFocus (true);
    setLookAndFeel (&compactLookAndFeel);

    for (auto& card : chordCards)
        addAndMakeVisible (card);

    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        auto& card = chordCards[static_cast<size_t> (i)];
        card.onPressStart     = [this, i] { processor.setChordSlotHeldFromMouse (i, true); };
        card.onPressEnd       = [this, i] { processor.setChordSlotHeldFromMouse (i, false); };
        card.onEditRequested  = [this, i] { showChordMenu (i); };
        card.onDragRequested  = [this, i] { startCardDrag (i); };
        card.onShiftClicked   = [this, i] { processor.addChordFromSlotToTimeline (i); timelineComponent.refreshFromModel(); };
    }

    snapBox.addItemList ({ "1/16", "1/8", "1/4", "1/2", "Bar" }, 1);
    voicingBox.addItemList ({ "Spread: Close", "Spread: Open", "Spread: Wide", "Spread: Piano" }, 1);
    keyBox.addItemList (musictheory::getAllKeyNames(), 1);
    scaleBox.addItemList (musictheory::getAllScaleNames(), 1);
    timeSigBox.addItemList (timesig::names(), 1);

    rhythmBox.addItemList (rhythmNames, 1);
    bassBox.addItemList ({ "Bass: Root", "Bass: Third", "Bass: Fifth", "Bass: Seventh", "Bass: Auto" }, 1);
    arpModeBox.addItemList ({ "Up", "Down", "Up/Down", "Random" }, 1);
    arpRateBox.addItemList ({ "1/4", "1/8", "1/16", "1/32" }, 1);
    gateBox.addItemList ({ "Gate 25%", "Gate 50%", "Gate 80%", "Gate Legato" }, 1);

    arpModeBox.setTooltip ("Arpeggio direction (selected chords, or all)");
    arpRateBox.setTooltip ("Arpeggio speed (selected chords, or all)");
    gateBox.setTooltip ("Arpeggio gate: how much of each step is held (selected chords, or all)");

    // Hidden holders of parameters (via the attachments). They are children so
    // their popups and lifetime are simple, but never shown.
    for (auto* box : { &keyBox, &scaleBox, &timeSigBox, &snapBox, &voicingBox, &rhythmBox, &bassBox })
    {
        styleComboBox (*box);
        addChildComponent (*box);
    }

    // The arpeggio controls live in a panel under the caret next to Rhythm; these boxes only hold
    // the values (and keep the selection-scoped change handling in one place).
    for (auto* box : { &arpModeBox, &arpRateBox, &gateBox })
    {
        styleComboBox (*box);
        box->setFlat (true);
        addChildComponent (*box);
    }

    arpMenuButton.setTooltip ("Arpeggio options: direction, speed, gate (selected chords, or all)");
    arpMenuButton.onClick = [this] { showArpPanel(); };
    addChildComponent (arpMenuButton);

    // ---- header: key and scale, export and drag ----
    keyStepper.setTooltip ("Key: arrows step, click for the list (with each key's sharps / flats)");
    scaleStepper.setTooltip ("Scale: arrows step, click for the list");
    keyStepper.onStep  = [this] (int d) { keyBox.step (d); };
    scaleStepper.onStep = [this] (int d) { scaleBox.step (d); };
    keyStepper.onOpen  = [this] { showKeyMenu(); };
    scaleStepper.onOpen = [this] { showScaleMenu(); };
    addAndMakeVisible (keyStepper);
    addAndMakeVisible (scaleStepper);

    exportButton.setTooltip ("Save the progression as a MIDI file");
    exportButton.onClick = [this] { exportMidiWithDialog(); };
    addAndMakeVisible (exportButton);

    addAndMakeVisible (copyButton);
    copyButton.setTooltip ("Copy the selected chords (all of them when none is selected): click = chord names as text, drag out = a MIDI file for your DAW");
    copyButton.onCopyText = [this] { copyChordNames(); };
    copyButton.provideFile = [this] { return writeCopyFile(); };
    addAndMakeVisible (dragTile);
    dragTile.provideFile = [this] { return writeDragFile(); };

    // ---- style row: rhythm, preset ----
    rhythmSegments.setTooltip ("Rhythm: the selected chords, or every chord when none is selected. "
                               "Mixed lights up when the chords use more than one rhythm (pick one to give them all the same); click it to bring the original rhythms back");
    rhythmSegments.setItems ({ "Mixed", "Sustained", "Strum", "Arpeggio" });
    rhythmSegments.onChange = [this] (int index)
    {
        if (index < 1)
        {
            // Mixed: bring back the rhythms the chords had before one rhythm was given to all of them.
            timelineComponent.touchSelection();
            if (processor.restoreMixedRhythm (timelineComponent.getSelection()))
            {
                timelineComponent.refreshFromModel();
                playbackSignature.fill (-2);   // force the strip, arp controls and boxes to redraw
                refreshPlaybackControls();
            }
            return;
        }

        static constexpr progression::RhythmPattern patterns[] = { progression::RhythmPattern::Sustained,
                                                                   progression::RhythmPattern::Strum,
                                                                   progression::RhythmPattern::Arpeggio };
        rhythmBox.setSelectedItemIndex (static_cast<int> (patterns[juce::jlimit (0, 2, index - 1)]), juce::sendNotificationSync);
    };
    rhythmSegments.setPadding (16.0f);
    addAndMakeVisible (rhythmSegments);

    presetStepper.setTooltip ("Preset progression: arrows step through the presets for this key and scale, click for the list");
    presetStepper.onStep = [this] (int d) { stepPreset (d); };
    presetStepper.onOpen = [this] { showPresetMenu(); };
    addAndMakeVisible (presetStepper);

    saveButton.setTooltip ("Save this progression as your own preset");
    saveButton.onClick = [this] { saveUserPreset(); };
    diceButton.setTooltip ("Suggest a random progression for this key and scale");
    diceButton.onClick = [this] { rollDice(); };
    diceMenuButton.setTooltip ("Dice options: which kind of progression it picks, and save your progression as a preset");
    diceMenuButton.onClick = [this] { showDiceMenu(); };

    for (auto* button : { &diceButton, &diceMenuButton })
        addAndMakeVisible (*button);

    // Groove: pick one, then the wand rewrites the timeline with it (Ctrl+Z undoes it).
    grooveStepper.setTooltip ("Groove: pick one and it is applied to the timeline right away (Ctrl+Z undoes it)");
    grooveStepper.onStep = [this] (int d) { stepGroove (d); };
    grooveStepper.onOpen = [this] { showGrooveMenu(); };
    grooveApplyButton.setTooltip ("New variation: the same groove, rolled again");
    grooveApplyButton.onClick = [this] { applyGrooveFromUI (true); };
    grooveMenuButton.setTooltip ("Groove amount and options");
    grooveMenuButton.onClick = [this] { showGroovePanel(); };

    for (auto* c : std::initializer_list<juce::Component*> { &grooveStepper, &grooveApplyButton, &grooveMenuButton })
        addAndMakeVisible (*c);

    // Drum loop box (footer).
    drumsToggle.setTooltip ("Play a drum loop with the timeline, to hear how the chords sit with drums");
    drumVolKnob.setDialSize (20.0f);
    drumVolKnob.setDialOnly (true);
    drumVolKnob.setTooltip ("Drum volume");
    drumsMenuButton.setTooltip ("Drum settings: kit, swing, volume, fill, MIDI out");
    drumsMenuButton.onClick = [this] { showDrumsPanel(); };
    drumPatternStepper.setTooltip ("Drum pattern: arrows step, click for the list");
    drumPatternStepper.onStep = [this] (int d) { stepDrumPattern (d); };
    drumPatternStepper.onOpen = [this] { showDrumPatternMenu(); };

    for (auto* c : std::initializer_list<juce::Component*> { &drumsToggle, &drumVolKnob, &drumsMenuButton, &drumPatternStepper })
        addAndMakeVisible (*c);

    // ---- timeline corner chip ----
    clearButton.setOutlined (true);
    clearButton.setSquare (true);
    clearButton.setTooltip ("Clear the timeline (undo brings it back)");
    clearButton.onClick = [this] { if (timelineComponent.onClearTimeline != nullptr) timelineComponent.onClearTimeline(); };
    addAndMakeVisible (clearButton);

    // Top bar: sounds and settings.
    soundButton.setOutlined (true);
    soundButton.setTooltip ("Sound: pick the preview sound for Chords, Melody and Bass");
    soundButton.onClick = [this] { showSoundPanel(); };
    settingsButton.setOutlined (true);
    settingsButton.setTooltip ("Settings");
    settingsButton.onClick = [this] { showSettingsPanel(); };
    addAndMakeVisible (soundButton);
    addAndMakeVisible (settingsButton);
    midiLampHover.setTooltip ("MIDI out: lights up while the plugin sends notes");
    addAndMakeVisible (midiLampHover);

    // Melody row in the drums box (footer).
    melodyToggle.setTooltip ("Melody: a generated top line that follows the chords, key and time signature. Its notes show in the lane under the timeline");
    melodyToggle.onClick = [this] { processor.rebuildLayer(); refreshLayerButtons(); };
    melodyVolKnob.setDialSize (20.0f);
    melodyVolKnob.setDialOnly (true);
    melodyVolKnob.setTooltip ("Melody volume (the same fader as the Sound panel)");
    melodyMenuButton.setTooltip ("Melody settings: octave, busy, repeat, leaps, note length, variation");
    melodyMenuButton.onClick = [this] { showLayerPanel(); };
    melodyAmount.setTooltip ("New melody variation: Subtle, Medium or Wild. Each click makes a new line (and moves Busy, Repeat and Leaps by that much)");
    melodyAmount.onSelect = [this] (int index)
    {
        // A trigger, not a switch: pick the amount, make a new variation, flash green and be ready for the next click.
        if (auto* amount = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter ("LAYER_VARYAMT")))
            *amount = index;

        processor.apvts.getParameter ("LAYER_VARY")->setValueNotifyingHost (1.0f);
        processor.layerNewVariation();
        melodyAmount.flash (index);
        refreshLayerButtons();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &melodyToggle, &melodyVolKnob, &melodyMenuButton, &melodyAmount })
        addAndMakeVisible (*c);

    restButton.setOutlined (true);
    restButton.setSquare (true);
    restButton.setTooltip ("Add a rest (a silent block) after the selected chord, or at the end");
    restButton.onClick = [this] { timelineComponent.insertRest(); };
    addAndMakeVisible (restButton);

    generateCheckbox.setButtonText ("Generate");
    generateCheckbox.setBackdrop (true);
    generateCheckbox.setTooltip ("Generate progression: shows Subtle, Mid and Wild. Each click adds a varied copy of your chords after the last one (click again for a new one). Untick to hide the copy");
    generateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "GENERATE_ON", generateCheckbox);
    generateCheckbox.onClick = [this]
    {
        const bool on = generateCheckbox.getToggleState();
        bool changed = false;

        if (! on)
            changed = processor.hideGenerated();
        else if (! processor.hasGenerated())
            // The old copy comes back; if there never was one, a Mid copy is made so the timeline is not left empty.
            changed = processor.showGenerated() || processor.generateProgression (1);

        if (changed)
        {
            timelineComponent.clearSelection();
            timelineComponent.refreshFromModel();
            refreshHeaderTexts();
            refreshRhythmControls();
        }
        refreshGenerateControls();

        if (on && changed && processor.getLastGenerateAmount() >= 0)
            generateStrip.flash (processor.getLastGenerateAmount());
    };
    generateStrip.setIconStyle (1, homeUI::purple);
    generateStrip.setTooltip ("Subtle: one chord changes. Mid: about half of them. Wild: every chord. Click as often as you like: each click replaces the generated copy");
    generateStrip.onSelect = [this] (int index)
    {
        if (processor.generateProgression (index))
        {
            timelineComponent.clearSelection();
            timelineComponent.refreshFromModel();
            refreshHeaderTexts();
        }
        generateStrip.flash (index);
    };
    addAndMakeVisible (generateCheckbox);
    addChildComponent (generateStrip);

    timelineComponent.onEditGenerated = [this] (std::function<void (bool)> decide)
    {
        auto panel = std::make_unique<ConfirmPanel> ("Changing, moving or deleting generated chords turns them into normal chords. You can't re-roll them after that.",
                                                     "Edit anyway", std::move (decide));
        showPanel (std::move (panel), timelineComponent);
    };
    timelineComponent.onGeneratedAdopted = [this]
    {
        processor.adoptGenerated();
        timelineComponent.refreshFromModel();
        generateCheckbox.setToggleState (false, juce::sendNotificationSync);   // the copy is ordinary chords now: nothing to hide
        refreshGenerateControls();
    };

    notesViewButton.setOutlined (true);
    notesViewButton.setSquare (true);
    notesViewButton.setClickingTogglesState (true);
    notesViewButton.setToggleState (true, juce::dontSendNotification);   // the notes view is on by default
    notesViewButton.setTooltip ("Show the notes (a mini piano roll) instead of chord names");
    notesViewButton.onClick = [this] { timelineComponent.setNotesView (notesViewButton.getToggleState()); };
    addAndMakeVisible (notesViewButton);
    timelineComponent.getGlobalOctave = [this] { return processor.getEffectiveOctave(); };
    timelineComponent.onSeek = [this] (double beats) { processor.setStartMarker (beats); };
    timelineComponent.getStartMarker = [this] { return processor.getStartMarker(); };
    timelineComponent.setNotesView (true);
    addAndMakeVisible (timeSigChip);
    timeSigChip.setTooltip ("Time signature (sets the bar length)");
    timeSigChip.onClick = [this] { showTimeSigMenu(); };
    timeSigBox.onChange = [this] { timeSigChip.setLabel (timeSigBox.getText()); };

    timelineComponent.snapChoiceNames = { "1/16", "1/8", "1/4", "1/2", "Bar" };
    timelineComponent.getSnapChoice = [this] { return snapBox.getSelectedItemIndex(); };
    timelineComponent.onSnapChoice  = [this] (int index) { snapBox.setSelectedItemIndex (index, juce::sendNotificationSync); };
    timelineComponent.onApplyPlayback = [this] (progression::PlaybackField field, int choice, const std::vector<juce::Uuid>& scope)
    {
        processor.applyPlaybackField (field, choice, scope);
        timelineComponent.refreshFromModel();
        refreshPlaybackControls();
    };
    timelineComponent.onClearTimeline = [this]
    {
        processor.undoManager.beginNewTransaction ("Clear timeline");
        processor.undoManager.perform (new progression::ClearProgressionAction (processor.progression));
        processor.adoptGenerated();   // nothing left to vary: a hidden copy is forgotten too
        processor.forgetGroove();     // ...and the groove goes back to None
        setChoiceParam (processor.apvts, "GROOVE_STYLE", groove::noneIndex);
        currentGrooveName.clear();
        grooveGroup = -1;
        timelineComponent.clearSelection();
        timelineComponent.refreshFromModel();
        currentPresetName.clear();
        refreshHeaderTexts();
        refreshRhythmControls();
    };

    // ---- footer: voicing ----
    octaveStepper.setTooltip ("Octave shift: the selected chords, or every chord when none is selected (Up / Down arrow keys)");
    octaveStepper.onStep = [this] (int d)
    {
        if (! timelineComponent.getSelection().empty())
        {
            const auto& selection = timelineComponent.getSelection();
            const auto plan = processor.getSmoothPlan();
            double current = 0.0;
            for (int i = 0; i < processor.progression.size(); ++i)
                if (progression::layout::containsId (selection, processor.progression.getEvent (i).id))
                {
                    const auto event = processor.progression.getEvent (i);
                    current = event.octaveOffset + (! event.isVoicingModified() && static_cast<size_t> (i) < plan.size() ? plan[static_cast<size_t> (i)].octaveShift : 0);
                    break;
                }
            applyVoiceToSelection (progression::VoiceField::Octave, current + d);
        }
        else
            nudgeOctave (d);
    };
    addAndMakeVisible (octaveStepper);

    spreadStrip.setTooltips ({ "Close: notes stacked tight", "Open: drop-2 spread", "Wide: open, with a low root",
                               "Piano: low root under a close chord" });
    spreadStrip.onChange = [this] (int index)
    {
        if (! timelineComponent.getSelection().empty())
            applyVoiceToSelection (progression::VoiceField::Spread, index);
        else
            voicingBox.setSelectedItemIndex (index, juce::sendNotificationSync);
    };
    addAndMakeVisible (spreadStrip);

    bassSegments.setItems ({ "Root", "3rd", "5th", "7th" });
    bassSegments.setPadding (14.0f);
    bassSegments.setTooltip ("Bass note: the selected chords, or every chord when none is selected. Amber = chosen by Smooth voicing; "
                             "click one to set it yourself (the chord then leaves Smooth voicing). The 7th needs a 7th chord.");
    bassSegments.onChange = [this] (int index)
    {
        timelineComponent.touchSelection();
        processor.applyPlaybackField (progression::PlaybackField::Bass, index, timelineComponent.getSelection());
        timelineComponent.refreshFromModel();
        refreshPlaybackControls();
        refreshVoicingScope();
        refreshSmoothButton();
    };
    addAndMakeVisible (bassSegments);

    smoothToggle.setTooltip ("Smooth voicing: picks the bass note and octave of each chord so the chords stay close together "
                             "(a * marks the chords it changed). Amber = some chords are set by hand or by a groove. Right-click for more.");
    smoothToggle.onRightClick = [this] { showSmoothMenu(); };
    addAndMakeVisible (smoothToggle);

    smoothTab.setTooltip ("Smooth keys: when on, the chords you play with the keys, MIDI or pad clicks are voiced to stay close together, "
                          "so some may sound as inversions. Off: they always sound in root position. "
                          "(The Smooth voicing button in the footer is separate: it is for the chords on the timeline.)");
    addAndMakeVisible (smoothTab);

    // ---- footer: tempo and transport ----
    tempoBox.setTooltip ("Tempo: drag up / down to change (Shift = fine), double-click to type. The metronome icon opens the metronome");
    tempoBox.onMetronomeClick = [this] { showMetronomePanel(); };
    addAndMakeVisible (tempoBox);

    playStopButton.setRound (true);
    for (auto* button : { &restartButton, &loopCheckbox, &recordButton })
        button->setFlat (true);

    loopCheckbox.setClickingTogglesState (true);
    loopCheckbox.setTooltip ("Loop the timeline (L)");
    playStopButton.setTooltip ("Play / stop the timeline (Space)");
    restartButton.setTooltip ("Back to the start (Home)");

    for (auto* button : { &playStopButton, &restartButton, &loopCheckbox, &recordButton })
        addAndMakeVisible (*button);

    recordButton.setTooltip ("Record: press a chord key (or play MIDI) and hold it as long as you want the chord to last; the next press follows on. Hold 0 for a rest. Space stops.");
    recordButton.onClick = [this]
    {
        if (processor.isRecording()) processor.stopRecording(); else processor.startRecording();
        timelineComponent.setRecording (processor.isRecording());
    };
    playStopButton.onClick = [this]
    {
        if (processor.isRecording()) { processor.stopRecording(); timelineComponent.setRecording (false); return; }
        processor.setSequencePlaying (! processor.isSequenceRunning());
    };
    restartButton.onClick = [this] { processor.restartSequencer(); };

    // ---- footer: output and feel ----
    for (auto* knob : { &velocityKnob, &previewKnob, &humanizeTimeKnob, &humanizeVelKnob })
        addAndMakeVisible (*knob);

    velocityKnob.setCaption ("Vel");
    previewKnob.setCaption ("Prev");
    previewKnob.setTextTint (homeUI::cyan);   // the one knob that is a volume: its name and amount in cyan
    humanizeTimeKnob.setCaption ("Hum");
    humanizeVelKnob.setCaption ("Var");
    for (auto* knob : { &velocityKnob, &previewKnob, &humanizeTimeKnob, &humanizeVelKnob })
        knob->setDialSize (22.0f);

    velocityKnob.setTooltip ("Velocity of the chords you play and of new chords");
    previewKnob.setTooltip ("Level of the built-in preview sound");
    humanizeTimeKnob.setTooltip ("Random timing looseness, in milliseconds");
    humanizeVelKnob.setTooltip ("Random velocity variation, in percent");
    humanizeTimeKnob.valueText = [] (double v) { return juce::String (v, 1) + " ms"; };
    humanizeVelKnob.valueText  = [] (double v) { return juce::String (v, 1) + " %"; };
    velocityKnob.valueText = [] (double v) { return juce::String (static_cast<int> (v)); };
    previewKnob.valueText  = [] (double v) { return juce::String (v, 1) + " dB"; };

    addAndMakeVisible (timelineComponent);
    timelineComponent.makeEventFromSlot = [this] (int slot, progression::ChordEvent& out)
    {
        return processor.makeEventFromSlot (slot, out);
    };

    keyAttachment          = std::make_unique<ComboBoxAttachment> (processor.apvts, "KEY", keyBox);
    scaleAttachment        = std::make_unique<ComboBoxAttachment> (processor.apvts, "SCALE", scaleBox);
    timeSigAttachment      = std::make_unique<ComboBoxAttachment> (processor.apvts, "TIME_SIG", timeSigBox);
    snapAttachment         = std::make_unique<ComboBoxAttachment> (processor.apvts, "SNAP", snapBox);
    voicingAttachment      = std::make_unique<ComboBoxAttachment> (processor.apvts, "VOICING", voicingBox);
    velocityAttachment     = std::make_unique<SliderAttachment> (processor.apvts, "VELOCITY", velocityKnob);
    previewGainAttachment  = std::make_unique<SliderAttachment> (processor.apvts, "PREVIEW_GAIN", previewKnob);
    humanizeTimeAttachment = std::make_unique<SliderAttachment> (processor.apvts, "HUMANIZE_TIME", humanizeTimeKnob);
    humanizeVelAttachment  = std::make_unique<SliderAttachment> (processor.apvts, "HUMANIZE_VEL", humanizeVelKnob);
    drumsOnAttachment      = std::make_unique<ButtonAttachment> (processor.apvts, "DRUMS_ON", drumsToggle);
    drumVolAttachment      = std::make_unique<SliderAttachment> (processor.apvts, "DRUM_VOL", drumVolKnob);
    melodyOnAttachment     = std::make_unique<ButtonAttachment> (processor.apvts, "LAYER_ON", melodyToggle);
    melodyVolAttachment    = std::make_unique<SliderAttachment> (processor.apvts, "SOUND_MELODY_VOL", melodyVolKnob);   // the same fader as the Sound panel's MELODY row
    autoInversionAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "AUTO_INVERSION", smoothToggle);
    autoInversionTabAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "KEYS_SMOOTH", smoothTab);
    smoothToggle.onClick = [this] { timelineComponent.repaint(); playbackSignature.fill (-9); refreshPlaybackControls(); voiceSignature.fill (-999); refreshVoicingScope(); refreshSmoothButton(); };
    loopAttachment         = std::make_unique<ButtonAttachment> (processor.apvts, "LOOP_ENABLED", loopCheckbox);
    hintsAttachment        = std::make_unique<ButtonAttachment> (processor.apvts, "HINTS", hintsCheckbox);

    // Rhythm / Bass / Arp / Gate apply to the selected chords, or to all of them
    // when nothing is selected. They are driven by hand rather than by
    // attachments, because with a selection they must not touch the parameters.
    using Field = progression::PlaybackField;
    rhythmBox.onChange  = [this] { playbackBoxChanged (Field::Rhythm, rhythmBox); };
    bassBox.onChange    = [this] { playbackBoxChanged (Field::Bass, bassBox); };
    arpModeBox.onChange = [this] { playbackBoxChanged (Field::ArpMode, arpModeBox); };
    arpRateBox.onChange = [this] { playbackBoxChanged (Field::ArpRate, arpRateBox); };
    gateBox.onChange    = [this] { playbackBoxChanged (Field::Gate, gateBox); };

    for (auto* box : { &rhythmBox, &bassBox, &arpModeBox, &arpRateBox, &gateBox })
        box->setTextWhenNothingSelected ("Mixed");

    timelineComponent.getDimAmount = [this] { return processor.apvts.getRawParameterValue ("SELECT_DIM")->load() * 0.01f; };
    timelineComponent.getAutoDeselectSeconds = [this]
    {
        if (processor.apvts.getRawParameterValue ("AUTO_DESEL_OFF")->load() >= 0.5f)
            return 0.0;
        return static_cast<double> (processor.apvts.getRawParameterValue ("AUTO_DESEL_SECS")->load());
    };
    timelineComponent.onSelectionChanged = [this] { refreshPlaybackControls(); refreshVoicingScope(); };

    processor.apvts.addParameterListener ("KEY", this);
    processor.apvts.addParameterListener ("SCALE", this);
    processor.apvts.addParameterListener ("NOTE_SPELLING", this);

    timeSigChip.setLabel (timeSigBox.getText());
    timeSigChip.toFront (false);   // above the timeline they overlap
    clearButton.toFront (false);
    generateCheckbox.toFront (false);
    generateStrip.toFront (false);
    refreshGenerateControls();
    notesViewButton.toFront (false);
    restButton.toFront (false);
    refreshChordCards();
    refreshPlaybackControls();
    refreshHeaderTexts();
    refreshRhythmControls();

    // Clicking a control must not steal keyboard focus from the editor, or
    // the chord keys go dead until the next click on the background.
    for (auto* child : getChildren())
        child->setWantsKeyboardFocus (false);

    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, 1600, 800);
    setSize (defaultWidth, defaultHeight);

    startTimerHz (30);
}

HomeChordsAudioProcessorEditor::~HomeChordsAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
    processor.apvts.removeParameterListener ("KEY", this);
    processor.apvts.removeParameterListener ("SCALE", this);
    processor.apvts.removeParameterListener ("NOTE_SPELLING", this);
    releaseAllHeldSlots();
    releaseAllMouseSlots();
}

void HomeChordsAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (10, 8);

    auto header = area.removeFromTop (34);
    area.removeFromTop (4);
    auto chordRow = area.removeFromTop (74);
    area.removeFromTop (5);
    auto styleRow = area.removeFromTop (34);
    area.removeFromTop (5);
    auto footer = area.removeFromBottom (74);
    area.removeFromBottom (5);
    auto timelineArea = area;   // whatever's left

    dividers.clear();
    arpDividers.clear();

    const auto addDivider = [] (std::vector<juce::Rectangle<float>>& list, int x, const juce::Rectangle<int>& box)
    {
        list.push_back (juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (box.getY() + 7), 1.0f,
                                                static_cast<float> (box.getHeight() - 14)));
    };

    // ---- header: brand, lamp ........ [key | scale] [export | drag] ----
    {
        auto row = header.withSizeKeepingCentre (header.getWidth(), 30);

        auto exportDrag = row.removeFromRight (232);
        exportDragBox = exportDrag.toFloat();
        row.removeFromRight (8);
        auto keyScale = row.removeFromRight (242);
        keyScaleBox = keyScale.toFloat();
        row.removeFromRight (12);
        lampBounds = row.removeFromRight (74).toFloat();
        brandBounds = header.withRight (row.getRight()).toFloat();

        // Right of the brand name: settings (gear) and the sound picker.
        {
            auto strip = row.withTrimmedLeft (216);
            settingsButton.setBounds (strip.removeFromLeft (30));
            strip.removeFromLeft (6);
            soundButton.setBounds (strip.removeFromLeft (84));
        }

        // The green MIDI-out dot sits right next to the Sound button (no text: hover says what it is).
        lampBounds = juce::Rectangle<float> (static_cast<float> (soundButton.getRight()) + 9.0f, static_cast<float> (soundButton.getBounds().getCentreY()) - 3.0f, 6.0f, 6.0f);
        midiLampHover.setBounds (lampBounds.getSmallestIntegerContainer().expanded (6));

        auto in = keyScale.reduced (3, 1);
        keyStepper.setBounds (in.removeFromLeft (84));
        addDivider (dividers, in.getX(), keyScale);
        in.removeFromLeft (1);
        scaleStepper.setBounds (in);

        in = exportDrag.reduced (3, 1);
        copyButton.setBounds (in.removeFromLeft (28));
        exportButton.setBounds (in.removeFromLeft (86));
        addDivider (dividers, in.getX(), exportDrag);
        in.removeFromLeft (1);
        dragTile.setBounds (in);
    }

    // ---- chord row ----
    const int shownCount = juce::jlimit (1, musictheory::maxDiatonicSlots, currentSlotCount);
    smoothTab.setBounds (chordRow.getX() - 3, chordRow.getY(), 28, chordRow.getHeight());   // 3 px further left than before (the cards stay put)
    chordRow.removeFromLeft (28);
    const int cardWidth = chordRow.getWidth() / shownCount;

    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        auto& card = chordCards[static_cast<size_t> (i)];
        const bool shown = i < shownCount;
        card.setVisible (shown);

        if (shown)
        {
            const int x = chordRow.getX() + i * cardWidth;
            const int width = (i == shownCount - 1) ? (chordRow.getRight() - x) : cardWidth;
            card.setBounds (x, chordRow.getY(), width, chordRow.getHeight());
        }
    }

    // ---- timeline ----
    // The time signature floats over the top-right of the timeline, in line with the ruler: a square-cornered cell
    // with the rest / notes / clear buttons in a row under it, all the same width and height.
    timelineComponent.setBounds (timelineArea);
    {
        constexpr int buttonW = 28, buttonH = 22, gap = 3;
        const int stripW = 3 * buttonW + 2 * gap;
        const int stripX = timelineArea.getRight() - stripW - 4;
        timeSigChip.setBounds (stripX, timelineArea.getY() + 3, stripW, buttonH);
        const int stripY = timelineArea.getY() + 3 + buttonH + 3;
        restButton.setBounds (stripX, stripY, buttonW, buttonH);
        notesViewButton.setBounds (stripX + buttonW + gap, stripY, buttonW, buttonH);
        clearButton.setBounds (stripX + 2 * (buttonW + gap), stripY, buttonW, buttonH);
        generateCheckbox.setBounds (stripX, stripY + buttonH + 2, stripW, 18);   // fits the shortest window (about 97 px of timeline)
        generateStrip.setBounds (stripX, stripY + buttonH + 2 + 18 + 2, stripW, buttonH);
    }

    // ---- style row: [scope | rhythm | arp ...]   [groove | wand]  [preset | save | dice] ----
    styleRowBounds = styleRow;
    layoutStyleRow();

    // ---- footer: [voicing]   tempo + transport   [output] [feel] ----
    {
        // The play button sits exactly on the footer's centre line. Left of it: tempo + restart;
        // right of it: loop + record. The voicing and drum boxes take what is left on each side.
        constexpr int gap = 8, leftReach = 21 + 8 + 26 + 8 + 80, rightReach = 21 + 8 + 26 + 8 + 26;
        const int cx = footer.getCentreX();
        const auto centre = juce::Rectangle<int> (cx - leftReach, footer.getY(), leftReach + rightReach, footer.getHeight());
        const auto left = juce::Rectangle<int> (footer.getX(), footer.getY(), centre.getX() - gap - footer.getX(), footer.getHeight());
        auto right = juce::Rectangle<int> (centre.getRight() + gap, footer.getY(), footer.getRight() - centre.getRight() - gap, footer.getHeight());

        // Voicing: octave + spread glyphs, bass + smooth (an icon).
        voicingBoxBounds = left.toFloat();
        auto in = left.reduced (10, 9);
        auto row1 = in.removeFromTop (26);
        in.removeFromTop (4);
        auto row2 = in.removeFromTop (26);

        constexpr int labelColumn = 30;
        octLabelBounds = row1.removeFromLeft (labelColumn).toFloat();
        octaveStepper.setBounds (row1.removeFromLeft (92));
        addDivider (dividers, row1.getX() + 3, row1.translated (0, -2).withHeight (30));
        row1.removeFromLeft (8);
        spreadStrip.setBounds (row1);

        bassLabelBounds = row2.removeFromLeft (labelColumn).toFloat();
        smoothToggle.setBounds (row2.removeFromRight (34));
        addDivider (dividers, row2.getRight() - 4, row2.translated (0, -2).withHeight (30));
        row2.removeFromRight (8);
        bassSegments.setBounds (row2);

        // Transport: the play button is on the centre line.
        {
            const int cy = centre.getCentreY();
            playStopButton.setBounds (cx - 24, cy - 24, 48, 48);
            restartButton.setBounds (cx - 21 - 8 - 26, cy - 14, 26, 28);
            tempoBox.setBounds (cx - 21 - 8 - 26 - 8 - 80, cy - 13, 80, 26);
            loopCheckbox.setBounds (cx + 21 + 8, cy - 14, 26, 28);
            recordButton.setBounds (cx + 21 + 8 + 26 + 8, cy - 14, 26, 28);
        }

        // Right side: the drum loop box, then one compact box with the four dials (2 x 2).
        constexpr int dialsWidth = 140;
        const auto dialsBox = right.removeFromRight (dialsWidth);
        right.removeFromRight (6);
        const auto drumsBox = right;
        outputBoxBounds = dialsBox.toFloat();
        feelBoxBounds = {};
        drumsBoxBounds = drumsBox.toFloat();

        {
            auto inner = dialsBox.reduced (9, 7);
            auto top = inner.removeFromTop (inner.getHeight() / 2);
            const int w = inner.getWidth() / 2;
            velocityKnob.setBounds (top.removeFromLeft (w));
            humanizeTimeKnob.setBounds (top);
            previewKnob.setBounds (inner.removeFromLeft (w));
            humanizeVelKnob.setBounds (inner);
        }

        {
            // Two rows with the same shape: [button] [stepper] [knob] [options].
            auto inner = drumsBox.reduced (7, 6);
            const int rowHeight = (inner.getHeight() - 4) / 2;

            const auto layRow = [&] (juce::Rectangle<int> row, juce::Component& toggle, juce::Component& stepper,
                                     juce::Component& knob, juce::Component& menu)
            {
                menu.setBounds (row.removeFromRight (16));
                knob.setBounds (row.removeFromRight (24).withSizeKeepingCentre (22, 22));
                row.removeFromRight (2);
                toggle.setBounds (row.removeFromLeft (juce::jmin (70, row.getWidth() / 2)));
                row.removeFromLeft (4);
                stepper.setBounds (row);
            };

            layRow (inner.removeFromTop (rowHeight), drumsToggle, drumPatternStepper, drumVolKnob, drumsMenuButton);
            inner.removeFromTop (4);
            {
                // Melody: [button] [new variation] [Subtle | Medium | Wild] [knob] [options]
                auto row = inner.removeFromTop (rowHeight);
                melodyMenuButton.setBounds (row.removeFromRight (16));
                melodyVolKnob.setBounds (row.removeFromRight (24).withSizeKeepingCentre (22, 22));
                row.removeFromRight (2);
                melodyToggle.setBounds (row.removeFromLeft (juce::jmin (70, row.getWidth() / 2)));
                row.removeFromLeft (4);
                melodyAmount.setBounds (row);
            }
        }
    }
}

void HomeChordsAudioProcessorEditor::layoutStyleRow()
{
    auto styleRow = styleRowBounds;

    if (styleRow.isEmpty())
        return;

    const bool arp = arpControlsShown;
    const int presetStepperW = 146;   // Presets and Groove are the same size
    const int grooveStepperW = 146;

    const int presetW = 3 + presetStepperW + 1 + 28 + 16 + 3;
    const int grooveW = 3 + grooveStepperW + 1 + 28 + 16 + 3;
    const int leftW = 3 + 88 + 1 + 288 + (arp ? 24 : 0) + 3;

    const auto addDivider = [] (std::vector<juce::Rectangle<float>>& list, int x, const juce::Rectangle<int>& box)
    {
        list.push_back (juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (box.getY() + 7), 1.0f,
                                                static_cast<float> (box.getHeight() - 14)));
    };

    // Rebuild the dividers that belong to this row (the others are added in resized()).
    dividers.erase (std::remove_if (dividers.begin(), dividers.end(),
                                    [&] (const juce::Rectangle<float>& d) { return d.getY() >= static_cast<float> (styleRow.getY()) && d.getBottom() <= static_cast<float> (styleRow.getBottom()); }),
                    dividers.end());
    arpDividers.clear();

    auto rightBox = styleRow.removeFromRight (presetW);
    styleRightBox = rightBox.toFloat();
    styleRow.removeFromRight (6);
    auto grooveBox = styleRow.removeFromRight (grooveW);
    grooveBoxBounds = grooveBox.toFloat();
    auto leftBox = styleRow.removeFromLeft (leftW);
    styleLeftBox = leftBox.toFloat();

    auto in = leftBox.reduced (3, 1);
    scopeLabelBounds = in.removeFromLeft (88).toFloat().withTrimmedLeft (10.0f);
    addDivider (dividers, in.getX(), leftBox);
    in.removeFromLeft (1);
    rhythmSegments.setBounds (in.removeFromLeft (288));

    arpMenuButton.setBounds (in.removeFromLeft (24));

    auto gin = grooveBox.reduced (3, 1);
    grooveMenuButton.setBounds (gin.removeFromRight (16));
    grooveApplyButton.setBounds (gin.removeFromRight (28));
    addDivider (dividers, gin.getRight(), grooveBox);
    gin.removeFromRight (1);
    grooveStepper.setBounds (gin);

    auto pin = rightBox.reduced (3, 1);
    diceMenuButton.setBounds (pin.removeFromRight (16));
    diceButton.setBounds (pin.removeFromRight (28));
    addDivider (dividers, pin.getRight(), rightBox);
    pin.removeFromRight (1);
    presetStepper.setBounds (pin);

    repaint();
}

void HomeChordsAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (homeUI::chassis);

    auto faceBounds = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (homeUI::face);
    g.fillRoundedRectangle (faceBounds, 8.0f);
    g.setColour (homeUI::faceEdge);
    g.drawRoundedRectangle (faceBounds, 8.0f, 1.2f);

    // Compact one-line brand.
    if (! brandBounds.isEmpty())
    {
        const auto titleFont = homeUI::font (19.0f);
        g.setFont (titleFont);
        const juce::String head ("Home-"), tail ("Chords");
        const float headWidth = juce::TextLayout::getStringWidth (titleFont, head);
        const float tailWidth = juce::TextLayout::getStringWidth (titleFont, tail);
        const auto line = brandBounds;

        g.setColour (juce::Colours::white);
        g.drawText (head, line.withWidth (headWidth + 2.0f), juce::Justification::centredLeft, false);
        g.setColour (homeUI::cyan);
        g.drawText (tail, line.withX (line.getX() + headWidth).withWidth (tailWidth + 6.0f), juce::Justification::centredLeft, false);

        g.setColour (juce::Colours::white.withAlpha (0.4f));
        homeUI::drawTrackedText (g, "DUBTACH DSP", line.getX() + headWidth + tailWidth + 10.0f, line.getCentreY() - 6.0f, 11.0f, 70.0f, 7.5f);
    }

    if (! lampBounds.isEmpty())
        homeUI::drawLamp (g, lampBounds, {}, homeUI::green, processor.getMidiActivity(), false);

    // One box style for every group.
    for (const auto& box : { keyScaleBox, exportDragBox, styleLeftBox, grooveBoxBounds, styleRightBox, voicingBoxBounds, drumsBoxBounds, outputBoxBounds, feelBoxBounds })
        if (! box.isEmpty())
            homeUI::drawBox (g, box);

    for (const auto& d : dividers)
        homeUI::drawDivider (g, d.getX(), d.getY(), d.getBottom());

    if (arpControlsShown)
        for (const auto& d : arpDividers)
            homeUI::drawDivider (g, d.getX(), d.getY(), d.getBottom());

    // Style box: what the rhythm and bass controls apply to.
    if (! scopeLabelBounds.isEmpty())
    {
        const bool allChords = scopeLabel == "ALL CHORDS";
        const auto& shortLabel = scopeLabel;
        homeUI::drawLabel (g, shortLabel, scopeLabelBounds, juce::Justification::centredLeft, allChords ? homeUI::labelInk : homeUI::cyan);
    }

    // The drum box glows amber while the drum loop is on.
    if (drumsToggle.getToggleState() && ! drumsBoxBounds.isEmpty())
    {
        g.setColour (homeUI::amber.withAlpha (0.45f));
        g.drawRoundedRectangle (drumsBoxBounds.reduced (0.5f), 8.0f, 1.0f);
    }

    // Footer row labels (the group boxes carry no titles).
    if (! octLabelBounds.isEmpty())
    {
        homeUI::drawLabel (g, "Oct", octLabelBounds);
        homeUI::drawLabel (g, "Bass", bassLabelBounds);
    }
}

bool HomeChordsAudioProcessorEditor::keyStateChanged (bool /*isKeyDown*/)
{
    const auto mode = static_cast<int> (processor.apvts.getRawParameterValue ("KEYBOARD_MODE")->load());
    // 0 = Letters, 1 = Numbers, 2 = Both. The numpad belongs to the number modes.

    // Ctrl/Cmd/Alt combos are editing shortcuts (undo, select all, ...), never chords.
    const auto mods = juce::ModifierKeys::currentModifiers;
    const bool chordKeysSuppressed = mods.isCommandDown() || mods.isAltDown() || mods.isCtrlDown();

    bool handledAny = false;

    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        bool down = false;

        if (! chordKeysSuppressed)
        {
            if (mode == 0 || mode == 2)
                down = down || juce::KeyPress::isKeyCurrentlyDown (trackedLetterKeyCodes[i]);
            if (mode == 1 || mode == 2)
                down = down || juce::KeyPress::isKeyCurrentlyDown (trackedNumberKeyCodes[i])
                            || juce::KeyPress::isKeyCurrentlyDown (trackedNumpadKeyCodes[i]);
        }

        if (down != keyHeldState[static_cast<size_t> (i)])
        {
            keyHeldState[static_cast<size_t> (i)] = down;
            processor.setChordSlotHeld (i, down);
            handledAny = true;
        }
    }

    return handledAny;
}

void HomeChordsAudioProcessorEditor::playbackBoxChanged (progression::PlaybackField field, juce::ComboBox& box)
{
    if (syncingPlaybackBoxes || box.getSelectedItemIndex() < 0)
        return;

    timelineComponent.touchSelection();
    processor.applyPlaybackField (field, box.getSelectedItemIndex(), timelineComponent.getSelection());
    timelineComponent.refreshFromModel();
    refreshPlaybackControls();
}

void HomeChordsAudioProcessorEditor::refreshPlaybackControls()
{
    using Field = progression::PlaybackField;
    constexpr Field fields[] = { Field::Rhythm, Field::Bass, Field::ArpMode, Field::ArpRate, Field::Gate };

    // The scope: the selected chords, or every chord when none is selected.
    const auto& selection = timelineComponent.getSelection();
    int values[5] = { -2, -2, -2, -2, -2 };   // -2: no chords yet, -1: mixed
    int inScope = 0;
    bool anyArpeggio = false;

    // Bass: what each chord really has. A chord left to Smooth voicing shows the bass note Smooth picked (amber).
    const bool smoothOn = processor.apvts.getRawParameterValue ("AUTO_INVERSION")->load() >= 0.5f;
    const auto plan = processor.getSmoothPlan();
    bool allSmoothPicked = true, anySeventh = false;

    for (int i = 0; i < processor.progression.size(); ++i)
    {
        const auto event = processor.progression.getEvent (i);

        if (! selection.empty() && ! progression::layout::containsId (selection, event.id))
            continue;

        ++inScope;
        anyArpeggio = anyArpeggio || event.rhythm == progression::RhythmPattern::Arpeggio;

        const bool hasSeventh = event.extension == musictheory::Extension::MinorSeventh || event.extension == musictheory::Extension::MajorSeventh;
        anySeventh = anySeventh || (hasSeventh && ! event.rest);

        for (int f = 0; f < 5; ++f)
        {
            int choice = progression::fieldChoice (event, fields[f]);

            if (f == 1)
            {
                const bool smoothPicks = ! event.isVoicingModified();
                allSmoothPicked = allSmoothPicked && smoothPicks && smoothOn;
                if (smoothPicks)
                    choice = smoothOn && static_cast<size_t> (i) < plan.size() ? plan[static_cast<size_t> (i)].inversion : 0;
            }

            values[f] = (values[f] == -2) ? choice : (values[f] == choice ? choice : -1);
        }
    }

    if (inScope == 0)   // nothing to show yet
    {
        static constexpr const char* ids[] = { "RHYTHM", "BASS_MODE", "ARP_DIR", "ARP_RATE", "GATE" };

        for (int f = 0; f < 5; ++f)
            values[f] = static_cast<int> (processor.apvts.getRawParameterValue (ids[f])->load());

        values[1] = 4;   // new chords leave the bass to Smooth voicing: nothing lit
        allSmoothPicked = false;
        anyArpeggio = values[0] == static_cast<int> (progression::RhythmPattern::Arpeggio);
    }

    std::array<int, 10> signature { values[0], values[1], values[2], values[3], values[4], anyArpeggio ? 1 : 0,
                                    static_cast<int> (selection.size()), inScope > 0 ? 1 : 0,
                                    (allSmoothPicked ? 1 : 0) | (anySeventh ? 2 : 0), 0 };

    if (signature == playbackSignature)
        return;

    playbackSignature = signature;

    {
        const juce::ScopedValueSetter<bool> guard (syncingPlaybackBoxes, true);
        homeUI::StepperBox* boxes[] = { &rhythmBox, &bassBox, &arpModeBox, &arpRateBox, &gateBox };

        for (int f = 0; f < 5; ++f)
            boxes[f]->setSelectedItemIndex (values[f], juce::dontSendNotification);   // -1 shows "Mixed"
    }

    // The segmented controls mirror the hidden boxes.
    {
        const int rhythm = rhythmBox.getSelectedItemIndex();
        rhythmSegments.setSelected (rhythm < 0                                                                 ? 0   // the chords differ: "Mixed"
                                  : rhythm == static_cast<int> (progression::RhythmPattern::Sustained) ? 1
                                  : rhythm == static_cast<int> (progression::RhythmPattern::Strum)     ? 2
                                  : rhythm == static_cast<int> (progression::RhythmPattern::Arpeggio)  ? 3 : -1);
        bassSegments.setSelected (bassBox.getSelectedItemIndex() >= 4 ? -1 : bassBox.getSelectedItemIndex());
        bassSegments.setAccent (allSmoothPicked ? homeUI::amber : homeUI::cyan);
        bassSegments.setItemEnabled (3, anySeventh);
    }

    // Arpeggio direction, speed and gate only mean something for Arpeggio rhythm.
    const bool arpWasShown = arpControlsShown;
    arpControlsShown = anyArpeggio;
    arpMenuButton.setVisible (anyArpeggio);

    if (arpWasShown != anyArpeggio)
        layoutStyleRow();

    scopeLabel = selection.empty() ? "ALL CHORDS"
                                   : juce::String (selection.size()) + " SELECTED";
    repaint (styleLeftBox.getSmallestIntegerContainer());
}

void HomeChordsAudioProcessorEditor::performUndo()
{
    processor.undoManager.undo();
    timelineComponent.refreshFromModel();
    refreshChordCards();
}

void HomeChordsAudioProcessorEditor::performRedo()
{
    processor.undoManager.redo();
    timelineComponent.refreshFromModel();
    refreshChordCards();
}

bool HomeChordsAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const bool command = mods.isCommandDown() || mods.isCtrlDown();
    const bool shift = mods.isShiftDown();

    if (command)
    {
        if (key.isKeyCode (juce::KeyPress::spaceKey))
        {
            // Ctrl+Space: forget the start marker and play from the very beginning.
            if (processor.isRecording())
            {
                processor.stopRecording();
                timelineComponent.setRecording (false);
            }

            processor.playFromStart();
            return true;
        }

        if (isLetter (key, 'Z'))  { if (shift) performRedo(); else performUndo(); return true; }
        if (isLetter (key, 'Y'))  { performRedo(); return true; }
        if (isLetter (key, 'A'))  { timelineComponent.selectAll(); return true; }
        if (isLetter (key, 'D'))  { timelineComponent.duplicateSelected(); return true; }
        if (isLetter (key, 'C'))  { timelineComponent.copySelected(); return true; }
        if (isLetter (key, 'V'))  { timelineComponent.pasteAtEnd(); return true; }
        if (isLetter (key, 'X'))  { timelineComponent.copySelected(); timelineComponent.deleteSelected(); return true; }
        return false;
    }

    if (mods.isAltDown())
        return false;

    if (key == juce::KeyPress::spaceKey)
    {
        if (processor.isRecording())
        {
            processor.stopRecording();
            timelineComponent.setRecording (false);
            return true;
        }

        processor.setSequencePlaying (! processor.isSequenceRunning());
        return true;
    }

    if (key == juce::KeyPress::homeKey)
    {
        processor.restartSequencer();
        return true;
    }

    // R or F5: record on / off (the same as the Record button).
    if (isLetter (key, 'R') || key == juce::KeyPress::F5Key)
    {
        recordButton.onClick();
        return true;
    }

    if (isLetter (key, 'L'))
    {
        loopCheckbox.setToggleState (! loopCheckbox.getToggleState(), juce::sendNotificationSync);
        return true;
    }

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        timelineComponent.deleteSelected();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        timelineComponent.clearSelection();
        return true;
    }

    // 0 / numpad 0: the selected chords become rests; pressed again on rests they come back (nothing selected: nothing happens).
    if (! shift && (key.getKeyCode() == '0' || key.getKeyCode() == juce::KeyPress::numberPad0))
    {
        if (! processor.isRecording())   // while recording, holding 0 records a rest instead
            timelineComponent.toggleSelectedRest();
        return true;
    }

    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::rightKey))
    {
        const double step = shift ? processor.getBeatsPerBar() : timelineComponent.getSnapBeats();
        timelineComponent.nudgeSelected (key.isKeyCode (juce::KeyPress::leftKey) ? -step : step);
        return true;
    }

    if (key.isKeyCode (juce::KeyPress::upKey))   { nudgeOctave (1);  return true; }
    if (key.isKeyCode (juce::KeyPress::downKey)) { nudgeOctave (-1); return true; }

    return false;
}

void HomeChordsAudioProcessorEditor::visibilityChanged()
{
    if (isVisible())
    {
        grabKeyboardFocus();
    }
    else
    {
        releaseAllHeldSlots();
        releaseAllMouseSlots();
    }
}

void HomeChordsAudioProcessorEditor::mouseDown (const juce::MouseEvent&)
{
    grabKeyboardFocus();
}

void HomeChordsAudioProcessorEditor::refreshGenerateControls()
{
    const bool on = generateCheckbox.getToggleState();
    if (generateStrip.isVisible() != on)
        generateStrip.setVisible (on);
}

void HomeChordsAudioProcessorEditor::timerCallback()
{
    // The Sound button turns amber (like the S buttons) while a Solo is on: that is why some sounds are not heard.
    {
        bool anySolo = false;
        for (const char* id : { "SOUND_CHORDS_SOLO", "SOUND_MELODY_SOLO", "SOUND_BASS_SOLO", "SOUND_DRUMS_SOLO" })
            anySolo = anySolo || processor.apvts.getRawParameterValue (id)->load() >= 0.5f;

        if (anySolo != soloShown)
        {
            soloShown = anySolo;
            soundButton.setHighlight (anySolo ? juce::Colour (0xffffc83d) : juce::Colour (0x00000000));
            soundButton.setTooltip (anySolo ? "Sound: a Solo is on, so you only hear the soloed sounds (open Sound and click S again to turn it off)"
                                            : "Sound: pick the preview sound for Chords, Melody and Bass");
        }
    }

    refreshGenerateControls();   // follows the box also when it changed by host automation, loading or Reset all
    refreshVoicingScope();

    // The notes drawn in the timeline depend on Smooth voicing, Octave and the voicing style: redraw the moment
    // any of them changes (not only when a chord is clicked).
    {
        const int sig = (processor.apvts.getRawParameterValue ("AUTO_INVERSION")->load() >= 0.5f ? 1 : 0)
                        | ((processor.getEffectiveOctave() + 16) << 1)
                        | (static_cast<int> (processor.getVoicingStyle()) << 8)
                        | (static_cast<int> (processor.progression.getRevision() & 0xffff) << 12);

        if (sig != lastVoicingSig)
        {
            lastVoicingSig = sig;
            timelineComponent.repaint();
            refreshPlaybackControls();
            voiceSignature.fill (-999);
            refreshVoicingScope();
            refreshSmoothButton();
        }
    }

    if (chordsNeedRefresh.exchange (false, std::memory_order_relaxed))
        refreshChordCards();

    if (! hasKeyboardFocus (true))
        releaseAllHeldSlots();

    const auto activeMask = processor.getActiveSlotMask();

    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        const bool active = (activeMask & (1u << static_cast<unsigned> (i))) != 0;
        auto& amount = litAmount[static_cast<size_t> (i)];
        amount = active ? 1.0f : amount * 0.80f;
        chordCards[static_cast<size_t> (i)].setLitAmount (amount);
    }

    // Drain the "pressed since last tick" slots so the hints can follow them.
    const auto triggered = processor.consumeTriggeredSlots();
    processor.recordTick (triggered, activeMask,
                          processor.isRecording() && (juce::KeyPress::isKeyCurrentlyDown ('0') || juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::numberPad0)));
    if (processor.layerOutOfDate())
        processor.rebuildLayer();
    refreshLayerButtons();
    recordButton.setToggleState (processor.isRecording(), juce::dontSendNotification);
    timelineComponent.setRecording (processor.isRecording());


    // The loop always spans exactly the chords, whatever changed them (an edit,
    // undo, a preset): refit it once the gesture that changed things is over.
    const auto revision = processor.progression.getRevision();
    if (revision != lastLoopCheckRevision && ! timelineComponent.isInteracting())
    {
        lastLoopCheckRevision = revision;
        processor.fitLoopToProgression();
    }


    refreshPlaybackControls();

    playStopButton.setIcon (processor.isSequenceRunning() ? homeUI::IconButton::Icon::stop : homeUI::IconButton::Icon::play);

    // Things the timeline needs from parameters (cheap; the setters only
    // repaint on an actual change).
    timelineComponent.setSnapBeats (snapBeatsFromParam());
    timelineComponent.setBeatsPerBar (processor.getBeatsPerBar());
    timelineComponent.setUseFlats (processor.shouldSpellWithFlats());

    const bool hasProgression = ! processor.progression.isEmpty();
    exportButton.setEnabled (hasProgression);
    saveButton.setEnabled (hasProgression);
    clearButton.setEnabled (hasProgression);
    dragTile.setActive (hasProgression);
    copyButton.setActive (hasProgression);
    refreshHeaderTexts();

    refreshRhythmControls();
    updateHints (triggered, activeMask);

    repaint (lampBounds.getSmallestIntegerContainer().expanded (6));
}

void HomeChordsAudioProcessorEditor::parameterChanged (const juce::String& parameterID, float newValue)
{
    juce::ignoreUnused (parameterID, newValue);
    // apvts.Listener callbacks can arrive off the message thread (host
    // automation), so this just raises a flag -- the actual rebuild
    // happens in timerCallback() on the message thread.
    chordsNeedRefresh.store (true, std::memory_order_relaxed);
}

void HomeChordsAudioProcessorEditor::refreshChordCards()
{
    const auto chords = processor.getCurrentDiatonicChords();
    currentSlotCount = juce::jlimit (1, musictheory::maxDiatonicSlots, static_cast<int> (chords.size()));

    const auto mode = static_cast<int> (processor.apvts.getRawParameterValue ("KEYBOARD_MODE")->load());
    const auto& caps = (mode == 1) ? numberKeyCaps : letterKeyCaps;   // Numbers-only shows digits; Letters/Both show letters

    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        auto& card = chordCards[static_cast<size_t> (i)];

        if (i < static_cast<int> (chords.size()))
        {
            const auto& chord = chords[static_cast<size_t> (i)];
            card.setContent (caps[i], chord.romanNumeral, chord.chordName, colourForQuality (chord.quality));
            card.setHasOverride (processor.getSlotQualityOverride (i) >= 0
                                  || processor.getSlotExtensionOverride (i) != musictheory::Extension::None
                                  || processor.getSlotColourIndex (i) >= 0);
        }
        else
        {
            card.setEmpty();
        }
    }

    hintSignature = -1;   // the hint highlight may need to move with the cards
    resized();
}

void HomeChordsAudioProcessorEditor::nudgeOctave (int delta)
{
    // Hardcoded to match the OCTAVE parameter's declared range in
    // PluginProcessor::createParameters() -- simpler and just as correct
    // as querying it back, since this editor owns no other source of
    // truth for that range.
    if (auto* param = dynamic_cast<juce::AudioParameterInt*> (processor.apvts.getParameter ("OCTAVE")))
        *param = juce::jlimit (-2, 2, param->get() + delta);
}

void HomeChordsAudioProcessorEditor::releaseAllHeldSlots()
{
    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
    {
        keyHeldState[static_cast<size_t> (i)] = false;
        processor.setChordSlotHeld (i, false);
    }
}

void HomeChordsAudioProcessorEditor::releaseAllMouseSlots()
{
    // A chord auditioned with the mouse never gets its mouseUp if the
    // editor is closed or hidden mid-click, which would leave it sounding.
    for (int i = 0; i < musictheory::maxDiatonicSlots; ++i)
        processor.setChordSlotHeldFromMouse (i, false);
}

void HomeChordsAudioProcessorEditor::showChordMenu (int slot)
{
    if (slot < 0 || slot >= currentSlotCount)
        return;

    const auto chords = processor.getCurrentDiatonicChords();

    if (slot >= static_cast<int> (chords.size()))
        return;

    const auto& chord = chords[static_cast<size_t> (slot)];
    const int currentQuality = processor.getSlotQualityOverride (slot);
    const auto currentExtension = processor.getSlotExtensionOverride (slot);
    const int currentColour = processor.getSlotColourIndex (slot);
    const auto palette = processor.getCurrentColorChords();

    static const char* const qualityNames[] = { "Major", "Minor", "Diminished", "Augmented", "Sus2", "Sus4" };
    static const char* const extensionNames[] = { "None", "6th", "7th", "Major 7th", "Add 9" };

    static constexpr int qualityBase = 100, extensionBase = 200, borrowedBase = 300, resetId = 400, appendId = 500;

    juce::PopupMenu qualityMenu;
    qualityMenu.addItem (qualityBase, "Default", true, currentQuality < 0);
    for (int i = 0; i < 6; ++i)
        qualityMenu.addItem (qualityBase + 1 + i, qualityNames[i], true, currentQuality == i);

    juce::PopupMenu extensionMenu;
    for (int i = 0; i < musictheory::numExtensions; ++i)
        extensionMenu.addItem (extensionBase + i, extensionNames[i], true, static_cast<int> (currentExtension) == i);

    juce::PopupMenu borrowedMenu;
    borrowedMenu.addItem (borrowedBase, "Diatonic chord", true, currentColour < 0);
    borrowedMenu.addSeparator();
    for (int i = 0; i < static_cast<int> (palette.size()); ++i)
        borrowedMenu.addItem (borrowedBase + 1 + i,
                              palette[static_cast<size_t> (i)].label + "   " + palette[static_cast<size_t> (i)].chordName
                                  + "    " + palette[static_cast<size_t> (i)].description,
                              true, currentColour == i);

    const bool anyOverride = currentQuality >= 0 || currentExtension != musictheory::Extension::None || currentColour >= 0;

    juce::PopupMenu menu;
    menu.addSectionHeader (chord.chordName + "  (" + chord.romanNumeral + ")");
    menu.addSubMenu ("Quality", qualityMenu);
    menu.addSubMenu ("Extension", extensionMenu);
    menu.addSubMenu ("Borrowed chord", borrowedMenu);
    menu.addSeparator();
    menu.addItem (appendId, "Add to timeline");
    menu.addItem (resetId, "Reset to diatonic", anyOverride);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&chordCards[static_cast<size_t> (slot)]),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), slot] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& proc = safe->processor;

        if (result == appendId)
        {
            proc.addChordFromSlotToTimeline (slot);
            safe->timelineComponent.refreshFromModel();
            return;
        }

        if (result == resetId)
        {
            proc.clearSlotOverride (slot);
        }
        else if (result >= borrowedBase && result < borrowedBase + 100)
        {
            // Picking a borrowed chord replaces the card's chord outright, so
            // any earlier quality / extension tweak is cleared.
            proc.setSlotQualityOverride (slot, -1);
            proc.setSlotExtensionOverride (slot, musictheory::Extension::None);
            proc.setSlotColourIndex (slot, result - borrowedBase - 1);   // -1 = back to the diatonic chord
        }
        else if (result >= extensionBase && result < extensionBase + 100)
        {
            proc.setSlotExtensionOverride (slot, static_cast<musictheory::Extension> (result - extensionBase));
        }
        else if (result >= qualityBase && result < qualityBase + 100)
        {
            proc.setSlotQualityOverride (slot, result - qualityBase - 1);   // -1 = default
        }

        safe->refreshChordCards();
    });
}

void HomeChordsAudioProcessorEditor::startCardDrag (int slot)
{
    if (slot < 0 || slot >= currentSlotCount)
        return;

    auto& card = chordCards[static_cast<size_t> (slot)];
    auto snapshot = card.createComponentSnapshot (card.getLocalBounds().reduced (3));
    snapshot.multiplyAllAlphas (0.82f);

    startDragging ("slot:" + juce::String (slot), &card, juce::ScaledImage (snapshot), false);
}

void HomeChordsAudioProcessorEditor::applyVoiceToSelection (progression::VoiceField field, double value)
{
    timelineComponent.touchSelection();
    processor.applyVoiceField (field, value, timelineComponent.getSelection());
    timelineComponent.refreshFromModel();
    refreshVoicingScope();
}

void HomeChordsAudioProcessorEditor::refreshSmoothButton()
{
    const bool on = processor.apvts.getRawParameterValue ("AUTO_INVERSION")->load() >= 0.5f;
    smoothToggle.setAccent (on && processor.hasModifiedVoicing() ? homeUI::amber : homeUI::green);
}

void HomeChordsAudioProcessorEditor::showSmoothMenu()
{
    const bool on = processor.apvts.getRawParameterValue ("AUTO_INVERSION")->load() >= 0.5f;
    juce::PopupMenu menu;
    menu.addItem (1, "Smooth voicing on", true, on);
    menu.addItem (2, "Re-smooth everything", true, false);
    menu.addItem (3, "Plain voicing (Smooth off)", true, ! on);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&smoothToggle), [this] (int result)
    {
        auto* param = processor.apvts.getParameter ("AUTO_INVERSION");

        if (result == 1 || result == 2)
        {
            if (result == 2)
                processor.resmoothAll();

            param->beginChangeGesture();
            param->setValueNotifyingHost (1.0f);
            param->endChangeGesture();
        }
        else if (result == 3)
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (0.0f);
            param->endChangeGesture();
        }
        else
            return;

        timelineComponent.refreshFromModel();
        timelineComponent.repaint();
        playbackSignature.fill (-9);
        refreshPlaybackControls();
        voiceSignature.fill (-999);
        refreshVoicingScope();
        refreshSmoothButton();
    });
}

void HomeChordsAudioProcessorEditor::refreshVoicingScope()
{
    using progression::VoiceField;
    const auto& selection = timelineComponent.getSelection();
    const bool scoped = ! selection.empty();

    const double globalSpread = voicingBox.getSelectedItemIndex();
    const double globalTime = processor.apvts.getRawParameterValue ("HUMANIZE_TIME")->load();
    const double globalVar = processor.apvts.getRawParameterValue ("HUMANIZE_VEL")->load() * 0.01;
    const double globalVelocity = processor.apvts.getRawParameterValue ("VELOCITY")->load();

    // Values of the first selected chord; "mixed" when the selection differs.
    double v[5] = { 0, 0, 0, 0, 0 };
    bool mixed[5] = { false, false, false, false, false };

    bool allSmoothOctave = scoped;

    if (scoped)
    {
        bool first = true;
        const auto plan = processor.getSmoothPlan();
        for (int i = 0; i < processor.progression.size(); ++i)
        {
            const auto event = processor.progression.getEvent (i);
            if (! progression::layout::containsId (selection, event.id))
                continue;

            // A chord left to Smooth voicing shows the octave Smooth picked (in amber).
            const bool smoothPicks = ! event.isVoicingModified();
            allSmoothOctave = allSmoothOctave && smoothPicks;
            const double octaveShown = progression::voiceFieldValue (event, VoiceField::Octave, 0.0)
                                       + (smoothPicks && static_cast<size_t> (i) < plan.size() ? plan[static_cast<size_t> (i)].octaveShift : 0);

            const double now[5] = { octaveShown,
                                    progression::voiceFieldValue (event, VoiceField::Spread, globalSpread),
                                    progression::voiceFieldValue (event, VoiceField::Velocity, globalVelocity),
                                    progression::voiceFieldValue (event, VoiceField::HumanTime, globalTime),
                                    progression::voiceFieldValue (event, VoiceField::HumanVel, globalVar) };

            for (int f = 0; f < 5; ++f)
            {
                if (first) v[f] = now[f];
                else if (std::abs (now[f] - v[f]) > 1.0e-6) mixed[f] = true;
            }
            first = false;
        }
    }

    const std::array<double, 8> signature { scoped ? 1.0 : 0.0, v[0], v[1], v[2], v[3], v[4],
                                            (mixed[0] ? 1.0 : 0.0) + (mixed[1] ? 2.0 : 0.0), allSmoothOctave ? 1.0 : 0.0 };

    if (signature == voiceSignature)
        return;

    voiceSignature = signature;

    const juce::ScopedValueSetter<bool> guard (syncingVoiceKnobs, true);

    if (scoped != voiceScoped)
    {
        voiceScoped = scoped;

        if (scoped)
        {
            // The dials now edit the selected chords instead of the global parameters.
            velocityAttachment.reset();
            humanizeTimeAttachment.reset();
            humanizeVelAttachment.reset();

            velocityKnob.onValueChange = [this]
            {
                if (! syncingVoiceKnobs) applyVoiceToSelection (progression::VoiceField::Velocity, velocityKnob.getValue());
            };
            humanizeTimeKnob.onValueChange = [this]
            {
                if (! syncingVoiceKnobs) applyVoiceToSelection (progression::VoiceField::HumanTime, humanizeTimeKnob.getValue());
            };
            humanizeVelKnob.onValueChange = [this]
            {
                if (! syncingVoiceKnobs) applyVoiceToSelection (progression::VoiceField::HumanVel, humanizeVelKnob.getValue() * 0.01);
            };
        }
        else
        {
            velocityKnob.onValueChange = nullptr;
            humanizeTimeKnob.onValueChange = nullptr;
            humanizeVelKnob.onValueChange = nullptr;
            velocityAttachment     = std::make_unique<SliderAttachment> (processor.apvts, "VELOCITY", velocityKnob);
            humanizeTimeAttachment = std::make_unique<SliderAttachment> (processor.apvts, "HUMANIZE_TIME", humanizeTimeKnob);
            humanizeVelAttachment  = std::make_unique<SliderAttachment> (processor.apvts, "HUMANIZE_VEL", humanizeVelKnob);
        }
    }

    if (scoped)
    {
        velocityKnob.setValue (v[2], juce::dontSendNotification);
        humanizeTimeKnob.setValue (v[3], juce::dontSendNotification);
        humanizeVelKnob.setValue (v[4] * 100.0, juce::dontSendNotification);
        octaveStepper.setTextAccent (allSmoothOctave && ! mixed[0] && processor.apvts.getRawParameterValue ("AUTO_INVERSION")->load() >= 0.5f
                                         ? homeUI::amber : juce::Colour());
        octaveStepper.setText (mixed[0] ? juce::String ("Mixed") : (v[0] > 0 ? "+" : juce::String()) + juce::String (static_cast<int> (v[0])));
        spreadStrip.setSelected (mixed[1] ? -1 : static_cast<int> (v[1]));
    }
    else
    {
        refreshHeaderTexts();
    }

    repaint (octaveStepper.getBounds().getUnion (spreadStrip.getBounds()));
}

void HomeChordsAudioProcessorEditor::refreshHeaderTexts()
{
    keyStepper.setText (keyBox.getText());
    scaleStepper.setText (scaleBox.getText());

    const int octave = static_cast<int> (processor.apvts.getRawParameterValue ("OCTAVE")->load());
    if (! voiceScoped)
        octaveStepper.setText ((octave > 0 ? "+" : juce::String()) + juce::String (octave));

    presetStepper.setText (currentPresetName.isEmpty() ? juce::String ("Presets") : currentPresetName);
    presetStepper.setTextMuted (currentPresetName.isEmpty());
    presetStepper.setMarked (currentPresetName.isNotEmpty() && processor.progression.getRevision() != presetRevision);

    if (! voiceScoped)
        spreadStrip.setSelected (voicingBox.getSelectedItemIndex());
}

void HomeChordsAudioProcessorEditor::showKeyMenu()
{
    const auto names = musictheory::getAllKeyNames();
    const int current = keyBox.getSelectedItemIndex();
    const auto scale = processor.getScaleType();

    juce::PopupMenu menu;

    for (int i = 0; i < names.size(); ++i)
    {
        juce::PopupMenu::Item item (names[i]);
        item.itemID = i + 1;
        item.isTicked = i == current;
        item.shortcutKeyDescription = keySignatureText (i, scale);   // right-aligned: the key signature
        menu.addItem (item);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keyStepper).withMinimumWidth (keyStepper.getWidth()),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this)] (int result)
    {
        if (safe != nullptr && result > 0)
            safe->keyBox.setSelectedItemIndex (result - 1, juce::sendNotificationSync);
    });
}

void HomeChordsAudioProcessorEditor::showScaleMenu()
{
    const auto names = musictheory::getAllScaleNames();
    const int current = scaleBox.getSelectedItemIndex();

    juce::PopupMenu menu;

    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i], true, i == current);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&scaleStepper).withMinimumWidth (scaleStepper.getWidth()),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this)] (int result)
    {
        if (safe != nullptr && result > 0)
            safe->scaleBox.setSelectedItemIndex (result - 1, juce::sendNotificationSync);
    });
}

// ---- presets ------------------------------------------------------------

juce::File HomeChordsAudioProcessorEditor::userPresetFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Dubtach").getChildFile ("Home-Chords").getChildFile ("Presets");
}

juce::Array<juce::File> HomeChordsAudioProcessorEditor::userPresetFiles() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.hcpreset");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return files;
}

namespace
{
    // A "My presets" menu row: left click loads it, right click offers to delete it.
    class UserPresetMenuItem : public juce::PopupMenu::CustomComponent
    {
    public:
        UserPresetMenuItem (juce::String presetName, bool isTicked, std::function<void()> deleteRequested)
            : juce::PopupMenu::CustomComponent (false), name (std::move (presetName)), ticked (isTicked),
              onDelete (std::move (deleteRequested))
        {
        }

        void getIdealSize (int& width, int& height) override
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (juce::Font (juce::FontOptions (15.0f)), name, 0.0f, 0.0f);
            width = juce::jmax (160, static_cast<int> (glyphs.getBoundingBox (0, -1, true).getWidth()) + 48);
            height = 24;
        }

        void paint (juce::Graphics& g) override
        {
            const bool hot = isItemHighlighted();

            if (hot)
            {
                g.setColour (findColour (juce::PopupMenu::highlightedBackgroundColourId));
                g.fillRect (getLocalBounds());
            }

            g.setColour (findColour (hot ? juce::PopupMenu::highlightedTextColourId : juce::PopupMenu::textColourId));

            if (ticked)
            {
                juce::Path tick;
                tick.startNewSubPath (9.0f, 12.0f);
                tick.lineTo (13.0f, 16.0f);
                tick.lineTo (20.0f, 7.0f);
                g.strokePath (tick, juce::PathStrokeType (2.0f));
            }

            g.setFont (juce::Font (juce::FontOptions (15.0f)));
            g.drawText (name, getLocalBounds().withTrimmedLeft (30).withTrimmedRight (8), juce::Justification::centredLeft, true);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! getLocalBounds().contains (e.getPosition()))
                return;

            if (e.mods.isPopupMenu())
            {
                if (onDelete)
                    onDelete();
            }
            else
            {
                triggerMenuItem();
            }
        }

    private:
        juce::String name;
        bool ticked;
        std::function<void()> onDelete;
    };
}

void HomeChordsAudioProcessorEditor::applyPreset (int presetIndex, int group, bool newVariation)
{
    const auto& presets = musictheory::getAllPresets();
    if (presetIndex < 0 || presetIndex >= static_cast<int> (presets.size()))
        return;

    const auto& preset = presets[static_cast<size_t> (presetIndex)];
    const auto builtModel = musictheory::buildProgressionFromPreset (preset,
                                                                      processor.getKeyTonicPitchClass(),
                                                                      processor.getScaleType(),
                                                                      processor.getBeatsPerBar(),
                                                                      presetAdapt());

    const bool wasGrooved = processor.isGrooveApplied();
    const bool hadCopy = processor.hasGenerated();
    processor.replaceTimeline (builtModel, "Apply preset");
    timelineComponent.clearSelection();
    timelineComponent.refreshFromModel();

    if (group < 0)   // not said: it belongs to its own mood
    {
        const auto& moods = musictheory::getPresetCategories();
        group = 1 + static_cast<int> (std::find (moods.begin(), moods.end(), preset.category) - moods.begin());
    }

    presetGroup = group;
    currentPresetName = preset.name;
    keepGroove (wasGrooved, newVariation);
    processor.afterTimelineReplaced (hadCopy);   // a generated copy is made again from the new chords
    timelineComponent.refreshFromModel();
    presetRevision = processor.progression.getRevision();
    refreshHeaderTexts();
}

// A new progression keeps the groove the old one had: the same groove is played over the new chords.
void HomeChordsAudioProcessorEditor::keepGroove (bool wasGrooved, bool newVariation)
{
    if (! wasGrooved)
        return;

    const bool wasOnlySelected = grooveOnlySelected;
    grooveOnlySelected = false;   // the whole new progression gets the groove
    applyGrooveFromUI (newVariation);
    grooveOnlySelected = wasOnlySelected;
    refreshRhythmControls();
}

void HomeChordsAudioProcessorEditor::applyUserPreset (const juce::File& file)
{
    const auto xml = juce::parseXML (file);

    if (xml == nullptr)
        return;

    const auto tree = juce::ValueTree::fromXml (*xml);
    auto model = progression::ProgressionModel::fromValueTree (tree.getChildWithName ("PROGRESSION"));

    if (model.isEmpty())
        return;

    // A saved progression follows the key you are in now.
    const int shift = (processor.getKeyTonicPitchClass() - static_cast<int> (tree.getProperty ("tonic", processor.getKeyTonicPitchClass())) + 120) % 12;
    auto events = model.getEvents();

    for (auto& event : events)
    {
        event.rootPitchClass = (event.rootPitchClass + shift) % 12;
        event.id = juce::Uuid();
    }

    progression::layout::assignContiguous (events);
    model.setEvents (std::move (events));

    const bool wasGrooved = processor.isGrooveApplied();
    const bool hadCopy = processor.hasGenerated();
    processor.replaceTimeline (model, "Apply preset");
    timelineComponent.clearSelection();
    timelineComponent.refreshFromModel();

    presetGroup = 1000;
    currentPresetName = tree.getProperty ("name", file.getFileNameWithoutExtension()).toString();
    keepGroove (wasGrooved, false);
    processor.afterTimelineReplaced (hadCopy);
    timelineComponent.refreshFromModel();
    presetRevision = processor.progression.getRevision();
    refreshHeaderTexts();
}

void HomeChordsAudioProcessorEditor::saveUserPreset()
{
    if (processor.progression.isEmpty())
        return;

    const auto existing = userPresetFiles();
    auto* window = new juce::AlertWindow ("Save preset", "Name this progression:", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", currentPresetName.isNotEmpty() ? currentPresetName : "My progression " + juce::String (existing.size() + 1));
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), window] (int result)
    {
        if (safe == nullptr || result != 1)
            return;

        const auto name = window->getTextEditorContents ("name").trim();

        if (name.isEmpty())
            return;

        juce::ValueTree tree ("HCPRESET");
        tree.setProperty ("name", name, nullptr);
        tree.setProperty ("tonic", safe->processor.getKeyTonicPitchClass(), nullptr);
        tree.setProperty ("scale", static_cast<int> (safe->processor.getScaleType()), nullptr);
        tree.appendChild (safe->processor.progression.toValueTree(), nullptr);

        const auto folder = safe->userPresetFolder();
        folder.createDirectory();
        const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".hcpreset");

        if (const auto xml = tree.createXml())
            xml->writeTo (file);

        safe->currentPresetName = name;
        safe->presetRevision = safe->processor.progression.getRevision();
        safe->refreshHeaderTexts();
    }), true);
}

bool HomeChordsAudioProcessorEditor::presetKeyAware() const
{
    return processor.apvts.getRawParameterValue ("PRESET_KEY_AWARE")->load() >= 0.5f;
}

bool HomeChordsAudioProcessorEditor::presetAdapt() const
{
    return processor.apvts.getRawParameterValue ("PRESET_ADAPT")->load() >= 0.5f;
}

void HomeChordsAudioProcessorEditor::stepPreset (int delta)
{
    // The order the arrows walk: the "Popular in <key>" list first, then each mood in menu order, then My presets.
    struct Entry { int builtIn; juce::File file; juce::String name; int group; };
    std::vector<Entry> entries;

    const auto& presets = musictheory::getAllPresets();
    const auto& moods = musictheory::getPresetCategories();
    const auto scale = processor.getScaleType();
    const bool keyAware = presetKeyAware();

    for (const int index : musictheory::popularPresetsForScale (scale))
        entries.push_back ({ index, juce::File(), presets[static_cast<size_t> (index)].name, 0 });

    for (size_t m = 0; m < moods.size(); ++m)
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].category == moods[m] && musictheory::presetIsOffered (presets[i], scale, keyAware))
                entries.push_back ({ static_cast<int> (i), juce::File(), presets[i].name, 1 + static_cast<int> (m) });

    for (const auto& file : userPresetFiles())
        entries.push_back ({ -1, file, file.getFileNameWithoutExtension(), 1000 });

    if (entries.empty())
        return;

    // Where we are: the entry we picked from (same name and list); otherwise the first entry of that name.
    // Nothing picked yet (or something that is no longer in the list): start at the top, the Popular list.
    int current = -1;
    if (currentPresetName.isNotEmpty())
    {
        for (size_t i = 0; i < entries.size() && current < 0; ++i)
            if (entries[i].name == currentPresetName && entries[i].group == presetGroup)
                current = static_cast<int> (i);

        for (size_t i = 0; i < entries.size() && current < 0; ++i)
            if (entries[i].name == currentPresetName)
                current = static_cast<int> (i);
    }

    const int count = static_cast<int> (entries.size());
    const int next = current < 0 ? (delta > 0 ? 0 : count - 1) : (current + delta + count) % count;
    const auto& chosen = entries[static_cast<size_t> (next)];

    if (chosen.builtIn >= 0)
        applyPreset (chosen.builtIn, chosen.group);
    else
        applyUserPreset (chosen.file);
}

void HomeChordsAudioProcessorEditor::rollDice()
{
    const auto& presets = musictheory::getAllPresets();
    const auto scale = processor.getScaleType();

    std::vector<int> candidates;
    const bool keyAware = presetKeyAware();

    for (size_t i = 0; i < presets.size(); ++i)
        if (musictheory::presetIsOffered (presets[i], scale, keyAware)
            && (diceCategory.isEmpty() || presets[i].category == diceCategory)
            && presets[i].name != currentPresetName)
            candidates.push_back (static_cast<int> (i));

    if (candidates.empty())   // the chosen kind has nothing else for this scale: fall back to any
        for (size_t i = 0; i < presets.size(); ++i)
            if (musictheory::presetIsOffered (presets[i], scale, keyAware) && presets[i].name != currentPresetName)
                candidates.push_back (static_cast<int> (i));

    if (candidates.empty())
        return;

    // A grooved timeline keeps its groove (a fresh variation of it) over the new chords.
    applyPreset (candidates[static_cast<size_t> (juce::Random::getSystemRandom().nextInt (static_cast<int> (candidates.size())))], -1, true);
}

void HomeChordsAudioProcessorEditor::showDiceMenu()
{
    const auto& presets = musictheory::getAllPresets();
    const auto scale = processor.getScaleType();

    juce::StringArray categories;
    for (const auto& preset : presets)
        if (musictheory::presetIsOffered (preset, scale, presetKeyAware()))
            categories.addIfNotAlreadyThere (preset.category);

    juce::PopupMenu menu;
    menu.addItem (2, "Save this progression as a preset...", ! processor.progression.isEmpty());
    menu.addSeparator();
    menu.addSectionHeader ("Dice picks from");
    menu.addItem (1, "Any kind", true, diceCategory.isEmpty());
    menu.addSeparator();

    for (int i = 0; i < categories.size(); ++i)
        menu.addItem (10 + i, categories[i], true, categories[i] == diceCategory);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&diceMenuButton),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), categories] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 2)
        {
            safe->saveUserPreset();
            return;
        }

        safe->diceCategory = result == 1 ? juce::String() : categories[result - 10];
        safe->rollDice();
    });
}

void HomeChordsAudioProcessorEditor::showPresetMenu()
{
    const auto& presets = musictheory::getAllPresets();
    const auto scale = processor.getScaleType();

    const bool keyAware = presetKeyAware();

    juce::StringArray categories;
    for (const auto& preset : presets)
        if (musictheory::presetIsOffered (preset, scale, keyAware))
            categories.addIfNotAlreadyThere (preset.category);

    juce::PopupMenu menu;

    // First place: what is most popular in this very key and scale (always about the current key, whatever the tick says).
    {
        const auto popular = musictheory::popularPresetsForScale (scale);

        if (! popular.empty())
        {
            const int tonic = processor.getKeyTonicPitchClass();
            const auto keyName = musictheory::noteName (tonic, musictheory::prefersFlats (tonic, scale)) + " " + musictheory::getScaleName (scale);

            juce::PopupMenu sub;
            bool containsCurrent = false;

            for (const int index : popular)
            {
                juce::PopupMenu::Item item (presets[static_cast<size_t> (index)].name);
                item.itemID = 3000 + index;
                item.isTicked = presets[static_cast<size_t> (index)].name == currentPresetName;
                item.shortcutKeyDescription = presets[static_cast<size_t> (index)].category;
                containsCurrent = containsCurrent || item.isTicked;
                sub.addItem (item);
            }

            juce::PopupMenu::Item parent ("Popular in " + keyName + "  (" + juce::String (static_cast<int> (popular.size())) + ")");
            parent.subMenu = std::make_unique<juce::PopupMenu> (sub);
            parent.itemID = 0;
            parent.isTicked = containsCurrent;
            menu.addItem (std::move (parent));
            menu.addSeparator();
        }
    }

    // One submenu per mood; inside it the most popular and simplest progressions come first.
    for (const auto& category : categories)
    {
        juce::PopupMenu sub;
        bool containsCurrent = false;
        int count = 0;

        for (size_t i = 0; i < presets.size(); ++i)
        {
            if (presets[i].category != category || ! musictheory::presetIsOffered (presets[i], scale, keyAware))
                continue;

            juce::PopupMenu::Item item (presets[i].name);
            item.itemID = static_cast<int> (i) + 1;
            item.isTicked = presets[i].name == currentPresetName;
            item.shortcutKeyDescription = presets[i].complexityLabel();
            containsCurrent = containsCurrent || item.isTicked;
            sub.addItem (item);
            ++count;
        }

        juce::PopupMenu::Item parent (category + "  (" + juce::String (count) + ")");
        parent.subMenu = std::make_unique<juce::PopupMenu> (sub);
        parent.itemID = 0;
        parent.isTicked = containsCurrent;
        menu.addItem (std::move (parent));
    }

    const auto userFiles = userPresetFiles();

    if (userFiles.size() > 0)
    {
        menu.addSeparator();
        juce::PopupMenu mine;

        for (int i = 0; i < userFiles.size(); ++i)
        {
            const auto file = userFiles[i];
            const auto name = file.getFileNameWithoutExtension();

            // Left click loads it; right click offers to delete it (My presets only).
            mine.addCustomItem (2000 + i, std::make_unique<UserPresetMenuItem> (name, name == currentPresetName,
                [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), file, name]
            {
                juce::MessageManager::callAsync ([safe, file, name]
                {
                    juce::PopupMenu::dismissAllActiveMenus();

                    juce::PopupMenu del;
                    del.addItem (1, "Delete preset \"" + name + "\"");
                    const auto where = juce::Desktop::getMousePosition();

                    del.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (where.x, where.y, 1, 1)),
                                       [safe, file, name] (int result)
                    {
                        if (result != 1)
                            return;

                        file.deleteFile();

                        if (safe != nullptr && safe->currentPresetName == name)
                        {
                            safe->currentPresetName.clear();
                            safe->refreshHeaderTexts();
                        }
                    });
                });
            }));
        }

        menu.addSubMenu ("My presets  (" + juce::String (userFiles.size()) + ")", mine);
    }

    menu.addSeparator();
    menu.addItem (1000, "Clear timeline", ! processor.progression.isEmpty());
    menu.addSeparator();
    menu.addItem (1001, "Match my key and scale", true, keyAware);
    menu.addItem (1002, "Adapt chord lengths", true, presetAdapt());

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetStepper),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), userFiles] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 1002)
        {
            if (auto* p = safe->processor.apvts.getParameter ("PRESET_ADAPT"))
                p->setValueNotifyingHost (safe->presetAdapt() ? 0.0f : 1.0f);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showPresetMenu(); });
        }
        else if (result == 1001)
        {
            if (auto* p = safe->processor.apvts.getParameter ("PRESET_KEY_AWARE"))
                p->setValueNotifyingHost (safe->presetKeyAware() ? 0.0f : 1.0f);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showPresetMenu(); });
        }
        else if (result == 1000)
        {
            safe->timelineComponent.onClearTimeline();
            safe->currentPresetName.clear();
            safe->refreshHeaderTexts();
        }
        else if (result >= 3000)
        {
            safe->applyPreset (result - 3000, 0);   // picked from the Popular list
        }
        else if (result >= 2000)
        {
            if (result - 2000 < userFiles.size())
                safe->applyUserPreset (userFiles[result - 2000]);
        }
        else
        {
            safe->applyPreset (result - 1);
        }
    });
}

void HomeChordsAudioProcessorEditor::showTimeSigMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Time signature");

    for (int i = 0; i < timeSigBox.getNumItems(); ++i)
    {
        juce::PopupMenu::Item item (timeSigBox.getItemText (i));
        item.itemID = i + 1;
        item.isTicked = i == timeSigBox.getSelectedItemIndex();
        item.shortcutKeyDescription = timesig::info (i).feel;
        menu.addItem (item);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&timeSigChip),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this)] (int result)
    {
        if (safe != nullptr && result > 0)
        {
            safe->timeSigBox.setSelectedItemIndex (result - 1, juce::sendNotificationSync);
            safe->adaptDrumsToTimeSignature();   // a drum pattern written for another time signature gives way to one that fits
        }
    });
}

double HomeChordsAudioProcessorEditor::snapBeatsFromParam() const
{
    const int index = static_cast<int> (processor.apvts.getRawParameterValue ("SNAP")->load());

    switch (index)
    {
        case 1:  return 0.5;
        case 2:  return 1.0;
        case 3:  return 2.0;
        case 4:  return processor.getBeatsPerBar();
        default: return 0.25;
    }
}

void HomeChordsAudioProcessorEditor::refreshRhythmControls()
{
    const auto choice = [this] (const char* id) { return static_cast<int> (processor.apvts.getRawParameterValue (id)->load()); };
    const bool metroOn = processor.apvts.getRawParameterValue ("METRO_ON")->load() >= 0.5f;
    const bool drumsOn = processor.apvts.getRawParameterValue ("DRUMS_ON")->load() >= 0.5f;
    const bool fill = processor.apvts.getRawParameterValue ("DRUM_FILL")->load() >= 0.5f;

    {
        const int style = choice ("GROOVE_STYLE");
        const bool none = style >= groove::numGrooves;
        grooveStepper.setText (none ? juce::String ("Groove")
                                    : (currentGrooveName.isNotEmpty() ? currentGrooveName : juce::String (groove::grooveName (style))));
        grooveStepper.setTextMuted (none);
    }
    drumPatternStepper.setText (drums::pattern (choice ("DRUM_PATTERN")).name);
    tempoBox.setMetronomeOn (metroOn);
    timelineComponent.setDrumLane (drumsOn, choice ("DRUM_PATTERN"), fill, 2 << juce::jlimit (0, 2, choice ("DRUM_FILL_EVERY")));

    const int signature = (drumsOn ? 1 : 0) | (choice ("DRUM_PATTERN") << 1);
    if (signature != drumSignature)
    {
        drumSignature = signature;
        repaint (drumsBoxBounds.getSmallestIntegerContainer());
    }
}

void HomeChordsAudioProcessorEditor::showPanel (std::unique_ptr<juce::Component> content, juce::Component& target)
{
    content->setWantsKeyboardFocus (false);
    auto& box = juce::CallOutBox::launchAsynchronously (std::move (content), target.getScreenBounds(), nullptr);
    box.setArrowSize (6.0f);
    box.setLookAndFeel (&compactLookAndFeel);
}

namespace
{
    struct GrooveEntry { int style; juce::File file; juce::String name; int group; };

    // The grooves that fit the project's bar length, the best known first.
    std::vector<int> popularGrooves (double bpb)
    {
        std::vector<int> v;
        for (int i = 0; i < groove::numGrooves; ++i)
            if (std::abs (groove::info (i).patternBeats - bpb) < 0.01)
                v.push_back (i);
        std::stable_sort (v.begin(), v.end(), [] (int a, int b) { return groove::info (a).popularity > groove::info (b).popularity; });
        if (v.size() > 8) v.resize (8);
        return v;
    }

    // One category: grooves written for the project's bar length first, then the best known.
    std::vector<int> groovesInCategory (int category, double bpb)
    {
        std::vector<int> v;
        for (int i = 0; i < groove::numGrooves; ++i)
            if (groove::info (i).category == category)
                v.push_back (i);
        std::stable_sort (v.begin(), v.end(), [bpb] (int a, int b)
        {
            const bool na = std::abs (groove::info (a).patternBeats - bpb) < 0.01;
            const bool nb = std::abs (groove::info (b).patternBeats - bpb) < 0.01;
            if (na != nb) return na;
            return groove::info (a).popularity > groove::info (b).popularity;
        });
        return v;
    }

    int drumPatternByName (const char* name)
    {
        for (int i = 0; i < drums::numPatterns; ++i)
            if (std::strcmp (drums::pattern (i).name, name) == 0)
                return i;
        return -1;
    }

    // Drum patterns written for one time signature, the best known first.
    std::vector<int> drumsForSignature (int sigIndex)
    {
        std::vector<int> v;
        for (int i = 0; i < drums::numPatterns; ++i)
            if (drums::patternSigIndex (i) == sigIndex)
                v.push_back (i);
        std::stable_sort (v.begin(), v.end(), [] (int a, int b) { return drums::pattern (a).popularity > drums::pattern (b).popularity; });
        return v;
    }

    std::vector<juce::String> drumCategories()
    {
        std::vector<juce::String> c;
        for (int i = 0; i < drums::numPatterns; ++i)
        {
            const juce::String name (drums::pattern (i).category);
            if (std::find (c.begin(), c.end(), name) == c.end())
                c.push_back (name);
        }
        return c;
    }

    void setChoiceParam (juce::AudioProcessorValueTreeState& apvts, const char* id, int index)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
        {
            p->beginChangeGesture();
            *p = index;
            p->endChangeGesture();
        }
    }

    void setFloatParam (juce::AudioProcessorValueTreeState& apvts, const char* id, float value)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterFloat*> (apvts.getParameter (id)))
        {
            p->beginChangeGesture();
            *p = value;
            p->endChangeGesture();
        }
    }
}

juce::File HomeChordsAudioProcessorEditor::userGrooveFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Dubtach").getChildFile ("Home-Chords").getChildFile ("Grooves");
}

juce::Array<juce::File> HomeChordsAudioProcessorEditor::userGrooveFiles() const
{
    auto files = userGrooveFolder().findChildFiles (juce::File::findFiles, false, "*.hcgroove");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return files;
}

void HomeChordsAudioProcessorEditor::matchDrumsToGroove (int style)
{
    if (style < 0 || style >= groove::numGrooves || processor.apvts.getRawParameterValue ("DRUM_MATCH")->load() < 0.5f)
        return;

    const int pattern = drumPatternByName (groove::info (style).drum);
    if (pattern >= 0)
    {
        setChoiceParam (processor.apvts, "DRUM_PATTERN", pattern);
        drumGroup = -1;
    }
}

void HomeChordsAudioProcessorEditor::adaptDrumsToTimeSignature()
{
    const int sig = static_cast<int> (processor.apvts.getRawParameterValue ("TIME_SIG")->load());
    const int current = static_cast<int> (processor.apvts.getRawParameterValue ("DRUM_PATTERN")->load());

    if (drums::patternSigIndex (current) == sig)
        return;

    const auto best = drumsForSignature (sig);
    if (! best.empty())
    {
        setChoiceParam (processor.apvts, "DRUM_PATTERN", best.front());
        drumGroup = 0;
        refreshRhythmControls();
    }
}

void HomeChordsAudioProcessorEditor::applyBuiltInGroove (int style, int group)
{
    setChoiceParam (processor.apvts, "GROOVE_STYLE", style);
    currentGrooveName = groove::grooveName (style);
    grooveGroup = group;
    grooveSeed = 1;   // a fresh groove starts from its first variation
    matchDrumsToGroove (style);
    refreshRhythmControls();
    applyGrooveFromUI (false);
}

void HomeChordsAudioProcessorEditor::applyUserGroove (const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("HCGROOVE"))
        return;

    const auto style = juce::jlimit (0, groove::numGrooves - 1, xml->getIntAttribute ("style", 0));
    setChoiceParam (processor.apvts, "GROOVE_STYLE", style);
    setFloatParam (processor.apvts, "GROOVE_MIX", static_cast<float> (xml->getDoubleAttribute ("amount", 0.5)));
    setFloatParam (processor.apvts, "GROOVE_SWING", static_cast<float> (xml->getDoubleAttribute ("swing", 0.0)));
    setFloatParam (processor.apvts, "GROOVE_HUMAN", static_cast<float> (xml->getDoubleAttribute ("humanize", 0.5)));
    setChoiceParam (processor.apvts, "GROOVE_BASS", juce::jlimit (0, 3, xml->getIntAttribute ("bass", 0)));
    setChoiceParam (processor.apvts, "GROOVE_FILL", juce::jlimit (0, 3, xml->getIntAttribute ("fill", 0)));

    if (auto* match = dynamic_cast<juce::AudioParameterBool*> (processor.apvts.getParameter ("GROOVE_MATCH")))
        *match = xml->getBoolAttribute ("matchTimeSig", true);

    currentGrooveName = xml->getStringAttribute ("name", file.getFileNameWithoutExtension());
    grooveGroup = 1000;
    grooveSeed = static_cast<juce::uint32> (juce::jmax (1, xml->getIntAttribute ("seed", 1)));
    matchDrumsToGroove (style);
    refreshRhythmControls();
    applyGrooveFromUI (false);
}

void HomeChordsAudioProcessorEditor::saveUserGroove()
{
    const int style = static_cast<int> (processor.apvts.getRawParameterValue ("GROOVE_STYLE")->load());
    if (style >= groove::numGrooves)
        return;   // nothing to save: pick a groove first

    const auto existing = userGrooveFiles();
    auto* window = new juce::AlertWindow ("Save groove", "Name this groove (it keeps the current options):", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", currentGrooveName.isNotEmpty() ? currentGrooveName + " (mine)" : "My groove " + juce::String (existing.size() + 1));
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), window] (int result)
    {
        if (safe == nullptr || result != 1)
            return;

        const auto name = window->getTextEditorContents ("name").trim();
        if (name.isEmpty())
            return;

        const auto value = [&] (const char* id) { return static_cast<double> (safe->processor.apvts.getRawParameterValue (id)->load()); };
        juce::XmlElement xml ("HCGROOVE");
        xml.setAttribute ("name", name);
        xml.setAttribute ("style", static_cast<int> (value ("GROOVE_STYLE")));
        xml.setAttribute ("amount", value ("GROOVE_MIX"));
        xml.setAttribute ("swing", value ("GROOVE_SWING"));
        xml.setAttribute ("humanize", value ("GROOVE_HUMAN"));
        xml.setAttribute ("bass", static_cast<int> (value ("GROOVE_BASS")));
        xml.setAttribute ("fill", static_cast<int> (value ("GROOVE_FILL")));
        xml.setAttribute ("matchTimeSig", value ("GROOVE_MATCH") >= 0.5);
        xml.setAttribute ("seed", static_cast<int> (safe->grooveSeed));

        const auto folder = safe->userGrooveFolder();
        folder.createDirectory();
        xml.writeTo (folder.getChildFile (juce::File::createLegalFileName (name) + ".hcgroove"));

        safe->currentGrooveName = name;
        safe->grooveGroup = 1000;
        safe->refreshRhythmControls();
    }), true);
}

void HomeChordsAudioProcessorEditor::stepGroove (int delta)
{
    // The order the arrows walk (like the presets): Popular for this time signature first, then each category in menu
    // order (best known first), then My grooves.
    const double bpb = processor.getBeatsPerBar();
    std::vector<GrooveEntry> entries;

    for (const int i : popularGrooves (bpb))
        entries.push_back ({ i, juce::File(), groove::grooveName (i), 0 });

    for (int c = 0; c < groove::numCategories; ++c)
        for (const int i : groovesInCategory (c, bpb))
            entries.push_back ({ i, juce::File(), groove::grooveName (i), 1 + c });

    for (const auto& file : userGrooveFiles())
        if (const auto xml = juce::XmlDocument::parse (file))
            entries.push_back ({ -1, file, xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), 1000 });

    if (entries.empty())
        return;

    const int style = static_cast<int> (processor.apvts.getRawParameterValue ("GROOVE_STYLE")->load());
    int current = -1;

    if (style < groove::numGrooves)
    {
        const auto shown = currentGrooveName.isNotEmpty() ? currentGrooveName : juce::String (groove::grooveName (style));
        for (size_t i = 0; i < entries.size() && current < 0; ++i)
            if (entries[i].name == shown && entries[i].group == grooveGroup)
                current = static_cast<int> (i);
        for (size_t i = 0; i < entries.size() && current < 0; ++i)
            if (entries[i].name == shown)
                current = static_cast<int> (i);
    }

    const int count = static_cast<int> (entries.size());
    const int next = current < 0 ? (delta > 0 ? 0 : count - 1) : (current + delta + count) % count;
    const auto& chosen = entries[static_cast<size_t> (next)];

    if (chosen.style >= 0)
        applyBuiltInGroove (chosen.style, chosen.group);
    else
        applyUserGroove (chosen.file);
}

void HomeChordsAudioProcessorEditor::showGrooveMenu()
{
    juce::PopupMenu menu;
    const int current = static_cast<int> (processor.apvts.getRawParameterValue ("GROOVE_STYLE")->load());
    const double bpb = processor.getBeatsPerBar();
    const juce::String sigName = timesig::info (static_cast<int> (processor.apvts.getRawParameterValue ("TIME_SIG")->load())).name;
    const auto label = [] (int i)
    {
        const auto in = groove::info (i);
        juce::String text = juce::String (groove::grooveName (i)) + "   (" + in.note;
        text << (in.advanced ? ", advanced)" : ", easy)");
        return text;
    };
    // Like the presets and the drum patterns: the groove is ticked in every list it appears in, and the item ids say which list
    // it was picked from (10000 + i = Popular, 11000 + category * 100 + i = that category), so the arrows continue from there.
    const auto tickedBuiltIn = [&] (int i, int /*group*/) { return i == current && grooveGroup < 1000; };

    menu.addItem (groove::noneIndex + 1, "None (plain chords)", true, current >= groove::numGrooves);
    menu.addSeparator();

    // Popular in the project's time signature first.
    {
        juce::PopupMenu popular;
        const auto list = popularGrooves (bpb);
        bool popularHasCurrent = false;
        for (const int i : list)
        {
            popular.addItem (10000 + i, label (i), true, tickedBuiltIn (i, 0));
            popularHasCurrent = popularHasCurrent || tickedBuiltIn (i, 0);
        }
        if (list.empty())
            popular.addItem (-1, "(none written for this time signature yet)", false, false);
        menu.addSubMenu ("Popular in " + sigName + " (" + juce::String (static_cast<int> (list.size())) + ")", popular, true, nullptr, popularHasCurrent, 0);
    }
    menu.addSeparator();

    for (int c = 0; c < groove::numCategories; ++c)
    {
        juce::PopupMenu sub;
        const auto list = groovesInCategory (c, bpb);
        bool hasCurrent = false;
        for (const int i : list)
        {
            sub.addItem (11000 + c * 100 + i, label (i), true, tickedBuiltIn (i, 1 + c));
            hasCurrent = hasCurrent || tickedBuiltIn (i, 1 + c);
        }
        menu.addSubMenu (juce::String (groove::categoryName (c)) + " (" + juce::String (static_cast<int> (list.size())) + ")", sub, true, nullptr, hasCurrent, 0);
    }

    // My grooves: left click loads, right click offers to delete.
    {
        const auto files = userGrooveFiles();
        juce::PopupMenu mine;
        for (int i = 0; i < files.size(); ++i)
        {
            const auto file = files[i];
            const auto name = file.getFileNameWithoutExtension();
            mine.addCustomItem (2000 + i, std::make_unique<UserPresetMenuItem> (name, name == currentGrooveName && grooveGroup == 1000,
                [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), file, name]
            {
                juce::MessageManager::callAsync ([safe, file, name]
                {
                    juce::PopupMenu::dismissAllActiveMenus();
                    juce::PopupMenu del;
                    del.addItem (1, "Delete groove \"" + name + "\"");
                    const auto where = juce::Desktop::getMousePosition();
                    del.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (where.x, where.y, 1, 1)),
                                       [safe, file, name] (int result)
                    {
                        if (result != 1)
                            return;
                        file.deleteFile();
                        if (safe != nullptr && safe->currentGrooveName == name && safe->grooveGroup == 1000)
                        {
                            safe->currentGrooveName.clear();
                            safe->grooveGroup = -1;
                            safe->refreshRhythmControls();
                        }
                    });
                });
            }));
        }
        if (files.isEmpty())
            mine.addItem (-1, "(none yet: save one from the options arrow)", false, false);
        menu.addSeparator();
        menu.addSubMenu ("My grooves  (" + juce::String (files.size()) + ")", mine, true, nullptr, grooveGroup == 1000 && current < groove::numGrooves, 0);
    }

    menu.addSeparator();
    const bool match = processor.apvts.getRawParameterValue ("GROOVE_MATCH")->load() >= 0.5f;
    const bool matchDrums = processor.apvts.getRawParameterValue ("DRUM_MATCH")->load() >= 0.5f;
    menu.addItem (5000, "Match my time signature (" + sigName + ")", true, match);
    menu.addItem (5001, "Match the drum pattern to the groove", true, matchDrums);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grooveStepper),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this), files = userGrooveFiles()] (int result)
                        {
                            if (safe == nullptr || result <= 0)
                                return;

                            if (result == 5000 || result == 5001)
                            {
                                if (auto* flag = dynamic_cast<juce::AudioParameterBool*> (safe->processor.apvts.getParameter (result == 5000 ? "GROOVE_MATCH" : "DRUM_MATCH")))
                                {
                                    flag->beginChangeGesture();
                                    *flag = ! flag->get();
                                    flag->endChangeGesture();
                                    if (result == 5000)
                                        safe->applyGrooveFromUI (false);
                                    else
                                    {
                                        safe->matchDrumsToGroove (static_cast<int> (safe->processor.apvts.getRawParameterValue ("GROOVE_STYLE")->load()));
                                        safe->refreshRhythmControls();
                                    }
                                }
                                return;
                            }

                            if (result >= 2000 && result < 3000)
                            {
                                const int index = result - 2000;
                                if (index < files.size())
                                    safe->applyUserGroove (files[index]);
                                return;
                            }

                            if (result == groove::noneIndex + 1)
                            {
                                setChoiceParam (safe->processor.apvts, "GROOVE_STYLE", groove::noneIndex);
                                safe->currentGrooveName.clear();
                                safe->grooveGroup = -1;
                                safe->grooveSeed = 1;
                                safe->refreshRhythmControls();
                                safe->applyGrooveFromUI (false);
                                return;
                            }

                            if (result >= 10000)
                            {
                                const bool fromPopular = result < 11000;
                                const int code = result - (fromPopular ? 10000 : 11000);
                                const int style = fromPopular ? code : code % 100;
                                const int group = fromPopular ? 0 : 1 + code / 100;
                                safe->applyBuiltInGroove (style, group);
                            }
                        });
}

void HomeChordsAudioProcessorEditor::applyGrooveFromUI (bool newVariation)
{
    if (newVariation)
        ++grooveSeed;

    timelineComponent.touchSelection();
    const auto& selection = timelineComponent.getSelection();
    const std::vector<juce::Uuid> scope = grooveOnlySelected ? selection : std::vector<juce::Uuid> {};

    const int style = static_cast<int> (processor.apvts.getRawParameterValue ("GROOVE_STYLE")->load());

    if (processor.applyGroove (style, grooveSeed, scope))
    {
        timelineComponent.refreshFromModel();
        refreshPlaybackControls();
        refreshHeaderTexts();
    }
}

void HomeChordsAudioProcessorEditor::showGroovePanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 262, homeUI::cyan);
    const auto reapply = [this] { applyGrooveFromUI (false); };
    const auto percent = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };

    const auto choiceParam = [this] (const char* id)
    {
        return std::pair<std::function<int()>, std::function<void (int)>> {
            [this, id] { return static_cast<int> (processor.apvts.getRawParameterValue (id)->load()); },
            [this, id] (int i)
            {
                if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id)))
                {
                    p->beginChangeGesture();
                    *p = i;
                    p->endChangeGesture();
                }
                applyGrooveFromUI (false);
            } };
    };

    panel->addHeader ("GROOVE OPTIONS");
    panel->addSliderRow ("AMOUNT", "GROOVE_MIX", percent, reapply);
    panel->addSliderRow ("SWING", "GROOVE_SWING", percent, reapply);
    panel->addSliderRow ("HUMANIZE", "GROOVE_HUMAN", [] (double v) { return v < 0.01 ? juce::String ("off") : (std::abs (v - 0.5) < 0.01 ? juce::String ("normal") : juce::String (juce::roundToInt (v * 200.0)) + "%"); }, reapply);

    const auto bass = choiceParam ("GROOVE_BASS");
    panel->addChoiceRow ("BASS", { "Groove's own", "Root", "3rd", "5th" }, bass.first, bass.second);
    const auto fill = choiceParam ("GROOVE_FILL");
    panel->addChoiceRow ("FILL", { "Off", "Every 2 bars", "Every 4 bars", "Every 8 bars" }, fill.first, fill.second);

    panel->addFlagRow ("Match my time signature", processor.apvts.getRawParameterValue ("GROOVE_MATCH")->load() >= 0.5f,
                       [this] (bool on)
                       {
                           if (auto* flag = dynamic_cast<juce::AudioParameterBool*> (processor.apvts.getParameter ("GROOVE_MATCH")))
                           {
                               flag->beginChangeGesture();
                               *flag = on;
                               flag->endChangeGesture();
                           }
                           applyGrooveFromUI (false);
                       });
    panel->addToggleRow ("Pick the drum pattern with the groove", "DRUM_MATCH");
    panel->addFlagRow ("Only the selected chords (if any)", grooveOnlySelected, [this] (bool on) { grooveOnlySelected = on; });
    panel->addButtonRow ("New variation", [this] { applyGrooveFromUI (true); });
    panel->addButtonRow ("Save as my groove...", [this] { saveUserGroove(); });
    panel->addButtonRow ("Plain chords", [this]
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter ("GROOVE_STYLE")))
        {
            p->beginChangeGesture();
            *p = groove::noneIndex;
            p->endChangeGesture();
            currentGrooveName.clear();
            grooveGroup = -1;
            grooveSeed = 1;
            refreshRhythmControls();
            applyGrooveFromUI (false);
        }
    });
    panel->addNote ("Changes apply as you move them. Amount: left = a light touch, middle = the groove as written, right = extra chops. Ctrl+Z undoes it.");
    panel->finish();
    showPanel (std::move (panel), grooveMenuButton);
}

void HomeChordsAudioProcessorEditor::showArpPanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 262, homeUI::cyan);
    panel->addHeader ("ARPEGGIO");

    const auto itemsOf = [] (const homeUI::StepperBox& box)
    {
        juce::StringArray items;
        for (int i = 0; i < box.getNumItems(); ++i)
            items.add (box.getItemText (i));
        return items;
    };

    // The values live in the (hidden) boxes, which apply them to the selected chords or all.
    const auto addRow = [&] (const juce::String& label, homeUI::StepperBox& box)
    {
        panel->addChoiceRow (label, itemsOf (box),
                             [&box] { return box.getSelectedItemIndex(); },
                             [&box] (int index) { box.setSelectedItemIndex (index, juce::sendNotificationSync); });
    };

    addRow ("DIRECTION", arpModeBox);
    addRow ("SPEED", arpRateBox);
    addRow ("GATE", gateBox);
    panel->addNote ("Applies to the selected chords, or to every chord when none is selected.");
    panel->finish();
    showPanel (std::move (panel), arpMenuButton);
}

void HomeChordsAudioProcessorEditor::refreshLayerButtons()
{
    tooltipWindow.setMillisecondsBeforeTipAppears (processor.apvts.getRawParameterValue ("TOOLTIPS")->load() >= 0.5f ? 1500 : 2000000000);

    const bool varyOn = processor.apvts.getRawParameterValue ("LAYER_VARY")->load() >= 0.5f;
    juce::ignoreUnused (varyOn);   // the amount strip is a trigger: it only flashes when clicked
}

void HomeChordsAudioProcessorEditor::showLayerPanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 262, homeUI::green);
    panel->addHeader ("MELODY", "LAYER_ON");
    panel->addSliderRow ("OCTAVE", "LAYER_OCT", [] (double v) { return v < 0.5 ? juce::String ("with chord") : "+" + juce::String (static_cast<int> (v)) + " oct"; });
    panel->addSliderRow ("BUSY", "LAYER_BUSY", [] (double v) { return juce::String (static_cast<int> (v)) + " %"; });
    panel->addSliderRow ("REPEAT", "LAYER_REPEAT", [] (double v) { return juce::String (static_cast<int> (v)) + " %"; });
    panel->addSliderRow ("LEAPS", "LAYER_LEAP", [] (double v) { return juce::String (static_cast<int> (v)) + " %"; });
    panel->addStepperRow ("LENGTH", "LAYER_LEN");
    panel->addSliderRow ("VELOCITY", "LAYER_VEL", [] (double v) { return juce::String (static_cast<int> (v)); });
    panel->addToggleRow ("Keep playing over rests", "LAYER_OVERREST");
    panel->addToggleRow ("Variation also moves the dials", "LAYER_VARY");
    panel->addToggleRow ("Send on its own MIDI channel", "MELODY_MIDI");
    panel->addSliderRow ("MIDI CH", "MELODY_CHANNEL", [] (double v) { return "Ch " + juce::String (static_cast<int> (v)); });
    panel->addSegmentedRow ("VARIATION", { "Subtle", "Medium", "Wild" }, "LAYER_VARYAMT");
    panel->addButtonRow ("New variation", [this] { processor.layerNewVariation(); });
    auto* raw = panel.get();
    panel->addButtonRow ("Reset to default", [this, raw] { processor.layerResetToDefaults(); raw->refreshAll(); });
    panel->addNote ("A melody that follows the key, the chords and the time signature. Lower Busy for a sparser, singable line.");
    panel->finish();
    showPanel (std::move (panel), melodyMenuButton);
}

void HomeChordsAudioProcessorEditor::showSoundPanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 300, homeUI::cyan);
    panel->addHeader ("SOUND");
    panel->addSoundRow ("CHORDS", "SOUND_CHORDS", "SOUND_CHORDS_MUTE", "SOUND_CHORDS_SOLO", "SOUND_CHORDS_VOL", "SOUND_CHORDS_OCT");
    panel->addSoundRow ("MELODY", "SOUND_MELODY", "SOUND_MELODY_MUTE", "SOUND_MELODY_SOLO", "SOUND_MELODY_VOL", "SOUND_MELODY_OCT");
    panel->addSoundRow ("BASS", "SOUND_BASS", "SOUND_BASS_MUTE", "SOUND_BASS_SOLO", "SOUND_BASS_VOL", "SOUND_BASS_OCT");
    panel->addSoundRow ("DRUMS", "DRUM_KIT", "SOUND_DRUMS_MUTE", "SOUND_DRUMS_SOLO", "DRUM_VOL");
    panel->addHeader ("FEEL");
    panel->addToggleWithAmount ("Legato (notes join, no re-attack)", "SOUND_LEGATO", "OVERLAP", "SOUND_LEGATO_AMT",
                                [] (double v) { return juce::String (static_cast<int> (v)) + "%"; });
    panel->addToggleWithAmount ("Glide / portamento (pitch slides)", "SOUND_GLIDE", "TIME", "SOUND_GLIDE_AMT",
                                [] (double v) { return juce::String (static_cast<int> (30.0 * std::pow (800.0 / 30.0, v / 100.0))) + " ms"; });
    auto* raw = panel.get();
    panel->addButtonRow ("Reset sounds", [this, raw]
    {
        for (const char* id : { "SOUND_LEGATO", "SOUND_LEGATO_AMT", "SOUND_GLIDE", "SOUND_GLIDE_AMT", "SOUND_CHORDS", "SOUND_MELODY", "SOUND_BASS",
                                "SOUND_CHORDS_VOL", "SOUND_MELODY_VOL", "SOUND_BASS_VOL",
                                "SOUND_CHORDS_MUTE", "SOUND_MELODY_MUTE", "SOUND_BASS_MUTE",
                                "SOUND_CHORDS_SOLO", "SOUND_MELODY_SOLO", "SOUND_BASS_SOLO",
                                "SOUND_CHORDS_OCT", "SOUND_MELODY_OCT", "SOUND_BASS_OCT",
                                "DRUM_KIT", "DRUM_VOL", "SOUND_DRUMS_MUTE", "SOUND_DRUMS_SOLO" })
            if (auto* p = processor.apvts.getParameter (id))
                p->setValueNotifyingHost (p->getDefaultValue());
        raw->refreshAll();
    });
    panel->addNote ("M = mute, S = solo, fader = volume, octave = shift this sound up or down: only what you hear, MIDI is unaffected. Legato and glide shape the Melody and Bass lines. Bass = lowest chord note.");
    panel->finish();
    showPanel (std::move (panel), soundButton);
}

bool HomeChordsAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("mid;midi;MID;MIDI"))
            return true;

    return false;
}

void HomeChordsAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("mid;midi;MID;MIDI"))
        {
            importMidiChords (juce::File (f));
            return;
        }
}

void HomeChordsAudioProcessorEditor::importMidiChords (const juce::File& file)
{
    auto result = midiimport::importFile (file, processor.getBeatsPerBar());

    if (result.error.isNotEmpty())
    {
        showPanel (std::make_unique<ConfirmPanel> (result.error, "OK", [] (bool) {}), timelineComponent);
        return;
    }

    auto chords = std::make_shared<std::vector<progression::ChordEvent>> (std::move (result.chords));
    const int count = static_cast<int> (chords->size());

    if (processor.progression.isEmpty())
    {
        applyImportedChords (std::move (*chords));
        return;
    }

    // Chords are already on the timeline: loading the file replaces them (one Undo brings them back).
    juce::Component::SafePointer<HomeChordsAudioProcessorEditor> safe (this);
    auto message = "The timeline already has chords. Replace them with the " + juce::String (count) + " chords from \"" + file.getFileName()
                   + "\"? (Undo brings them back.)";
    showPanel (std::make_unique<ConfirmPanel> (message, "Replace", [safe, chords] (bool yes)
    {
        if (yes && safe != nullptr)
            safe->applyImportedChords (std::move (*chords));
    }), timelineComponent);
}

void HomeChordsAudioProcessorEditor::applyImportedChords (std::vector<progression::ChordEvent> chords)
{
    processor.undoManager.beginNewTransaction ("Import MIDI");
    processor.undoManager.perform (new progression::SetEventsAction (processor.progression, std::move (chords)));
    processor.adoptGenerated();
    processor.forgetGroove();
    setChoiceParam (processor.apvts, "GROOVE_STYLE", groove::noneIndex);
    currentGrooveName.clear();
    grooveGroup = -1;
    timelineComponent.clearSelection();
    timelineComponent.refreshFromModel();
    currentPresetName.clear();
    refreshHeaderTexts();
    refreshRhythmControls();
}

void HomeChordsAudioProcessorEditor::resetEverything()
{
    // Hard reset: the plugin goes back to how it looks the first time it is inserted. (Saved "My presets" and
    // "My grooves" are files the user made on purpose, so those stay.)
    timelineComponent.clearSelection();
    processor.resetToFactory();

    // What the editor remembers about the old state.
    currentPresetName.clear();
    presetGroup = -1;
    diceCategory.clear();
    currentGrooveName.clear();
    grooveGroup = -1;
    grooveSeed = 1;
    grooveOnlySelected = true;
    drumGroup = -1;
    drumSignature = -1;
    playbackSignature.fill (-9);
    voiceSignature.fill (-999);
    lastVoicingSig = -1;
    chordsNeedRefresh.store (true, std::memory_order_relaxed);

    // What only lives on screen: the chords / notes view and the window size.
    notesViewButton.setToggleState (true, juce::dontSendNotification);
    timelineComponent.setNotesView (true);
    setSize (defaultWidth, defaultHeight);

    timelineComponent.refreshFromModel();
    refreshHeaderTexts();
    refreshRhythmControls();
    refreshPlaybackControls();
    refreshVoicingScope();
    refreshSmoothButton();
    resized();
    repaint();
}

void HomeChordsAudioProcessorEditor::showSettingsPanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 300, homeUI::cyan);
    panel->setSwitchStyle (true);

    panel->addHeader ("PLAYING");
    panel->addSegmentedRow ("Keyboard", { "Letters", "Numbers", "Both" }, "KEYBOARD_MODE");
    panel->addSegmentedRow ("Spelling", { "Auto", "Sharps", "Flats" }, "NOTE_SPELLING");
    panel->addChoiceDropdownRow ("Snap", "SNAP");
    panel->addChoiceDropdownRow ("Default octave", "HOME_OCTAVE");
    panel->addToggleRow ("Smooth voicing", "AUTO_INVERSION");
    panel->addToggleRow ("Next-chord hints", "HINTS");

    panel->addHeader ("SELECTION");
    panel->addSliderRow ("Dim other chords", "SELECT_DIM", [] (double v) { return v < 0.5 ? juce::String ("off") : juce::String (static_cast<int> (v)) + " %"; },
                         [this] { timelineComponent.repaint(); });
    panel->addToggleRow ("Never auto-deselect", "AUTO_DESEL_OFF");
    panel->addNumberDropdownRow ("Deselect after", "AUTO_DESEL_SECS", "", " sec");

    panel->addHeader ("SOUND");
    panel->addToggleRow ("Built-in preview sound", "PREVIEW_ON");
    panel->addSliderRow ("Preview volume", "PREVIEW_GAIN", [] (double v) { return v <= -47.9 ? juce::String ("-inf") : juce::String (v, 1) + " dB"; });

    panel->addHeader ("MIDI OUT");
    panel->addNumberDropdownRow ("Chords channel", "MIDI_CHANNEL", "Channel ");
    panel->addToggleWithChannel ("Melody on its own channel", "MELODY_MIDI", "Melody channel", "MELODY_CHANNEL");
    panel->addToggleRow ("Drums on channel 10", "DRUM_MIDI");

    panel->addHeader ("DISPLAY");
    panel->addToggleRow ("Tooltips", "TOOLTIPS");

    panel->addButtonRow ("Reset all", [this]
    {
        // Straight away, no confirmation: the timeline is undoable, and every setting goes back to its default.
        juce::Component::SafePointer<HomeChordsAudioProcessorEditor> safe (this);

        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->resetEverything();
        });
    }, juce::Colour (0xffe05a5a));

    panel->finish();
    showPanel (std::move (panel), settingsButton);
}

void HomeChordsAudioProcessorEditor::showMetronomePanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 262, homeUI::cyan);
    panel->addHeader ("METRONOME", "METRO_ON");
    panel->addStepperRow ("SOUND", "METRO_SOUND");
    panel->addSliderRow ("VOLUME", "METRO_VOL", [] (double v) { return juce::String (static_cast<int> (v)) + " %"; });
    panel->addSegmentedRow ("COUNT-IN", { "Off", "1 bar", "2 bars" }, "METRO_COUNTIN");
    panel->addNote ("Clicks while the timeline plays. The first beat of each bar is louder. A count-in plays before Play starts the timeline.");
    panel->finish();
    showPanel (std::move (panel), tempoBox);
}

void HomeChordsAudioProcessorEditor::showDrumsPanel()
{
    auto panel = std::make_unique<homeUI::SettingsPanel> (processor.apvts, 272, homeUI::amber);
    const auto percent = [] (double v) { return juce::String (static_cast<int> (v)) + " %"; };
    panel->addHeader ("DRUMS", "DRUMS_ON");
    panel->addStepperRow ("KIT", "DRUM_KIT");
    panel->addSliderRow ("SWING", "DRUM_SWING", percent);
    panel->addSliderRow ("HUMANIZE", "DRUM_HUMAN", percent);
    panel->addSliderRow ("DENSITY", "DRUM_DENSITY", percent);
    panel->addSliderRow ("VOLUME", "DRUM_VOL", [] (double v) { return juce::String (v, 1) + " dB"; });
    panel->addToggleRow ("Drum fill at the end of a phrase", "DRUM_FILL");
    panel->addStepperRow ("FILL EVERY", "DRUM_FILL_EVERY");
    panel->addToggleRow ("Pick the drum pattern with the groove", "DRUM_MATCH");
    panel->addToggleRow ("Also send as MIDI (channel 10)", "DRUM_MIDI");
    panel->addNote ("Drums follow the timeline: they start, stop and loop with it. They play through the preview output. Density thins out hats and ghost notes (kick, snare and clap stay).");
    panel->finish();
    showPanel (std::move (panel), drumsMenuButton);
}

void HomeChordsAudioProcessorEditor::showDrumPatternMenu()
{
    juce::PopupMenu menu;
    const int current = static_cast<int> (processor.apvts.getRawParameterValue ("DRUM_PATTERN")->load());
    const int sig = static_cast<int> (processor.apvts.getRawParameterValue ("TIME_SIG")->load());
    const juce::String sigName = timesig::info (sig).name;
    const auto label = [] (int i) { return juce::String (drums::pattern (i).name) + "   (" + drums::pattern (i).note + ")"; };
    const auto code = [] (int group, int index) { return index + 1 + 1000 * (group + 1); };

    const auto forSig = drumsForSignature (sig);

    // Popular in this time signature
    {
        juce::PopupMenu popular;
        int n = 0;
        bool popularHasCurrent = false;
        for (const int i : forSig)
            if (drums::pattern (i).popularity >= 4 && n < 12)
            {
                popular.addItem (code (0, i), label (i), true, i == current);
                popularHasCurrent = popularHasCurrent || i == current;
                ++n;
            }
        if (n == 0)
            for (const int i : forSig)
                if (n < 6) { popular.addItem (code (0, i), label (i), true, i == current); popularHasCurrent = popularHasCurrent || i == current; ++n; }
        menu.addSubMenu ("Popular in " + sigName + " (" + juce::String (n) + ")", popular, true, nullptr, popularHasCurrent, 0);
    }
    menu.addSeparator();

    const auto categories = drumCategories();
    for (size_t c = 0; c < categories.size(); ++c)
    {
        juce::PopupMenu sub;
        int n = 0;
        bool hasCurrent = false;
        for (const int i : forSig)
            if (juce::String (drums::pattern (i).category) == categories[c])
            {
                sub.addItem (code (1 + static_cast<int> (c), i), label (i), true, i == current);
                hasCurrent = hasCurrent || i == current;
                ++n;
            }
        if (n > 0)
            menu.addSubMenu (categories[c] + " (" + juce::String (n) + ")", sub, true, nullptr, hasCurrent, 0);
    }

    // Everything written for the other time signatures.
    menu.addSeparator();
    {
        juce::PopupMenu others;
        bool othersHasCurrent = false;
        for (int t = 0; t < timesig::count; ++t)
        {
            if (t == sig)
                continue;
            juce::PopupMenu sub;
            bool subHasCurrent = false;
            for (const int i : drumsForSignature (t))
            {
                sub.addItem (code (500 + t, i), label (i), true, i == current);
                subHasCurrent = subHasCurrent || i == current;
            }
            othersHasCurrent = othersHasCurrent || subHasCurrent;
            if (sub.getNumItems() > 0)
                others.addSubMenu (juce::String (timesig::info (t).name) + " (" + juce::String (static_cast<int> (drumsForSignature (t).size())) + ")", sub, true, nullptr, subHasCurrent, 0);
        }
        menu.addSubMenu ("Other time signatures", others, true, nullptr, othersHasCurrent, 0);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&drumPatternStepper),
                        [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this)] (int result)
                        {
                            if (safe == nullptr || result <= 0)
                                return;

                            const int group = result / 1000 - 1;
                            const int index = result % 1000 - 1;
                            if (index < 0 || index >= drums::numPatterns)
                                return;

                            setChoiceParam (safe->processor.apvts, "DRUM_PATTERN", index);
                            safe->drumGroup = group;
                            safe->refreshRhythmControls();
                        });
}

void HomeChordsAudioProcessorEditor::stepDrumPattern (int delta)
{
    // The order the arrows walk: popular for this time signature first, then each family in menu order.
    const int sig = static_cast<int> (processor.apvts.getRawParameterValue ("TIME_SIG")->load());
    const auto forSig = drumsForSignature (sig);
    struct Entry { int index; int group; };
    std::vector<Entry> entries;

    int popular = 0;
    for (const int i : forSig)
        if (drums::pattern (i).popularity >= 4 && popular < 12) { entries.push_back ({ i, 0 }); ++popular; }
    if (popular == 0)
        for (const int i : forSig)
            if (popular < 6) { entries.push_back ({ i, 0 }); ++popular; }

    const auto categories = drumCategories();
    for (size_t c = 0; c < categories.size(); ++c)
        for (const int i : forSig)
            if (juce::String (drums::pattern (i).category) == categories[c])
                entries.push_back ({ i, 1 + static_cast<int> (c) });

    if (entries.empty())
        return;

    const int pattern = static_cast<int> (processor.apvts.getRawParameterValue ("DRUM_PATTERN")->load());
    int current = -1;
    for (size_t i = 0; i < entries.size() && current < 0; ++i)
        if (entries[i].index == pattern && entries[i].group == drumGroup)
            current = static_cast<int> (i);
    for (size_t i = 0; i < entries.size() && current < 0; ++i)
        if (entries[i].index == pattern)
            current = static_cast<int> (i);

    const int count = static_cast<int> (entries.size());
    const int next = current < 0 ? (delta > 0 ? 0 : count - 1) : (current + delta + count) % count;
    setChoiceParam (processor.apvts, "DRUM_PATTERN", entries[static_cast<size_t> (next)].index);
    drumGroup = entries[static_cast<size_t> (next)].group;
    refreshRhythmControls();
}

// "HC D-Major 4341 (12-45am 7-12-26)": key and scale, the scale degree of every chord on the timeline (rests skipped;
// x = not in the scale), then the time and date of the export.
juce::String HomeChordsAudioProcessorEditor::exportBaseName() const
{
    const auto keyNames = musictheory::getAllKeyNames();
    const int tonic = processor.getKeyTonicPitchClass();
    const auto keyName = keyNames[juce::jlimit (0, keyNames.size() - 1, tonic)];

    std::array<int, 8> intervals {};
    const int degreeCount = musictheory::getScaleIntervals (processor.getScaleType(), intervals);

    juce::String degrees;
    for (int i = 0; i < processor.progression.size(); ++i)
    {
        const auto event = processor.progression.getEvent (i);
        if (event.rest)
            continue;

        const int offset = ((event.rootPitchClass - tonic) % 12 + 12) % 12;
        int found = -1;
        for (int d = 0; d < degreeCount && found < 0; ++d)
            if (intervals[static_cast<size_t> (d)] == offset)
                found = d;

        degrees << (found >= 0 ? juce::String (found + 1) : juce::String ("x"));
    }

    const auto now = juce::Time::getCurrentTime();
    const auto stamp = juce::String (now.getHoursInAmPmFormat()) + "-" + juce::String (now.getMinutes()).paddedLeft ('0', 2)
                       + (now.isAfternoon() ? "pm" : "am") + " "
                       + juce::String (now.getDayOfMonth()) + "-" + juce::String (now.getMonth() + 1) + "-" + juce::String (now.getYear() % 100).paddedLeft ('0', 2);

    return juce::File::createLegalFileName ("HC " + keyName + "-" + musictheory::getScaleName (processor.getScaleType())
                                            + (degrees.isNotEmpty() ? " " + degrees : juce::String())
                                            + " (" + stamp + ")");
}

void HomeChordsAudioProcessorEditor::exportMidiWithDialog()
{
    if (processor.progression.isEmpty())
        return;

    const auto fileName = exportBaseName();

    fileChooser = std::make_unique<juce::FileChooser> ("Export progression as a MIDI file",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                           .getChildFile (fileName + ".mid"),
                                                       "*.mid;*.midi");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (chooserFlags, [safe = juce::Component::SafePointer<HomeChordsAudioProcessorEditor> (this)]
                                      (const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;

        auto destination = chooser.getResult();

        if (destination == juce::File())
            return;   // cancelled

        if (! destination.hasFileExtension ("mid;midi"))
            destination = destination.withFileExtension ("mid");

        const auto midiFile = midiexport::buildMidiFile (safe->processor.progression, safe->processor.getExportSettings());

        if (! midiexport::writeMidiFile (midiFile, destination))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed",
                                                    "Couldn't write " + destination.getFullPathName());
    });
}

// Called when the drag tile is pulled: writes the progression to a temp .mid
// and hands its path to the OS drag-and-drop. An empty File cancels the drag.
juce::File HomeChordsAudioProcessorEditor::writeDragFile()
{
    if (processor.progression.isEmpty())
        return {};

    const auto fileName = exportBaseName();

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("Home-Chords")
                          .getChildFile (fileName + ".mid");

    const auto midiFile = midiexport::buildMidiFile (processor.progression, processor.getExportSettings());

    return midiexport::writeMidiFile (midiFile, file) ? file : juce::File();
}

// The chords the copy icon takes: the selected ones, or every chord when nothing is selected. Moved back so the first one
// starts at the start of its bar.
progression::ProgressionModel HomeChordsAudioProcessorEditor::chordsToCopy() const
{
    std::vector<progression::ChordEvent> chosen;
    const auto& selection = timelineComponent.getSelection();

    for (const auto& event : processor.progression.getEvents())
        if (selection.empty() || std::find (selection.begin(), selection.end(), event.id) != selection.end())
            chosen.push_back (event);

    if (! chosen.empty())
    {
        const double barLength = processor.getBeatsPerBar();
        double first = chosen.front().startBeats;
        for (const auto& e : chosen) first = std::min (first, e.startBeats);
        const double shift = barLength > 0.0 ? std::floor (first / barLength + 1.0e-9) * barLength : 0.0;
        for (auto& e : chosen) e.startBeats -= shift;
    }

    progression::ProgressionModel model;
    model.setEvents (std::move (chosen));
    return model;
}

juce::File HomeChordsAudioProcessorEditor::writeCopyFile()
{
    if (processor.progression.isEmpty())
        return {};

    const auto model = chordsToCopy();
    if (model.isEmpty())
        return {};

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("Home-Chords")
                          .getChildFile (exportBaseName() + (timelineComponent.getSelection().empty() ? "" : " selection") + ".mid");

    return midiexport::writeMidiFile (midiexport::buildMidiFile (model, processor.getExportSettings()), file) ? file : juce::File();
}

void HomeChordsAudioProcessorEditor::copyChordNames()
{
    const auto model = chordsToCopy();
    juce::StringArray names;

    for (const auto& e : model.getEvents())
        names.add (e.rest ? juce::String ("-") : timelineComponent.chordLabel (e));

    juce::SystemClipboard::copyTextToClipboard (names.joinIntoString (" | "));
}

// Outlines the chords that commonly follow the last chord played or placed.
// "Last" is whichever happened most recently: a live key press, or the
// timeline changing (a dropped card, a preset, an undo).
void HomeChordsAudioProcessorEditor::updateHints (juce::uint32 triggeredSlots, juce::uint32 activeSlots)
{
    const auto freshSlots = triggeredSlots | (activeSlots & ~previousActiveMask);
    previousActiveMask = activeSlots;

    if (freshSlots != 0)
    {
        for (int i = musictheory::maxDiatonicSlots - 1; i >= 0; --i)
        {
            if ((freshSlots & (1u << static_cast<unsigned> (i))) != 0)
            {
                lastPlayedSlot = i;
                break;
            }
        }
    }

    const auto revision = processor.progression.getRevision();
    if (revision != lastSeenRevision)
    {
        lastSeenRevision = revision;
        lastHintSourceWasLive = false;
    }

    if (freshSlots != 0)
        lastHintSourceWasLive = true;

    int fromDegree = -1;

    if (lastHintSourceWasLive)
    {
        // A card holding a borrowed chord isn't a diatonic degree: no hints from it.
        fromDegree = processor.getSlotColourIndex (lastPlayedSlot) >= 0 ? -1 : lastPlayedSlot;
    }
    else if (! processor.progression.isEmpty())
    {
        // The chord that ends last is the one the next chord follows.
        double latestEnd = -1.0;
        for (int i = 0; i < processor.progression.size(); ++i)
        {
            const auto& event = processor.progression.getEvent (i);
            if (event.endBeats() > latestEnd)
            {
                latestEnd = event.endBeats();
                fromDegree = event.scaleDegree;   // -1 for a colour chord: no hints
            }
        }
    }
    else
    {
        fromDegree = processor.getSlotColourIndex (lastPlayedSlot) >= 0 ? -1 : lastPlayedSlot;
    }

    const bool hintsOn = processor.apvts.getRawParameterValue ("HINTS")->load() >= 0.5f;
    const auto scale = processor.getScaleType();

    // Only touch the cards when something that affects them changed.
    const int signature = ((hintsOn ? 1 : 0) * 1000 + (fromDegree + 1) * 20 + static_cast<int> (scale)) * 10 + currentSlotCount;
    if (signature == hintSignature)
        return;

    hintSignature = signature;

    for (auto& card : chordCards)
        card.setSuggestion (0, {});

    if (! hintsOn || fromDegree < 0)
        return;

    for (const auto& suggestion : musictheory::suggestNext (fromDegree, scale))
        if (suggestion.scaleDegree < currentSlotCount)
            chordCards[static_cast<size_t> (suggestion.scaleDegree)].setSuggestion (suggestion.rank, suggestion.reason);
}

