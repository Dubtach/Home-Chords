#include <catch2/catch_test_macros.hpp>
#include "Midi/MidiImport.h"

namespace
{
    void addChord (juce::MidiMessageSequence& s, double startBeat, double lenBeats, std::initializer_list<int> notes, int ppq = 480)
    {
        for (int n : notes)
        {
            s.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 90), startBeat * ppq);
            s.addEvent (juce::MidiMessage::noteOff (1, n), (startBeat + lenBeats) * ppq);
        }
    }
}

TEST_CASE ("a MIDI file of chords with a melody on top becomes the right chords", "[midi][import]")
{
    juce::MidiMessageSequence track;
    addChord (track, 4.0, 4.0, { 48, 60, 64, 67 });        // C   (the song starts in bar 2)
    addChord (track, 8.0, 4.0, { 45, 57, 60, 64 });        // Am
    addChord (track, 12.0, 4.0, { 41, 57, 60, 65 });       // F
    addChord (track, 16.0, 4.0, { 43, 59, 62, 67, 65 });   // G7 (with the 7th)
    for (int i = 0; i < 16; ++i)                           // a running eighth-note melody on top
        addChord (track, 4.0 + i * 0.5, 0.5, { 72 + (i % 3) * 2 });
    track.sort();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (track);

    const auto r = midiimport::importMidi (file, 4.0);
    REQUIRE (r.error.isEmpty());
    REQUIRE (r.chords.size() >= 4);

    // moved back to bar 1
    REQUIRE (r.chords.front().startBeats == 0.0);
    REQUIRE (r.chords.front().rootPitchClass == 0);
    REQUIRE (r.chords.front().quality == musictheory::ChordQuality::Major);

    bool sawAm = false, sawF = false, sawG = false;
    for (const auto& c : r.chords)
    {
        if (c.rootPitchClass == 9 && c.quality == musictheory::ChordQuality::Minor) sawAm = true;
        if (c.rootPitchClass == 5 && c.quality == musictheory::ChordQuality::Major) sawF = true;
        if (c.rootPitchClass == 7 && c.quality == musictheory::ChordQuality::Major) sawG = true;
    }
    REQUIRE (sawAm);
    REQUIRE (sawF);
    REQUIRE (sawG);
    REQUIRE (r.lengthBeats == 16.0);
}

TEST_CASE ("an empty or note-less MIDI file is refused with a message", "[midi][import]")
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
    file.addTrack (track);
    REQUIRE (midiimport::importMidi (file, 4.0).error.isNotEmpty());
}

TEST_CASE ("the drum channel is not read as chords", "[midi][import]")
{
    juce::MidiMessageSequence track;
    for (int i = 0; i < 8; ++i)
    {
        track.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), i * 480.0);
        track.addEvent (juce::MidiMessage::noteOff (10, 36), i * 480.0 + 200);
    }
    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (track);
    REQUIRE (midiimport::importMidi (file, 4.0).error.isNotEmpty());
}
