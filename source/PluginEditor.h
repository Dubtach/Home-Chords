#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "Shared/HomeSeriesUI.h"
#include "Shared/MidiDragTile.h"
#include "Shared/SettingsPanel.h"
#include "Timeline/TimelineComponent.h"

// =============================================================================
// Home-Chords editor -- compact layout, top to bottom (v10):
//
//   header     brand | MIDI lamp ......... [Key | Scale]  [Export | Drag MIDI]
//   chords     the seven chord cards (play them, drag them onto the timeline,
//              right-click for quality / extension / borrowed chords)
//   style      [scope | Rhythm | arpeggio direction, rate, gate]   [groove | wand]   [preset | save | dice]
//   timeline   drop cards on it, select / move / resize / drag out; time-
//              signature chip in the corner; right-click a chord for its menu
//   footer     [Voicing: octave, spread, bass, smooth]  [metronome+tempo, transport]  [Drums box] [Vel/Hum/Prev/Var dials]
//
// Every group of controls is one box with the same border and the same flat
// controls inside. Parameters that are shown in another form (key, scale,
// rhythm, bass, spread, ...) still live in hidden combo boxes that carry the
// APVTS attachments; the visible controls drive those.
//
// Keyboard: A-J and/or 1-7 and/or the numpad 1-7 play chords. Chord keys are
// polled every frame with KeyPress::isKeyCurrentlyDown (the only reliable way
// to track several keys held at once) and are ignored while Ctrl/Cmd/Alt is
// held, so the editing shortcuts (undo, select all, ...) never sound a chord.
// Those shortcuts are discrete keyPressed events -- see keyPressed().
// =============================================================================

class HomeChordsAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        public juce::DragAndDropContainer,
                                        public juce::FileDragAndDropTarget,
                                        private juce::Timer,
                                        private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int defaultWidth = 940;
    static constexpr int defaultHeight = 386;
    static constexpr int minWidth = 900;
    static constexpr int minHeight = 342;

    explicit HomeChordsAudioProcessorEditor (HomeChordsAudioProcessor&);
    ~HomeChordsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool keyStateChanged (bool isKeyDown) override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;
    void mouseDown (const juce::MouseEvent&) override;

    // A .mid file dropped on the plugin: its chords are read onto the timeline.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void saveUserPreset();   // (also reachable from the dice ▾ menu)

    // Settings > Reset all: the timeline and every parameter back to a fresh start.
    void resetEverything();

private:
    HomeChordsAudioProcessor& processor;
    homeUI::CompactLookAndFeel compactLookAndFeel;   // declared before the children that use it

    std::array<homeUI::ChordCard, musictheory::maxDiatonicSlots> chordCards;
    int currentSlotCount = 7;

    // Hidden combo boxes: they hold the parameters (through the attachments) for
    // controls that are drawn differently. Never shown.
    homeUI::StepperBox keyBox, scaleBox, timeSigBox, snapBox, voicingBox, rhythmBox, bassBox;
    // Visible, flat steppers (they sit inside the style box).
    homeUI::StepperBox arpModeBox, arpRateBox, gateBox;   // hidden value holders; edited from the arp panel
    homeUI::GlyphButton arpMenuButton { homeUI::GlyphButton::Glyph::caret };
    bool arpControlsShown = false;
    void showArpPanel();
    void showLayerPanel();
    void showSoundPanel();
    void showSettingsPanel();
    void refreshLayerButtons();

    // Header.
    homeUI::ValueStepper keyStepper, scaleStepper;
    homeUI::GlyphButton exportButton { homeUI::GlyphButton::Glyph::download, "Export" };
    homeUI::MidiDragTile dragTile;
    homeUI::CopyChordsButton copyButton;

    // Style row.
    homeUI::SegmentedControl rhythmSegments;
    homeUI::ValueStepper presetStepper;
    homeUI::GlyphButton saveButton { homeUI::GlyphButton::Glyph::save };
    homeUI::GlyphButton diceButton { homeUI::GlyphButton::Glyph::dice };
    homeUI::GlyphButton diceMenuButton { homeUI::GlyphButton::Glyph::caret };

    // Style row: groove (rewrites the timeline into a catchier one).
    homeUI::ValueStepper grooveStepper;
    homeUI::GlyphButton grooveApplyButton { homeUI::GlyphButton::Glyph::wand };
    homeUI::GlyphButton grooveMenuButton { homeUI::GlyphButton::Glyph::caret };

    // Footer: drum loop box.
    homeUI::PillToggle drumsToggle { "Drums", homeUI::amber };
    homeUI::Knob drumVolKnob { "Drum volume", homeUI::amber };
    homeUI::GlyphButton drumsMenuButton { homeUI::GlyphButton::Glyph::caret };
    // Top bar: sound picker (Chords / Melody / Bass) and the plugin settings.
    homeUI::GlyphButton soundButton { homeUI::GlyphButton::Glyph::speaker, "Sound" };
    homeUI::GlyphButton settingsButton { homeUI::GlyphButton::Glyph::gear };
    // Melody row (under Drums): the generated top line.
    homeUI::PillToggle melodyToggle { "Melody", homeUI::green, homeUI::PillToggle::Icon::melody };
    homeUI::Knob melodyVolKnob { "Melody volume", homeUI::green };
    homeUI::GlyphButton melodyMenuButton { homeUI::GlyphButton::Glyph::caret };
    homeUI::AmountStrip melodyAmount;
    homeUI::ValueStepper drumPatternStepper;

    // Footer: voicing.
    homeUI::ValueStepper octaveStepper;
    homeUI::GlyphStrip spreadStrip;
    homeUI::SegmentedControl bassSegments;
    homeUI::WaveToggle smoothToggle { homeUI::green };
    homeUI::SmoothTab smoothTab { homeUI::green };   // second Smooth voicing button, beside the chord cards

    // Footer: tempo + transport.
    homeUI::TempoBox tempoBox;
    homeUI::IconButton playStopButton { homeUI::IconButton::Icon::play, homeUI::cyan };
    homeUI::IconButton restartButton  { homeUI::IconButton::Icon::restart, homeUI::cyan };
    homeUI::IconButton loopCheckbox   { homeUI::IconButton::Icon::loop, homeUI::cyan };
    homeUI::IconButton recordButton   { homeUI::IconButton::Icon::record, juce::Colour (0xffff3b4e) };

    // Footer: output + feel.
    homeUI::Knob velocityKnob { "Velocity", homeUI::cyan };
    homeUI::Knob previewKnob  { "Preview", homeUI::cyan };
    homeUI::Knob humanizeTimeKnob { "Humanize", homeUI::purple };
    homeUI::Knob humanizeVelKnob  { "Vel Var", homeUI::purple };

    homeUI::Checkbox hintsCheckbox { homeUI::green };   // hidden: holds the HINTS parameter
    homeUI::GlyphButton clearButton { homeUI::GlyphButton::Glyph::trash };   // under the time-signature chip
    homeUI::GlyphButton restButton { homeUI::GlyphButton::Glyph::rest };       // adds a silent block
    homeUI::GlyphButton notesViewButton { homeUI::GlyphButton::Glyph::eye };  // next to it: chords <-> notes view
    homeUI::Checkbox generateCheckbox { homeUI::purple };   // under the buttons: shows / hides the generate strip
    homeUI::AmountStrip generateStrip;                      // Subtle / Mid / Wild: makes a varied copy after the last chord
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> generateAttachment;
    void refreshGenerateControls();
    homeUI::TimeSigChip timeSigChip;   // sits in the timeline's corner; timeSigBox (hidden) holds the parameter

    timeline::TimelineComponent timelineComponent;

    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ComboBoxAttachment> keyAttachment, scaleAttachment, timeSigAttachment, snapAttachment, voicingAttachment;
    std::unique_ptr<SliderAttachment> velocityAttachment, previewGainAttachment;
    std::unique_ptr<SliderAttachment> humanizeTimeAttachment, humanizeVelAttachment;
    std::unique_ptr<ButtonAttachment> autoInversionAttachment, autoInversionTabAttachment, loopAttachment, hintsAttachment, drumsOnAttachment;
    std::unique_ptr<SliderAttachment> drumVolAttachment, melodyVolAttachment;
    std::unique_ptr<ButtonAttachment> melodyOnAttachment;

    std::unique_ptr<juce::FileChooser> fileChooser;   // kept alive while its async dialog is open
    juce::TooltipWindow tooltipWindow { this, 1500 };

    // Next-chord hint bookkeeping (message thread).
    int lastPlayedSlot = -1;
    juce::uint32 previousActiveMask = 0;
    juce::uint32 lastSeenRevision = 0;
    juce::uint32 lastLoopCheckRevision = 0;
    bool lastHintSourceWasLive = false;
    int hintSignature = -1;

    // Laid out in resized(), drawn in paint().
    juce::Rectangle<float> brandBounds, lampBounds, scopeLabelBounds;
    struct LampHover : juce::Component, juce::SettableTooltipClient { LampHover() { setInterceptsMouseClicks (false, true); } };
    LampHover midiLampHover;   // only carries the tooltip of the green MIDI-out dot
    bool soloShown = false;
    juce::Rectangle<float> keyScaleBox, exportDragBox, styleLeftBox, styleRightBox, voicingBoxBounds, outputBoxBounds, feelBoxBounds;
    juce::Rectangle<float> grooveBoxBounds, drumsBoxBounds;
    juce::Rectangle<int> styleRowBounds;
    juce::Rectangle<float> voicingTitleBounds, outputTitleBounds, feelTitleBounds, octLabelBounds, bassLabelBounds;
    std::vector<juce::Rectangle<float>> dividers, arpDividers;

    std::array<bool, musictheory::maxDiatonicSlots> keyHeldState {};
    std::array<float, musictheory::maxDiatonicSlots> litAmount {};

    std::atomic<bool> chordsNeedRefresh { true };

    void timerCallback() override;
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void refreshChordCards();
    void nudgeOctave (int delta);
    void releaseAllHeldSlots();        // computer-keyboard slots only (e.g. on focus loss)
    void releaseAllMouseSlots();       // mouse-held slots (e.g. editor hidden/closed mid-click)

    void showChordMenu (int slot);
    void startCardDrag (int slot);
    void showTimeSigMenu();
    void showPresetMenu();
    void applyPreset (int presetIndex, int group = -1, bool newVariation = false);   // group: where it was picked from (see presetGroup)
    void showKeyMenu();
    void showScaleMenu();
    void showDiceMenu();
    void rollDice();
    bool presetKeyAware() const;
    bool presetAdapt() const;
    void stepPreset (int delta);
    void applyUserPreset (const juce::File& file);
    juce::File userPresetFolder() const;
    juce::Array<juce::File> userPresetFiles() const;
    void refreshHeaderTexts();

    // Octave, Spread and the Vel / Hum / Var dials follow the timeline selection: with chords
    // selected they show and edit those chords' own values; with none selected they are the
    // global controls (as before).
    void refreshVoicingScope();
    void refreshSmoothButton();
    void showSmoothMenu();
    void applyVoiceToSelection (progression::VoiceField field, double value);
    bool voiceScoped = false;
    std::array<double, 8> voiceSignature { -999, -999, -999, -999, -999, -999, -999, -999 };
    bool syncingVoiceKnobs = false;

    // Groove / metronome / drums.
    void layoutStyleRow();
    void applyGrooveFromUI (bool newVariation);
    void stepGroove (int delta);
    void showGrooveMenu();
    void keepGroove (bool wasGrooved, bool newVariation);
    void applyBuiltInGroove (int style, int group);
    void applyUserGroove (const juce::File& file);
    void saveUserGroove();
    void matchDrumsToGroove (int style);
    void adaptDrumsToTimeSignature();
    juce::File userGrooveFolder() const;
    juce::Array<juce::File> userGrooveFiles() const;
    void showGroovePanel();
    void showMetronomePanel();
    void showDrumsPanel();
    void showDrumPatternMenu();
    void stepDrumPattern (int delta);
    void refreshRhythmControls();
    void showPanel (std::unique_ptr<juce::Component> content, juce::Component& target);
    void importMidiChords (const juce::File& file);
    void applyImportedChords (std::vector<progression::ChordEvent> chords);
    juce::uint32 grooveSeed = 1;
    juce::String currentGrooveName;   // what the Groove box shows (a built-in groove or one of My grooves)
    int grooveGroup = -1;             // 0 = Popular list, 1.. = category, 1000 = My grooves, -1 = unknown: where the arrows continue from
    int drumGroup = -1;               // same idea for the drum pattern arrows
    bool grooveOnlySelected = true;
    int drumSignature = -1;

    juce::String currentPresetName;
    int presetGroup = -1;           // 0 = Popular list, 1.. = mood, 1000 = My presets, -1 = unknown: where the arrows continue from
    int lastVoicingSig = -1;        // the voicing settings the timeline last drew for
    juce::uint32 presetRevision = 0;
    juce::String diceCategory;   // empty = any kind

    juce::String exportBaseName() const;
    void exportMidiWithDialog();
    juce::File writeDragFile();
    juce::File writeCopyFile();            // the selected chords (or all, when none are selected) as a temp .mid
    progression::ProgressionModel chordsToCopy() const;
    void copyChordNames();
    void updateHints (juce::uint32 triggeredSlots, juce::uint32 activeSlots);
    double snapBeatsFromParam() const;

    // Rhythm / Bass / Arp / Gate act on the selected chords, or on all of them
    // when nothing is selected; the boxes show what that scope currently has,
    // and the three arpeggio boxes only appear while they would do something.
    void playbackBoxChanged (progression::PlaybackField field, juce::ComboBox& box);
    void refreshPlaybackControls();
    std::array<int, 10> playbackSignature { -2, -2, -2, -2, -2, -2, -2, -2 };
    juce::String scopeLabel { "ALL CHORDS" };
    bool syncingPlaybackBoxes = false;

    void performUndo();
    void performRedo();
    bool handleEditingKey (const juce::KeyPress&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomeChordsAudioProcessorEditor)
};
