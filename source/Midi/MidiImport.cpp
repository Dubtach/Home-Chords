#include "MidiImport.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace midiimport
{
    namespace
    {
        struct Note { int pitch; double start, end; int velocity; };

        struct Template { musictheory::ChordQuality quality; std::array<int, 3> tones; };

        constexpr Template templates[] =
        {
            { musictheory::ChordQuality::Major,      { 0, 4, 7 } },
            { musictheory::ChordQuality::Minor,      { 0, 3, 7 } },
            { musictheory::ChordQuality::Diminished, { 0, 3, 6 } },
            { musictheory::ChordQuality::Augmented,  { 0, 4, 8 } },
            { musictheory::ChordQuality::Sus2,       { 0, 2, 7 } },
            { musictheory::ChordQuality::Sus4,       { 0, 5, 7 } },
        };

        struct Segment { double start, end; std::array<double, 12> weight {}; int bass = -1; int velocity = 90; };
        struct Guess { int root = 0; musictheory::ChordQuality quality = musictheory::ChordQuality::Major; musictheory::Extension extension = musictheory::Extension::None; double score = -1.0e9; };

        Guess identify (const Segment& s)
        {
            double total = 0.0;
            for (double w : s.weight) total += w;
            Guess best;

            for (int root = 0; root < 12; ++root)
                for (const auto& t : templates)
                {
                    std::array<bool, 12> in {};
                    double score = 0.0;
                    for (int tone : t.tones) in[static_cast<size_t> ((root + tone) % 12)] = true;

                    // an extension tone is added when it carries a fair share of the weight
                    musictheory::Extension ext = musictheory::Extension::None;
                    struct Ext { musictheory::Extension e; int semis; };
                    double bestExtShare = 0.0;
                    for (const Ext& x : { Ext { musictheory::Extension::MinorSeventh, 10 }, Ext { musictheory::Extension::MajorSeventh, 11 },
                                          Ext { musictheory::Extension::Sixth, 9 }, Ext { musictheory::Extension::Ninth, 2 } })
                    {
                        const size_t pc = static_cast<size_t> ((root + x.semis) % 12);
                        if (in[pc]) continue;
                        const double share = s.weight[pc] / juce::jmax (1.0e-9, total);
                        if (share > 0.14 && share > bestExtShare) { bestExtShare = share; ext = x.e; }
                    }

                    if (ext != musictheory::Extension::None)
                    {
                        const int semis = ext == musictheory::Extension::MinorSeventh ? 10 : ext == musictheory::Extension::MajorSeventh ? 11 : ext == musictheory::Extension::Sixth ? 9 : 2;
                        in[static_cast<size_t> ((root + semis) % 12)] = true;
                    }

                    for (size_t pc = 0; pc < 12; ++pc)
                        score += in[pc] ? s.weight[pc] : -0.7 * s.weight[pc];

                    for (int tone : t.tones)   // a missing chord tone costs (but a fifth is the most dispensable)
                        if (s.weight[static_cast<size_t> ((root + tone) % 12)] <= 0.0)
                            score -= tone == 7 ? 0.10 * total : 0.30 * total;

                    if (ext != musictheory::Extension::None) score -= 0.05 * total;   // prefer the plain chord on a tie
                    if (s.bass == root) score += 0.12 * total;
                    // plain major/minor beat the odd ones when the evidence is equal
                    if (t.quality == musictheory::ChordQuality::Major || t.quality == musictheory::ChordQuality::Minor) score += 0.02 * total;

                    if (score > best.score)
                        best = { root, t.quality, ext, score };
                }

            return best;
        }
    }

    Result importMidi (const juce::MidiFile& file, double beatsPerBar)
    {
        Result result;
        const short timeFormat = file.getTimeFormat();

        if (timeFormat <= 0)
        {
            result.error = "This MIDI file uses SMPTE timing, which isn't supported.";
            return result;
        }

        const double ppq = static_cast<double> (timeFormat);
        std::vector<Note> notes;

        for (int t = 0; t < file.getNumTracks(); ++t)
        {
            juce::MidiMessageSequence seq (*file.getTrack (t));
            seq.updateMatchedPairs();

            for (int i = 0; i < seq.getNumEvents(); ++i)
            {
                auto* ev = seq.getEventPointer (i);
                const auto& m = ev->message;
                if (! m.isNoteOn() || m.getChannel() == 10 || ev->noteOffObject == nullptr)
                    continue;

                const double start = std::round (m.getTimeStamp() / ppq * 4.0) / 4.0;
                double end = std::round (ev->noteOffObject->message.getTimeStamp() / ppq * 4.0) / 4.0;
                if (end <= start) end = start + 0.25;
                notes.push_back ({ m.getNoteNumber(), start, end, m.getVelocity() });
            }
        }

        result.noteCount = static_cast<int> (notes.size());

        if (notes.empty())
        {
            result.error = "No notes found in this MIDI file.";
            return result;
        }

        // Chord changes: wherever a note of at least half a beat begins.
        std::vector<double> bounds;
        double lastEnd = 0.0, firstStart = 1.0e9;
        for (const auto& n : notes)
        {
            lastEnd = std::max (lastEnd, n.end);
            firstStart = std::min (firstStart, n.start);
            if (n.end - n.start >= 0.5) bounds.push_back (n.start);
        }
        bounds.push_back (firstStart);
        std::sort (bounds.begin(), bounds.end());
        bounds.erase (std::unique (bounds.begin(), bounds.end(), [] (double a, double b) { return std::abs (a - b) < 1.0e-6; }), bounds.end());
        bounds.push_back (lastEnd);

        std::vector<Segment> segments;

        for (size_t i = 0; i + 1 < bounds.size(); ++i)
        {
            if (bounds[i + 1] - bounds[i] < 1.0e-6) continue;
            Segment s { bounds[i], bounds[i + 1], {}, -1, 90 };
            double velSum = 0.0, velWeight = 0.0;
            int lowest = 128;

            for (const auto& n : notes)
            {
                const double overlap = std::min (n.end, s.end) - std::max (n.start, s.start);
                if (overlap <= 1.0e-6) continue;
                const double w = overlap * (0.5 + n.velocity / 127.0);
                s.weight[static_cast<size_t> (n.pitch % 12)] += w;
                velSum += n.velocity * overlap; velWeight += overlap;
                if (n.pitch < lowest) { lowest = n.pitch; s.bass = n.pitch % 12; }
            }

            if (velWeight > 0.0) s.velocity = juce::jlimit (30, 127, static_cast<int> (velSum / velWeight));
            segments.push_back (s);
        }

        struct Named { double start, end; Guess g; int velocity; bool silent; };
        std::vector<Named> named;
        for (const auto& s : segments)
        {
            double total = 0.0;
            for (double w : s.weight) total += w;
            named.push_back ({ s.start, s.end, total > 0.0 ? identify (s) : Guess {}, s.velocity, total <= 0.0 });
        }

        // Neighbours with the same chord are one chord; a blip shorter than a beat belongs to the chord before it.
        const auto sameChord = [] (const Named& a, const Named& b) { return a.silent == b.silent && (a.silent || (a.g.root == b.g.root && a.g.quality == b.g.quality && a.g.extension == b.g.extension)); };

        for (int pass = 0; pass < 2; ++pass)
        {
            std::vector<Named> merged;
            for (const auto& n : named)
            {
                if (! merged.empty() && (sameChord (merged.back(), n) || (pass == 1 && n.end - n.start < 1.0 && ! n.silent && ! merged.back().silent)))
                    merged.back().end = n.end;
                else
                    merged.push_back (n);
            }
            named = std::move (merged);
        }

        const double shift = beatsPerBar > 0.0 ? std::floor (firstStart / beatsPerBar) * beatsPerBar : 0.0;

        for (const auto& n : named)
        {
            if (n.silent) continue;
            if (static_cast<int> (result.chords.size()) >= maxChords) { result.truncated = true; break; }

            progression::ChordEvent e;
            e.id = juce::Uuid();
            e.rootPitchClass = n.g.root;
            e.quality = n.g.quality;
            e.extension = n.g.extension;
            e.scaleDegree = -1;                      // imported chords are not tied to the plugin's key: no hints
            e.startBeats = n.start - shift;
            e.lengthBeats = n.end - n.start;
            e.velocity = n.velocity;
            result.chords.push_back (e);
        }

        if (result.chords.empty())
            result.error = "No chords could be found in this MIDI file.";
        else
            result.lengthBeats = result.chords.back().endBeats();

        return result;
    }

    Result importFile (const juce::File& file, double beatsPerBar)
    {
        juce::FileInputStream in (file);
        juce::MidiFile midi;

        if (! in.openedOk() || ! midi.readFrom (in))
        {
            Result r;
            r.error = "That file could not be read as a MIDI file.";
            return r;
        }

        return importMidi (midi, beatsPerBar);
    }
}
