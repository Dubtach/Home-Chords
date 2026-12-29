#include "Timeline/SequencePlayer.h"
#include "Preview/PreviewSynth.h"
#include "Layer/LayerEngine.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace timeline;
using namespace progression;

// The whole built-in sound path the way processBlock runs it: the sequencer's MIDI (chords + bass + melody),
// the role of each note, the per-role solo gain, and the preview synth. Looks for clicks and for notes that
// stop suddenly while the sequencer still holds them.
namespace
{
    constexpr double sr = 48000.0;

    ChordEvent ev (double start, double len, int root, bool minor = false)
    {
        ChordEvent e;
        e.rootPitchClass = root;
        e.quality = minor ? musictheory::ChordQuality::Minor : musictheory::ChordQuality::Major;
        e.startBeats = start;
        e.lengthBeats = len;
        return e;
    }

    struct Result
    {
        float maxStep = 0.0f;
        double maxStepAt = 0.0;
        int clicks = 0;           // steps bigger than the threshold
        int cutouts = 0;          // blocks that go silent while the sequencer still holds notes
        double firstCutAt = -1.0;
    };

    // soloAt: seconds at which the melody solo is switched on/off alternately (empty = never).
    Result run (const std::vector<double>& soloAt, int block, bool withLayer, int timbreChords = 3, int timbreBass = 1, int timbreMelody = 2)
    {
        SequencePlayer player;
        player.prepare (sr);
        player.setTempoBpm (120.0);
        player.setLooping (true);
        player.setLoopRange (0.0, 16.0);
        ProgressionModel model;
        model.addEvent (ev (0.0, 4.0, 0));
        model.addEvent (ev (4.0, 4.0, 7));
        model.addEvent (ev (8.0, 4.0, 9, true));
        model.addEvent (ev (12.0, 4.0, 5));

        if (withLayer)
        {
            layer::Settings s;
            s.on = true; s.overRests = false; s.busy = 60; s.scaleMask = 0b101010110101; s.beatsPerBar = 4.0;
            const auto events = model.getEvents();
            player.setLayerNotes (layer::generate (events, player.voiceForDisplay (events, 0), s));
            player.setLayerOn (true);
        }

        player.setPlaying (true);
        midiengine::NoteLedger ledger;
        preview::PreviewSynth synth;
        synth.prepare (sr, block);
        synth.setGain (1.0f);

        const int total = static_cast<int> (24.0 * sr);
        juce::AudioBuffer<float> out (2, total);
        out.clear();

        bool solo = false;
        size_t nextToggle = 0;
        float roleGain[3] = { 1.0f, 1.0f, 1.0f };

        Result r;
        float prevRms = 0.0f;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = std::min (block, total - pos);

            if (nextToggle < soloAt.size() && pos >= soloAt[nextToggle] * sr)
            {
                solo = ! solo;
                ++nextToggle;
            }
            // Melody solo: chords and bass go to 0, melody stays.
            roleGain[0] = solo ? 0.0f : 1.0f; roleGain[1] = solo ? 0.0f : 1.0f; roleGain[2] = 1.0f;
            for (int r = 0; r < 3; ++r)
                synth.setRoleGain (r, roleGain[r]);

            juce::MidiBuffer midi;
            player.advanceAndRender (model, midi, ledger, 1, n, 0, nullptr);

            int rendered = 0;
            for (const auto md : midi)
            {
                const int at = juce::jlimit (rendered, n, md.samplePosition);
                if (at > rendered) { synth.renderBlock (out, pos + rendered, at - rendered); rendered = at; }
                const auto m = md.getMessage();
                if (m.isNoteOn())
                {
                    const int role = player.roleOfPitch (m.getNoteNumber());
                    synth.noteOn (m.getNoteNumber(), m.getFloatVelocity(), role == 2 ? timbreMelody : (role == 1 ? timbreBass : timbreChords), role);
                }
                else if (m.isNoteOff())
                    synth.noteOff (m.getNoteNumber());
            }
            if (rendered < n)
                synth.renderBlock (out, pos + rendered, n - rendered);

            const bool held = ledger.isAnythingSounding() || player.isLayerSounding();
            if (! held)
                synth.releaseHeld();

            // A block that is (nearly) silent while notes are held, right after a block that was clearly audible.
            double sum = 0.0;
            for (int i = 0; i < n; ++i) { const float v = out.getSample (0, pos + i); sum += static_cast<double> (v) * v; }
            const float rms = static_cast<float> (std::sqrt (sum / n));
            if (held && ! solo && prevRms > 0.01f && rms < 0.0005f)
            {
                ++r.cutouts;
                if (r.firstCutAt < 0.0) r.firstCutAt = pos / sr;
            }
            prevRms = rms;
        }

        r.maxStep = 0.0f;
        const auto* d = out.getReadPointer (0);
        for (int i = 1; i < total; ++i)
        {
            const float step = std::abs (d[i] - d[i - 1]);
            if (step > r.maxStep) { r.maxStep = step; r.maxStepAt = i / sr; }
            if (step > 0.05f) ++r.clicks;
        }
        return r;
    }
}

TEST_CASE ("diagnostic: the whole sound path, no solo", "[soundpath]")
{
    for (const int block : { 64, 256, 512 })
    {
        const auto r = run ({}, block, true);
        std::printf ("no solo   block %3d: maxStep %.4f at %.3fs, steps>0.05: %d, silent-while-held blocks: %d (first at %.3fs)\n", block, r.maxStep, r.maxStepAt, r.clicks, r.cutouts, r.firstCutAt);
    }
}

TEST_CASE ("diagnostic: the whole sound path, soloing the melody on and off", "[soundpath]")
{
    for (const int block : { 64, 256, 512 })
    {
        const auto r = run ({ 3.3, 7.1, 11.9, 15.2 }, block, true);
        std::printf ("solo      block %3d: maxStep %.4f at %.3fs, steps>0.05: %d\n", block, r.maxStep, r.maxStepAt, r.clicks);
    }
}

TEST_CASE ("diagnostic: every sound for the chords, bass and melody", "[soundpath]")
{
    for (int t = 0; t < preview::numTimbres; ++t)
    {
        const auto r = run ({}, 256, true, t, t, t);
        std::printf ("timbre %d: maxStep %.4f, steps>0.05: %d, silent-while-held blocks: %d (first at %.3fs)\n", t, r.maxStep, r.clicks, r.cutouts, r.firstCutAt);
    }
}
