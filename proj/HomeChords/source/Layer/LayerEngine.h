#pragma once

#include "../Progression/ChordEvent.h"
#include <vector>

// =============================================================================
// The Layer: a generated MELODY that plays above the chords and follows them.
//
//  * It lives in the song's key (scale mask) and the register above the chords.
//  * Phrases are two bars long (bar length comes from the time signature) with a
//    contour (arch, rise, fall, wave); the line moves mostly by step with the odd
//    leap, strong beats / long notes land on chord tones, and every phrase ends
//    on a long root or third (the last phrase on the root; a first phrase may end "open" on the fifth or third,
//    like a question that the next phrase answers). A new chord always starts on one of its own tones.
//  * The time signature decides where the strong beats are (3/4: beat 1; 5/4: 3+2; 7/8: 2+2+3 ...), and
//    bars of 4 or 3 beats often use ready-made rhythm figures (dotted, syncopated, pickups).
//  * Rhythm comes from a one-bar cell (mixed note lengths, rests, off-beat
//    entries) that is repeated, answered and varied, so the line has a motif.
//  * Velocity follows the beat, the phrase shape and the note length; note length
//    follows the "length feel".
//  * Over rests / muted chords the melody can keep going (option): it then borrows the nearest
//    sounding chord for its note choices. Notes carry across a chord change only if they are
//    also a tone of the next chord.
//
// Pure function: the same input always gives the same notes, so playback, the
// timeline lane and the MIDI export all agree. "New variation" = another seed.
// =============================================================================

namespace layer
{
    enum Length { Short = 0, Mixed, Long, numLengths };

    const char* lengthName (int length) noexcept;

    struct Settings
    {
        bool on = false;
        int octave = 1;        // 0..3: how far above the chords' top note the melody sits
        int busy = 30;         // 0..100: 0 = few long notes, 100 = busy
        int repeat = 60;       // 0..100: how much a phrase repeats / answers its own motif
        int leaps = 20;        // 0..100: how often it jumps instead of stepping
        int length = Mixed;    // note length feel
        int velocity = 80;     // 1..127
        bool overRests = true; // true: the melody keeps going over rests / muted chords (using the nearest chord's notes)
        int seed = 1;
        int scaleMask = 0;     // bit n = pitch class n is in the key (0 = chromatic)
        double beatsPerBar = 4.0;
        double pulse = 1.0;    // beats per felt pulse of the time signature: 1.5 for 12/8 and 9/8, 0.5 for 7/8 and 5/8, else 1

        bool operator== (const Settings& o) const noexcept
        {
            return on == o.on && octave == o.octave && busy == o.busy && repeat == o.repeat && leaps == o.leaps
                && length == o.length && velocity == o.velocity && seed == o.seed && scaleMask == o.scaleMask
                && beatsPerBar == o.beatsPerBar && pulse == o.pulse && overRests == o.overRests;
        }
    };

    struct Note
    {
        double start = 0.0;    // absolute beats
        double length = 0.0;
        int pitch = 60;
        int velocity = 80;
    };

    // `voiced[i]` = the notes (ascending) that events[i] sounds. Disabled events (rests, muted chords)
    // get no melody unless `overRests` is on. Result is sorted by start.
    std::vector<Note> generate (const std::vector<progression::ChordEvent>& events,
                                const std::vector<std::vector<int>>& voiced, const Settings& settings);
}
