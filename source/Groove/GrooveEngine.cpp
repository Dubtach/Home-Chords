#include "GrooveEngine.h"
#include "../Progression/TimelineLayout.h"
#include <cmath>

namespace groove
{
    using progression::ArpMode;
    using progression::BassMode;
    using progression::ChordEvent;
    using progression::RhythmPattern;

    namespace
    {
        struct Slice
        {
            double len;
            RhythmPattern rhythm;
            ArpMode arp;
            double arpRate;      // beats per arp step (only used with an arp)
            double gate;
            BassMode bass;
            bool rest;
            double velScale;     // multiplies the chord's velocity
            int oct;             // octave shift of this slice
            int spread;          // VoicingStyle index, -1 = leave as the chord has it
        };

        constexpr auto Sus = RhythmPattern::Sustained;
        constexpr auto Str = RhythmPattern::Strum;
        constexpr auto Arp = RhythmPattern::Arpeggio;
        constexpr auto Mxd = RhythmPattern::Mixed;
        constexpr auto Off = ArpMode::Up;   // direction of a slice that does not arpeggio (not used)
        constexpr auto Inv = BassMode::InversionBass;
        constexpr auto Rt  = BassMode::Root;
        constexpr auto Fi  = BassMode::Fifth;

        constexpr Slice S (double len, RhythmPattern r = Sus, BassMode b = Inv, double vel = 1.0, int oct = 0, int spread = -1)
        { return { len, r, Off, 0.25, 0.8, b, false, vel, oct, spread }; }
        constexpr Slice A (double len, ArpMode m, double rate, double gate = 0.8, BassMode b = Inv, double vel = 1.0, int oct = 0, int spread = -1)
        { return { len, Arp, m, rate, gate, b, false, vel, oct, spread }; }
        // Mixed: strummed and held for the first half of the slice, then it arpeggiates.
        constexpr Slice M (double len, ArpMode m, double rate, double gate = 0.8, BassMode b = Inv, double vel = 1.0, int oct = 0, int spread = -1)
        { return { len, Mxd, m, rate, gate, b, false, vel, oct, spread }; }
        constexpr Slice R (double len)
        { return { len, Sus, Off, 0.25, 0.8, Inv, true, 1.0, 0, -1 }; }

        // Spread indices: 0 Close, 1 Open, 2 Wide, 3 Piano.
        // category index into categoryName(); popularity 1..5 (5 = everyone's go-to); advanced = busier / trickier.
        struct Template { const char* name; float humanTimeMs; float humanVel; std::vector<Slice> slices;
                          int category; const char* note; int popularity; bool advanced; const char* drum; };

        // One bar per template (4 beats, except "Waltz Roll" = 3); they simply repeat to fill any chord length.
        // Each groove also sets a little humanize (time in ms, velocity amount) on its slices.
        // The first nine are the original grooves (their order never changes: saved projects point at them).
        const std::vector<Template>& templates()
        {
            static const std::vector<Template> t {
                { "Lazy Lo-fi",     14.0f, 0.15f, { S (1.5, Str, Rt, 1.0, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 0), S (1.0, Str, Inv, 0.9, 0, 1), S (1.0, Sus, Fi, 0.8, -1, 0) },
                                    1, "lazy strummed chords, soft backbeat", 5, false, "Lo-fi" },
                { "Bossa Sway",      7.0f, 0.10f, { S (1.5, Sus, Rt, 1.0, 0, 1), S (1.5, Sus, Fi, 0.85, 0, 1), S (1.0, Sus, Rt, 0.9, 0, 2) },
                                    4, "root-fifth sway, relaxed", 4, false, "Bossa" },
                { "Pop Pump",        3.0f, 0.06f, { S (1.0, Sus, Rt, 1.0, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Fi, 0.9, 0, 2), S (1.0, Sus, Inv, 0.8, 0, 0) },
                                    0, "steady quarter-note pump, radio pop", 5, false, "Pop" },
                { "Piano Ballad",    9.0f, 0.12f, { A (2.0, ArpMode::Up, 0.5, 1.0, Rt, 1.0, 0, 3), A (2.0, ArpMode::UpDown, 0.5, 1.0, Inv, 0.9, 0, 1) },
                                    7, "rolling piano arpeggios", 5, false, "Ballad" },
                { "House Offbeat",   0.0f, 0.05f, { R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.5), S (0.5, Sus, Inv, 1.0, 1, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0) },
                                    3, "offbeat stabs, four on the floor", 5, false, "4-on-the-floor" },
                { "Trap Chop",       0.0f, 0.10f, { S (0.75, Sus, Rt, 1.0, -1, 2), S (0.75, Sus, Inv, 0.8, 0, 0), A (0.5, ArpMode::Up, 0.125, 0.6, Inv, 0.9, 1, 0), S (1.0, Sus, Fi, 0.9, 0, 1), R (0.25), S (0.75, Sus, Inv, 0.8, 1, 0) },
                                    2, "choppy 3-3-2 stabs with a fast run", 4, true, "Trap" },
                { "Funk Skank",      4.0f, 0.12f, { R (0.25), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), S (0.25, Sus, Inv, 0.8, 0, 0), R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), S (0.25, Sus, Inv, 0.8, 0, 0), R (0.25), S (0.5, Sus, Rt, 0.9, -1, 1), R (0.5) },
                                    5, "tight 16th-note scratches", 3, true, "Funk Basic" },
                { "Reggae Skank",    5.0f, 0.08f, { R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.5), S (0.5, Sus, Inv, 1.0, 0, 0), R (0.5), S (0.5, Sus, Inv, 0.9, 0, 0) },
                                    6, "offbeat upstrokes", 4, false, "Reggae" },
                { "Slow Rise",      10.0f, 0.10f, { A (4.0, ArpMode::Up, 1.0, 1.0, Rt, 0.85, 0, 2) },
                                    7, "one slow rising arp per bar", 3, false, "Ballad" },
                // ---- added in v21 ----
                { "Sunny Strum",     6.0f, 0.10f, { S (1.0, Str, Rt, 1.0, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Str, Inv, 0.9, 0, 1), S (1.0, Str, Fi, 0.95, 0, 1), S (1.0, Sus, Inv, 0.75, 0, 0) },
                                    0, "bright acoustic strum, down-down-up", 5, false, "Driving Pop" },
                { "Disco Pulse",     2.0f, 0.06f, { S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.65, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 0), S (0.5, Sus, Inv, 0.65, 0, 0),
                                                    S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.65, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 0), S (0.5, Sus, Inv, 0.65, 0, 0) },
                                    3, "driving eighth-note pulse, bass on the beat", 4, false, "Disco" },
                { "Samba Bounce",    5.0f, 0.10f, { S (0.75, Sus, Rt, 1.0, 0, 1), S (0.75, Sus, Fi, 0.8, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 1), S (0.75, Sus, Rt, 0.95, 0, 1), S (0.75, Sus, Fi, 0.8, 0, 0), S (0.5, Sus, Inv, 0.85, 0, 1) },
                                    4, "syncopated 3-3-2 bounce", 3, true, "Samba" },
                { "Neo-Soul Sway",   9.0f, 0.14f, { S (1.0, Str, Rt, 1.0, 0, 3), S (0.5, Sus, Inv, 0.7, 0, 3), R (0.25), S (0.75, Str, Inv, 0.9, 0, 3), S (1.0, Sus, Fi, 0.8, 0, 3), R (0.5) },
                                    5, "laid-back, behind the beat, piano voicings", 4, true, "Neo-Soul Pocket" },
                { "Cinematic Swell", 8.0f, 0.10f, { A (2.0, ArpMode::Up, 0.5, 1.0, Rt, 0.75, 0, 2), S (2.0, Sus, Inv, 0.95, 0, 2) },
                                    7, "a rising arp that opens into full chords", 4, false, "Power Ballad" },
                { "Boom-Bap Stabs",  4.0f, 0.10f, { S (0.5, Sus, Rt, 1.0, -1, 0), R (0.5), S (0.25, Sus, Inv, 0.85, 0, 0), R (0.75), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.25), S (0.75, Sus, Fi, 0.8, 0, 1), R (0.5) },
                                    2, "dusty stabs with lots of air", 4, false, "Boom Bap" },
                { "Folk Pick",       6.0f, 0.10f, { A (2.0, ArpMode::Up, 0.5, 0.9, Rt, 0.9, 0, 0), A (2.0, ArpMode::Down, 0.5, 0.9, Inv, 0.8, 0, 0) },
                                    0, "fingerpicked eighth notes", 3, false, "Folk Stomp" },
                { "Waltz Roll",      6.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 1), S (1.0, Sus, Inv, 0.7, 0, 0), S (1.0, Sus, Inv, 0.7, 0, 0) },
                                    10, "oom-pah-pah, made for 3/4", 4, false, "Waltz" },
                { "Rock Strum",       4.0f, 0.10f, { S (1.0, Str, Rt, 1.0, 0, 1), S (1.0, Sus, Inv, 0.8, 0, 0), S (0.5, Str, Inv, 0.95, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 0), S (1.0, Str, Fi, 0.9, 0, 1) },
                                      8, "driving strummed rock chords", 5, false, "Rock" },
                { "Country Boom-Chick", 5.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.75, 0, 0), S (1.0, Sus, Fi, 0.95, -1, 0), S (1.0, Sus, Inv, 0.75, 0, 0) },
                                      8, "bass note, chord, fifth, chord", 4, false, "Country Two-Step" },
                { "Ska Upstroke",     3.0f, 0.08f, { R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25), R (0.5), S (0.25, Sus, Inv, 1.0, 0, 0), R (0.25) },
                                      6, "short, snappy offbeat chops", 3, false, "Ska" },
                { "Gospel Pulse",     8.0f, 0.12f, { S (0.75, Str, Rt, 1.0, 0, 3), S (0.75, Sus, Inv, 0.8, 0, 3), S (0.5, Str, Inv, 0.95, 0, 3), S (1.0, Sus, Fi, 0.9, 0, 3), S (1.0, Str, Inv, 0.85, 0, 3) },
                                      5, "church piano push, full chords", 4, true, "Gospel Clap" },
                { "Jazz Comping",     9.0f, 0.15f, { R (0.5), S (1.0, Sus, Inv, 0.9, 0, 3), R (0.5), S (0.5, Sus, Inv, 0.8, 0, 3), R (0.5), S (0.5, Sus, Inv, 0.85, 0, 3), R (0.5) },
                                      9, "off-beat piano comping (try Swing)", 4, true, "Jazz Swing" },
                { "Blues Shuffle Stabs", 6.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.8, 0, 0), S (0.5, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Fi, 0.95, -1, 0), S (0.5, Sus, Inv, 0.8, 0, 0), S (0.5, Sus, Inv, 0.8, 0, 0) },
                                      9, "root-fifth with chord stabs (use Swing)", 4, false, "Blues Shuffle" },
                { "Afrobeat Chop",    5.0f, 0.10f, { S (0.75, Sus, Rt, 1.0, 0, 0), S (0.75, Sus, Inv, 0.8, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 0), R (0.25), S (0.75, Sus, Fi, 0.95, 0, 0), S (0.5, Sus, Inv, 0.8, 0, 0), R (0.5) },
                                      4, "interlocking offbeat guitar chops", 3, true, "Afrobeat" },
                { "Dembow Stabs",     3.0f, 0.08f, { S (0.75, Sus, Rt, 1.0, 0, 0), S (0.75, Sus, Inv, 0.85, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 0), S (0.75, Sus, Rt, 0.95, 0, 0), S (0.75, Sus, Inv, 0.85, 0, 0), S (0.5, Sus, Inv, 0.9, 0, 0) },
                                      4, "reggaeton 3-3-2 stabs", 4, false, "Reggaeton" },
                { "Amapiano Keys",    6.0f, 0.12f, { R (0.5), S (0.5, Sus, Inv, 0.9, 0, 3), R (0.25), S (0.75, Sus, Inv, 1.0, 0, 3), R (0.5), S (0.5, Sus, Inv, 0.85, 0, 3), S (1.0, Str, Rt, 0.95, 0, 3) },
                                      4, "bouncy piano stabs with space", 4, true, "Amapiano" },
                { "Synthwave Pulse",  0.0f, 0.06f, { S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.75, 0, 2), S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.75, 0, 2),
                                                      S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.75, 0, 2), S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.75, 0, 2) },
                                      3, "driving eighth-note synth pulse", 3, false, "Electro" },
                { "Future Arp",       0.0f, 0.08f, { A (1.0, ArpMode::Up, 0.25, 0.7, Rt, 1.0, 0, 2), A (1.0, ArpMode::Down, 0.25, 0.7, Inv, 0.9, 0, 2), A (1.0, ArpMode::Up, 0.25, 0.7, Fi, 0.9, 0, 2), A (1.0, ArpMode::UpDown, 0.25, 0.7, Inv, 0.85, 0, 2) },
                                      3, "sparkling sixteenth-note arps", 4, false, "Future Bass" },
                { "Lo-fi Rhodes",    12.0f, 0.15f, { S (1.0, Str, Rt, 1.0, 0, 3), R (0.25), S (0.75, Sus, Inv, 0.8, 0, 3), S (0.5, Sus, Inv, 0.7, 0, 3), S (1.5, Str, Fi, 0.9, 0, 3) },
                                      1, "mellow electric-piano comping", 4, false, "Jazzy Hip-hop" },
                { "Boom Bap Piano",   8.0f, 0.12f, { S (1.5, Sus, Rt, 1.0, 0, 3), R (0.5), S (1.0, Sus, Inv, 0.85, 0, 3), S (1.0, Sus, Fi, 0.9, 0, 3) },
                                      2, "sampled-piano style hits with air", 3, false, "Old School Boom" },
                { "Epic Build",       8.0f, 0.10f, { A (1.0, ArpMode::Up, 0.25, 0.9, Rt, 0.8, 0, 2), A (1.0, ArpMode::Up, 0.25, 0.9, Inv, 0.9, 0, 2), S (2.0, Sus, Inv, 1.0, 0, 2) },
                                      7, "arps that swell into big chords", 3, false, "Rock Half-time" },
                { "Dance Plucks",     0.0f, 0.06f, { S (0.25, Sus, Inv, 1.0, 1, 0), R (0.25), S (0.25, Sus, Inv, 0.7, 1, 0), R (0.25), S (0.25, Sus, Inv, 1.0, 1, 0), R (0.25), S (0.25, Sus, Inv, 0.7, 1, 0), R (0.25),
                                                      S (0.25, Sus, Inv, 1.0, 1, 0), R (0.25), S (0.25, Sus, Inv, 0.7, 1, 0), R (0.25), S (0.25, Sus, Inv, 1.0, 1, 0), R (0.25), S (0.25, Sus, Inv, 0.7, 1, 0), R (0.25) },
                                      3, "short staccato plucks on the eighths", 4, false, "Progressive House" },
                { "Waltz Arp",        7.0f, 0.10f, { A (1.5, ArpMode::Up, 0.5, 0.9, Rt, 0.9, 0, 3), A (1.5, ArpMode::Down, 0.5, 0.9, Inv, 0.85, 0, 3) },
                                      10, "flowing arpeggio in three (3/4)", 5, false, "Soft Waltz Ballad" },
                { "Waltz Strum",      6.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Str, Inv, 0.8, 0, 1), S (1.0, Str, Inv, 0.8, 0, 1) },
                                      10, "bass note then two strums (3/4)", 4, false, "Country Waltz" },
                { "6/8 Arpeggio",     8.0f, 0.10f, { A (1.5, ArpMode::Up, 0.5, 0.95, Rt, 0.9, 0, 3), A (1.5, ArpMode::Up, 0.5, 0.95, Inv, 0.85, 0, 3) },
                                      10, "rolling eighths, two beats of three (6/8)", 5, false, "6/8 Ballad" },
                { "6/8 Folk Pick",    6.0f, 0.10f, { S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.7, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 1), S (0.5, Sus, Fi, 0.9, -1, 0), S (0.5, Sus, Inv, 0.7, 0, 1), S (0.5, Sus, Inv, 0.7, 0, 1) },
                                      10, "fingerpicked 6/8", 3, false, "6/8 Folk Jig" },
                { "12/8 Slow Roll",   9.0f, 0.10f, { A (1.5, ArpMode::Up, 0.5, 0.95, Rt, 0.95, 0, 3), A (1.5, ArpMode::Up, 0.5, 0.95, Inv, 0.85, 0, 3), A (1.5, ArpMode::Up, 0.5, 0.95, Fi, 0.9, 0, 3), A (1.5, ArpMode::Up, 0.5, 0.95, Inv, 0.85, 0, 3) },
                                      10, "triplet arps for slow blues and soul (12/8)", 5, false, "12/8 Slow Blues" },
                { "12/8 Doo-wop",     7.0f, 0.10f, { S (0.5, Sus, Rt, 1.0, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Rt, 1.0, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0),
                                                      S (0.5, Sus, Rt, 1.0, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Rt, 1.0, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0), S (0.5, Sus, Inv, 0.7, 0, 0) },
                                      10, "the classic triplet chord pulse (12/8)", 4, false, "12/8 Doo-wop" },
                { "6/4 Slow Hold",    8.0f, 0.10f, { S (3.0, Sus, Rt, 1.0, 0, 2), S (1.5, Sus, Inv, 0.85, 0, 2), S (1.5, Str, Fi, 0.9, 0, 2) },
                                      10, "stately long chords (6/4)", 3, false, "6/4 Slow Rock" },
                { "Polka Bounce",     4.0f, 0.10f, { S (0.5, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.8, 0, 0), S (0.5, Sus, Fi, 0.9, -1, 0), S (0.5, Sus, Inv, 0.8, 0, 0) },
                                      10, "oom-pah in two (2/4)", 4, false, "Polka" },
                { "March Pulse",      3.0f, 0.08f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (0.5, Sus, Inv, 0.8, 0, 0), S (0.5, Sus, Inv, 0.8, 0, 0) },
                                      10, "strong beat then two chops (2/4)", 3, false, "March" },
                { "Take Five Vamp",   7.0f, 0.12f, { S (1.5, Sus, Rt, 1.0, 0, 3), S (0.5, Sus, Inv, 0.8, 0, 3), S (1.0, Sus, Inv, 0.85, 0, 3), S (1.0, Sus, Fi, 0.95, 0, 3), S (1.0, Sus, Inv, 0.85, 0, 3) },
                                      10, "3+2 piano vamp (5/4)", 5, false, "Take Five 5/4" },
                { "5/4 Drive",        3.0f, 0.08f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Fi, 0.9, -1, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0) },
                                      10, "one chord hit per beat (5/4)", 3, false, "5/4 Drive" },
                { "7/4 Money Pulse",  3.0f, 0.08f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Fi, 0.9, -1, 0), S (1.0, Sus, Rt, 0.95, -1, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0) },
                                      10, "4+3 pulse (7/4)", 4, false, "Money 7/4" },
                { "7/8 Balkan Stomp", 4.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.85, 0, 0), S (1.5, Str, Inv, 0.95, 0, 1) },
                                      10, "2+2+3 (7/8)", 3, false, "7/8 Balkan" },
                { "9/8 Rolling",      5.0f, 0.10f, { S (1.5, Sus, Rt, 1.0, -1, 0), S (1.5, Sus, Inv, 0.85, 0, 0), S (1.5, Sus, Fi, 0.9, -1, 0) },
                                      10, "3+3+3 (9/8)", 3, false, "9/8 Rolling" },
                { "Blue Rondo Pulse", 4.0f, 0.10f, { S (1.0, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0), S (1.5, Str, Fi, 0.95, 0, 1) },
                                      10, "2+2+2+3 (9/8)", 2, true, "Blue Rondo 9/8" },
                { "5/8 Quirk",        4.0f, 0.10f, { S (1.5, Sus, Rt, 1.0, -1, 0), S (1.0, Sus, Inv, 0.85, 0, 1) },
                                      10, "3+2 (5/8)", 2, false, "5/8 Balkan" },
                { "Strum Then Arp",   5.0f, 0.10f, { M (4.0, ArpMode::Up, 0.5, 0.9, Rt, 1.0, 0, 1) },
                                      0, "strummed, held, then a rolling arpeggio", 5, false, "Soft Rock" },
                { "Mixed Ballad",     8.0f, 0.12f, { M (2.0, ArpMode::Up, 0.5, 1.0, Rt, 1.0, 0, 3), M (2.0, ArpMode::UpDown, 0.5, 1.0, Inv, 0.9, 0, 1) },
                                      7, "strum, hold, arpeggio: a full ballad bar", 4, false, "Ballad" },
                { "Mixed Folk",       6.0f, 0.10f, { M (2.0, ArpMode::Up, 0.5, 0.9, Rt, 0.95, 0, 0), S (1.0, Sus, Inv, 0.8, 0, 0), M (1.0, ArpMode::Down, 0.25, 0.8, Fi, 0.85, 0, 0) },
                                      0, "strums that bloom into picking, with a held chord between", 3, false, "Folk Stomp" }
            };
            return t;
        }

        struct Rng
        {
            juce::uint32 s;
            float next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float> (s & 0xFFFFFF) / 16777216.0f; }
        };

        // A slice that is only a rest at the very start of a chord would silence the
        // chord's downbeat entirely; templates that begin with a rest keep it (that is
        // the point of an offbeat groove), but a chord never ends up all rests.
    }

    const char* grooveName (int index) noexcept
    {
        const auto& t = templates();
        return t[static_cast<size_t> (juce::jlimit (0, numGrooves - 1, index))].name;
    }

    const char* amountName (int index) noexcept
    {
        static constexpr const char* names[] = { "Subtle", "Medium", "Wild" };
        return names[juce::jlimit (0, numAmounts - 1, index)];
    }

    const char* categoryName (int index) noexcept
    {
        static constexpr const char* names[] = { "Happy / Pop", "Chill / Lo-fi", "Hip-hop / Trap", "Dance / House",
                                                 "Latin / Bossa", "Funk / Soul", "Reggae", "Ballad / Cinematic",
                                                 "Rock / Country", "Jazz / Blues", "Waltz & odd meters" };
        return names[juce::jlimit (0, numCategories - 1, index)];
    }

    Info info (int index) noexcept
    {
        const auto& t = templates()[static_cast<size_t> (juce::jlimit (0, numGrooves - 1, index))];
        double beats = 0.0;
        for (const auto& s : t.slices) beats += s.len;
        return { t.category, t.note, t.popularity, t.advanced, beats, t.drum };
    }

    namespace
    {
        struct Mix { float keepChance; float wildChance; bool mediumVaried; };

        std::vector<ChordEvent> run (const std::vector<ChordEvent>& source, int grooveIndex, const Mix& mix,
                                     const Options& opt, juce::uint32 seed, const std::vector<juce::Uuid>& onlyIds)
        {
        const auto& tmpl = templates()[static_cast<size_t> (juce::jlimit (0, numGrooves - 1, grooveIndex))];
        const float keepChance = mix.keepChance;
        const float wildChance = mix.wildChance;
        const bool mediumVaried = mix.mediumVaried;

        double patternBeats = 0.0;
        for (const auto& sl : tmpl.slices) patternBeats += sl.len;
        const double fit = (opt.matchTimeSig && opt.beatsPerBar > 0.5 && std::abs (opt.beatsPerBar - patternBeats) > 1.0e-9)
                               ? opt.beatsPerBar / patternBeats : 1.0;

        Rng rng { seed * 2654435761u + 0x9E3779B9u };
        if (rng.s == 0) rng.s = 1;

        std::vector<ChordEvent> out;
        std::vector<char> sliced;   // 1 = produced by the groove (not a chord copied through untouched)

        for (const auto& chord : source)
        {
            if (! onlyIds.empty() && ! progression::layout::containsId (onlyIds, chord.id))
            {
                out.push_back (chord);
                sliced.push_back (0);
                continue;
            }

            double done = 0.0;
            size_t cursor = 0;
            if (mediumVaried && tmpl.slices.size() > 1 && rng.next() < 0.6f)
                cursor = static_cast<size_t> (rng.next() * static_cast<float> (tmpl.slices.size())) % tmpl.slices.size();
            bool first = true;
            bool anySound = false;

            while (done < chord.lengthBeats - 1.0e-9)
            {
                Slice slice = tmpl.slices[cursor % tmpl.slices.size()];
                ++cursor;
                if (fit != 1.0)
                    slice.len = juce::jmax (0.25, std::round (slice.len * fit * 4.0) / 4.0);

                // Subtle: most slices fall back to a plain sustained chord.
                if (rng.next() > keepChance)
                    slice = Slice { slice.len, Sus, Off, 0.25, 0.8, Inv, false, 1.0, 0, -1 };

                if (mediumVaried && ! slice.rest)
                {
                    const float r = rng.next();
                    if (r < 0.50f)       slice.velScale *= 0.75 + 0.5 * static_cast<double> (rng.next());
                    else if (r < 0.66f)  slice.bass = (rng.next() < 0.5f ? BassMode::Third : BassMode::Fifth);
                }

                // New variations and Wild also breathe: now and then a (non-first) slice becomes a real rest.
                if ((mediumVaried || wildChance > 0.0f) && ! slice.rest && done > 1.0e-9 && rng.next() < (wildChance > 0.0f ? 0.10f : 0.08f))
                    slice.rest = true;

                if (wildChance > 0.0f && ! slice.rest)
                {
                    const float r = rng.next();
                    if (r < wildChance * 0.4f)       slice.bass = (rng.next() < 0.5f ? BassMode::Third : BassMode::Fifth);
                    else if (r < wildChance * 0.75f) { slice.rhythm = Arp; slice.arp = (rng.next() < 0.5f ? ArpMode::Up : ArpMode::Down); slice.arpRate = 0.25; slice.gate = 0.6; }
                    else if (r < wildChance * 0.9f)  slice.velScale *= 0.7;
                    else if (r < wildChance)         { slice.oct = (rng.next() < 0.5f ? -1 : 1); slice.spread = static_cast<int> (rng.next() * 3.99f); }
                }

                if (opt.bass > 0 && ! slice.rest)
                    slice.bass = opt.bass == 1 ? BassMode::Root : (opt.bass == 2 ? BassMode::Third : BassMode::Fifth);

                double len = juce::jmin (slice.len, chord.lengthBeats - done);

                // A trailing sliver shorter than a 16th joins the previous slice instead.
                if (chord.lengthBeats - done - len < 0.25 - 1.0e-9 && chord.lengthBeats - done - len > 1.0e-9)
                    len = chord.lengthBeats - done;

                // Never leave a chord silent: its last slice is forced to sound.
                const bool isLast = (done + len) >= chord.lengthBeats - 1.0e-9;
                if (slice.rest && isLast && ! anySound)
                    slice.rest = false;

                ChordEvent e = chord;
                if (! first)
                    e.id = juce::Uuid();
                e.lengthBeats = len;
                e.enabled = chord.enabled && ! chord.rest && ! slice.rest;
                e.rest = chord.rest || slice.rest;   // silence is a real rest block
                e.rhythm = slice.rhythm;
                e.arpMode = slice.arp;
                e.arpRateBeats = slice.arpRate;
                e.arpGate = slice.gate;
                e.bassMode = slice.bass;
                e.voicingSet = true;   // a groove sets the bass and octave itself: Smooth voicing leaves those chords alone
                e.octaveOffset = juce::jlimit (-3, 3, chord.octaveOffset + slice.oct);
                if (slice.spread >= 0)
                    e.spread = slice.spread;
                e.humanTimeMs = tmpl.humanTimeMs * juce::jlimit (0.0f, 2.0f, opt.humanize * 2.0f);
                e.humanVel = juce::jmin (1.0f, tmpl.humanVel * juce::jlimit (0.0f, 2.0f, opt.humanize * 2.0f));
                e.velocity = juce::jlimit (1, 127, static_cast<int> (std::lround (chord.velocity * slice.velScale)));

                if (! slice.rest)
                    anySound = true;

                out.push_back (e);
                sliced.push_back (1);
                done += len;
                first = false;
            }
        }

        // ---- swing: every off-beat eighth (a 0.5 slice starting on a half beat) is pushed later ----
        if (opt.swing > 0.0f)
        {
            std::vector<double> pos (out.size());
            double c = 0.0;
            for (size_t i = 0; i < out.size(); ++i) { pos[i] = c; c += out[i].lengthBeats; }

            for (size_t i = 1; i < out.size(); ++i)
            {
                if (! sliced[i] || ! sliced[i - 1])
                    continue;
                const double frac = pos[i] - std::floor (pos[i]);
                const double prevFrac = pos[i - 1] - std::floor (pos[i - 1]);
                if (std::abs (frac - 0.5) < 1.0e-6 && prevFrac < 1.0e-6
                    && std::abs (out[i - 1].lengthBeats - 0.5) < 1.0e-6 && out[i].lengthBeats >= 0.5 - 1.0e-6)
                {
                    const double d = static_cast<double> (juce::jlimit (0.0f, 1.0f, opt.swing)) / 6.0;
                    out[i - 1].lengthBeats += d;
                    out[i].lengthBeats -= d;
                }
            }
        }

        // ---- fill: the last sounding slice before every N-th bar line turns into a quick run ----
        if (opt.fillBars > 0)
        {
            const double span = opt.beatsPerBar * opt.fillBars;
            double end = 0.0;
            for (size_t i = 0; i < out.size(); ++i)
            {
                end += out[i].lengthBeats;
                const double k = end / span;
                if (sliced[i] && ! out[i].rest && out[i].lengthBeats >= 0.5 - 1.0e-6
                    && end > span - 1.0e-6 && std::abs (k - std::round (k)) < 1.0e-6)
                {
                    out[i].rhythm = Arp;
                    out[i].arpMode = ArpMode::Up;
                    out[i].arpRateBeats = 0.125;
                    out[i].arpGate = 0.6;
                    out[i].velocity = juce::jlimit (1, 127, static_cast<int> (std::lround (out[i].velocity * 1.1)));
                }
            }
        }

        progression::layout::assignContiguous (out);
        return out;
        }
    }

    std::vector<ChordEvent> apply (const std::vector<ChordEvent>& source, int grooveIndex, int amount,
                                   juce::uint32 seed, const std::vector<juce::Uuid>& onlyIds)
    {
        amount = juce::jlimit (0, numAmounts - 1, amount);
        // Subtle keeps ~35% of the slices' character, Medium all of it (a new variation shuffles it), Wild all plus extras.
        const Mix mix { amount == 0 ? 0.35f : 1.0f, amount == 2 ? 0.30f : 0.0f, amount == 1 && seed > 1 };
        Options plain;
        plain.humanize = 0.5f;   // x1.0: the groove's own humanize
        return run (source, grooveIndex, mix, plain, seed, onlyIds);
    }

    std::vector<ChordEvent> apply (const std::vector<ChordEvent>& source, int grooveIndex, const Options& opt,
                                   juce::uint32 seed, const std::vector<juce::Uuid>& onlyIds)
    {
        const float a = juce::jlimit (0.0f, 1.0f, opt.amount);
        Mix mix;
        if (a < 0.34f)       mix = { 0.15f + 0.45f * (a / 0.34f), 0.0f, false };         // light touch
        else if (a < 0.67f)  mix = { 1.0f, 0.0f, seed > 1 };                              // the groove as written (+ variations)
        else                 mix = { 1.0f, 0.30f * (a - 0.67f) / 0.33f, false };          // extra chops, bass swaps, arps
        return run (source, grooveIndex, mix, opt, seed, onlyIds);
    }
}
