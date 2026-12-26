#include "Presets.h"
#include <algorithm>
#include <cstring>

namespace musictheory
{
    namespace
    {
        constexpr unsigned MAJ = 1u << static_cast<unsigned> (ScaleType::Major);
        constexpr unsigned MIN = (1u << static_cast<unsigned> (ScaleType::NaturalMinor))
                               | (1u << static_cast<unsigned> (ScaleType::HarmonicMinor))
                               | (1u << static_cast<unsigned> (ScaleType::MelodicMinor));
        constexpr unsigned DOR = 1u << static_cast<unsigned> (ScaleType::Dorian);
        constexpr unsigned PHR = 1u << static_cast<unsigned> (ScaleType::Phrygian);
        constexpr unsigned LYD = 1u << static_cast<unsigned> (ScaleType::Lydian);
        constexpr unsigned MIX = 1u << static_cast<unsigned> (ScaleType::Mixolydian);
        constexpr unsigned LOC = 1u << static_cast<unsigned> (ScaleType::Locrian);
        constexpr unsigned MEL = 1u << static_cast<unsigned> (ScaleType::MelodicMinor);

        // The moods, in menu order.
        const char* const moodNames[] = { "Happy", "Hopeful", "Romantic", "Nostalgic", "Sad", "Bittersweet", "Dreamy", "Relaxing",
                                          "Mysterious", "Dark", "Tense", "Epic", "Energetic", "Soulful", "Jazzy" };

        int moodIndex (const juce::String& name)
        {
            for (int i = 0; i < static_cast<int> (std::size (moodNames)); ++i)
                if (name == moodNames[static_cast<size_t> (i)])
                    return i;
            return 1000;
        }

        // Reads one roman-numeral chord: optional b/# , numeral (case = major/minor), optional suffix
        // (7, maj7, add9, 6, dim, m7b5, +, sus2, sus4). "-" is a rest. With `minorNumerals`, III/VI/VII (and the
        // lower-case ones) already mean the flat versions, the way they are written in a minor key.
        PresetChord parseChord (const juce::String& token, bool minorNumerals)
        {
            PresetChord chord;

            if (token == "-")
            {
                chord.rest = true;
                return chord;
            }

            // "ii7:0.5" = a half-length chord (used when the preset is adapted)
            juce::String symbol = token;
            if (const int colon = token.indexOfChar (':'); colon > 0)
            {
                symbol = token.substring (0, colon);
                chord.lengthFactor = juce::jlimit (0.25f, 4.0f, token.substring (colon + 1).getFloatValue());
            }

            const auto text = symbol.toStdString();
            size_t i = 0;
            int accidental = 0;

            while (i < text.size() && (text[i] == 'b' || text[i] == '#'))
                accidental += text[i++] == 'b' ? -1 : 1;

            const size_t numeralStart = i;
            while (i < text.size() && std::strchr ("IViv", text[i]) != nullptr)
                ++i;

            auto numeral = text.substr (numeralStart, i - numeralStart);
            const bool upper = ! numeral.empty() && numeral[0] >= 'A' && numeral[0] <= 'Z';
            for (auto& c : numeral) c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));

            static const char* const names[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
            static const int majorOffsets[]  = { 0, 2, 4, 5, 7, 9, 11 };
            int degree = 0;
            for (int d = 0; d < 7; ++d)
                if (numeral == names[d])
                    degree = d;

            int offset = majorOffsets[degree];
            if (minorNumerals && (degree == 2 || degree == 5 || degree == 6))
                --offset;

            chord.rootOffset = ((offset + accidental) % 12 + 12) % 12;
            chord.quality = upper ? ChordQuality::Major : ChordQuality::Minor;

            const auto suffix = text.substr (i);

            if      (suffix == "7")     chord.extension = Extension::MinorSeventh;
            else if (suffix == "maj7")  chord.extension = Extension::MajorSeventh;
            else if (suffix == "add9")  chord.extension = Extension::Ninth;
            else if (suffix == "6")     chord.extension = Extension::Sixth;
            else if (suffix == "dim")   chord.quality = ChordQuality::Diminished;
            else if (suffix == "m7b5")  { chord.quality = ChordQuality::Diminished; chord.extension = Extension::MinorSeventh; }
            else if (suffix == "+")     chord.quality = ChordQuality::Augmented;
            else if (suffix == "sus2")  chord.quality = ChordQuality::Sus2;
            else if (suffix == "sus4")  chord.quality = ChordQuality::Sus4;

            return chord;
        }

        // A preset with an explicit name.
        PresetDefinition make (const char* name, const char* mood, const char* tokens, int popularity, int complexity,
                               unsigned home, bool blues = false, double barFraction = 0.0)
        {
            PresetDefinition p;
            p.name = name;
            p.category = mood;
            p.popularity = popularity;
            p.complexity = complexity;
            p.homeScales = home;
            p.blues = blues;
            p.barFraction = barFraction;

            const bool minorNumerals = (home & MIN) != 0;
            for (const auto& token : juce::StringArray::fromTokens (tokens, " ", ""))
                p.chords.push_back (parseChord (token, minorNumerals));

            return p;
        }

        // A preset named after its own chords ("I - V - vi - IV"), plus an optional nickname.
        PresetDefinition made (const char* mood, const char* tokens, int popularity, int complexity, unsigned home,
                               const char* nickname = nullptr, bool blues = false)
        {
            juce::StringArray symbols;
            for (const auto& t : juce::StringArray::fromTokens (tokens, " ", ""))
                symbols.add (t.upToFirstOccurrenceOf (":", false, false));
            auto name = symbols.joinIntoString (" - ");
            if (nickname != nullptr)
                name << "  (" << nickname << ")";
            return make (name.toRawUTF8(), mood, tokens, popularity, complexity, home, blues);
        }

        unsigned semitoneMaskOf (const PresetChord& chord) noexcept
        {
            int third = 4, fifth = 7;

            switch (chord.quality)
            {
                case ChordQuality::Minor:      third = 3; break;
                case ChordQuality::Diminished: third = 3; fifth = 6; break;
                case ChordQuality::Augmented:  fifth = 8; break;
                case ChordQuality::Sus2:       third = 2; break;
                case ChordQuality::Sus4:       third = 5; break;
                default: break;
            }

            unsigned mask = (1u << 0) | (1u << third) | (1u << fifth);

            switch (chord.extension)
            {
                case Extension::Sixth:        mask |= 1u << 9;  break;
                case Extension::MinorSeventh: mask |= 1u << 10; break;
                case Extension::MajorSeventh: mask |= 1u << 11; break;
                case Extension::Ninth:        mask |= 1u << 2;  break;
                default: break;
            }

            // rotate to the chord's root
            const unsigned r = static_cast<unsigned> (chord.rootOffset % 12);
            return ((mask << r) | (mask >> (12u - r))) & 0xFFFu;
        }

        ScaleType parentScale (ScaleType scale) noexcept
        {
            switch (scale)
            {
                case ScaleType::MajorPentatonic: return ScaleType::Major;
                case ScaleType::MinorPentatonic:
                case ScaleType::Blues:           return ScaleType::NaturalMinor;
                default:                         return scale;
            }
        }
    }

    std::vector<int> PresetDefinition::degreesInKey() const
    {
        std::vector<int> out;
        for (const auto& c : chords)
            out.push_back (c.rest ? -1 : c.rootOffset);
        return out;
    }

    juce::String PresetDefinition::complexityLabel() const
    {
        return complexity <= 2 ? "Easy" : (complexity == 3 ? "Medium" : "Advanced");
    }

    const std::vector<juce::String>& getPresetCategories()
    {
        static const std::vector<juce::String> list = []
        {
            std::vector<juce::String> v;
            for (const auto* name : moodNames)
                v.emplace_back (name);
            return v;
        }();
        return list;
    }

    const std::vector<PresetDefinition>& getAllPresets()
    {
        static const std::vector<PresetDefinition> presets = []
        {
            std::vector<PresetDefinition> list;
            auto add = [&list] (PresetDefinition p) { list.push_back (std::move (p)); };

            // The text in brackets: famous songs that use the progression, or a short note on how it feels.
            // ---------------------------------------------------------------- Happy
            add (made ("Happy", "I V vi IV",     100, 1, MAJ, "Let It Be, Don't Stop Believin'"));
            add (made ("Happy", "IV I V vi",      80, 1, MAJ, "the same four, shifted"));
            add (made ("Happy", "I IV V I",       78, 1, MAJ, "La Bamba, Twist and Shout"));
            add (made ("Happy", "I IV vi V",      55, 1, MAJ, "sunny pop loop"));
            add (made ("Happy", "I IV I V",       50, 1, MAJ, "folk & country"));
            add (made ("Happy", "I V IV I",       48, 1, MAJ, "singalong"));
            add (made ("Happy", "I iii IV V",     40, 2, MAJ, "bright climb"));
            add (made ("Happy", "I ii V I",       36, 2, MAJ, "simple turnaround"));

            // ---------------------------------------------------------------- Hopeful
            add (made ("Hopeful", "vi IV I V",   95, 1, MAJ, "Despacito, All of Me (Legend)"));
            add (made ("Hopeful", "IV I vi V",   60, 1, MAJ, "uplifting pop"));
            add (make ("IVmaj7 - V7 - iii7 - vi7  (Royal Road, J-pop staple)", "Hopeful", "IVmaj7 V7 iii7 vi7", 60, 3, MAJ));
            add (made ("Hopeful", "I iii vi IV", 50, 2, MAJ, "wistful lift"));
            add (made ("Hopeful", "ii IV I V",   50, 2, MAJ, "opens with a question"));
            add (made ("Hopeful", "I IV bVII IV", 45, 2, MAJ | MIX, "Mixolydian lift"));
            add (made ("Hopeful", "I bVI bVII I", 55, 2, MAJ, "borrowed lift, big finish"));
            add (made ("Hopeful", "vi V I",      60, 1, MAJ, "Riptide"));

            // ---------------------------------------------------------------- Romantic
            add (made ("Romantic", "I V vi iii IV I IV V", 85, 2, MAJ, "Pachelbel's Canon"));
            add (made ("Romantic", "I IV iii vi",  45, 2, MAJ, "gentle drift"));
            add (made ("Romantic", "ii V I vi",    40, 2, MAJ, "classic turnaround"));
            add (make ("Imaj7 - IVmaj7 - iii7 - vi7  (lush ballad)", "Romantic", "Imaj7 IVmaj7 iii7 vi7", 40, 3, MAJ));
            add (made ("Romantic", "I6 IVmaj7 iii7 vi7", 30, 3, MAJ, "slow dance"));

            // ---------------------------------------------------------------- Nostalgic
            add (make ("I - vi - IV - V  (Stand By Me, Every Breath You Take)", "Nostalgic", "I vi IV V", 90, 1, MAJ));
            add (made ("Nostalgic", "I V ii I V IV", 70, 1, MAJ, "Knockin' on Heaven's Door"));
            add (made ("Nostalgic", "i V VII IV VI III iv V", 75, 3, MIN, "Hotel California"));
            add (made ("Nostalgic", "I vi ii V",    65, 2, MAJ, "doo-wop, Blue Moon"));
            add (made ("Nostalgic", "I I7 IV iv",   40, 3, MAJ, "In My Life"));
            add (made ("Nostalgic", "I vi IV V7",   45, 2, MAJ, "ballad"));
            add (made ("Nostalgic", "I IV v IV",    42, 2, MAJ, "Louie Louie"));

            // ---------------------------------------------------------------- Sad
            add (make ("i - VII - VI - v  (Andalusian)", "Dark", "i VII VI v", 70, 1, MIN));
            add (made ("Sad", "i III IV VI i V i V", 65, 2, MIN, "House of the Rising Sun"));
            add (made ("Sad", "i iv v i",        60, 1, MIN, "folk minor"));
            add (made ("Sad", "i iv VII III",    55, 1, MIN, "rock ballad"));
            add (made ("Sad", "i iv i V",        45, 1, MIN, "minor with a major V"));
            add (made ("Sad", "i v VI iv",       35, 2, MIN, "slow fall"));
            add (made ("Sad", "i7 iv7 VII IIImaj7", 35, 3, MIN, "soft minor"));

            // ---------------------------------------------------------------- Bittersweet
            add (make ("I - III - IV - iv  (Creep)", "Bittersweet", "I III IV iv", 75, 2, MAJ));
            add (made ("Bittersweet", "I vi I vi IV V I V", 80, 2, MAJ, "Hallelujah"));
            add (made ("Bittersweet", "vi V IV V", 45, 1, MAJ, "step-down loop"));
            add (made ("Bittersweet", "I IV iv I",   50, 2, MAJ, "plagal sigh"));
            add (made ("Bittersweet", "vi V IV iii", 40, 2, MAJ, "slow descent"));
            add (made ("Bittersweet", "vi IV V I",   45, 1, MAJ, "ends on home"));

            // ---------------------------------------------------------------- Dreamy
            add (made ("Dreamy", "Imaj7 vi7 IVmaj7 Vadd9", 55, 3, MAJ, "soft focus"));
            add (made ("Dreamy", "Imaj7 IVmaj7",           45, 2, MAJ, "two-chord float"));
            add (made ("Dreamy", "IVmaj7 iii7 vi7 Vadd9",  40, 3, MAJ, "floating"));
            add (made ("Dreamy", "IVmaj7 Imaj7",           35, 2, MAJ, "hazy"));
            add (made ("Dreamy", "Imaj7 iii7 vi7 IVmaj7",  35, 3, MAJ, "smooth glide"));
            add (made ("Dreamy", "Imaj7 II",               40, 2, LYD, "Lydian float"));
            add (made ("Dreamy", "Imaj7 II vii Imaj7",     25, 3, LYD, "Lydian wander"));

            // ---------------------------------------------------------------- Relaxing
            add (made ("Relaxing", "I Imaj7 IV",             70, 2, MAJ, "Imagine"));
            add (made ("Relaxing", "Imaj7 iii7 IVmaj7 V",   45, 3, MAJ, "easy glide"));
            add (made ("Relaxing", "i7 iv7",                50, 2, MIN, "lo-fi minor"));
            add (made ("Relaxing", "Imaj7 vi7",             40, 2, MAJ, "slow sway"));
            add (made ("Relaxing", "I6 ii7 iii7 IVmaj7",    32, 3, MAJ, "gentle climb"));
            add (made ("Relaxing", "IVmaj7 iii7 ii7 Imaj7", 30, 3, MAJ, "gentle descent"));
            add (made ("Relaxing", "i7 iv7 III VImaj7",     30, 3, MIN, "late-night minor"));

            // ---------------------------------------------------------------- Mysterious
            add (made ("Mysterious", "i IV",            55, 1, DOR, "Dorian vamp"));
            add (made ("Mysterious", "i bII",           40, 2, PHR, "Phrygian vamp"));
            add (made ("Mysterious", "i IV i bVII",     40, 2, DOR, "Dorian groove"));
            add (made ("Mysterious", "i bII bIII bII",  25, 3, PHR, "Phrygian crawl"));
            add (made ("Mysterious", "i iv i bII",      30, 2, PHR, "Spanish"));
            add (made ("Mysterious", "i bII bvii i",    20, 3, PHR, "Phrygian cadence"));
            add (made ("Mysterious", "i ii IV i",       25, 3, DOR, "Dorian shift"));
            add (made ("Mysterious", "i IV7",           20, 3, MEL | DOR, "melodic-minor vamp"));

            // ---------------------------------------------------------------- Dark
            add (made ("Dark", "i VII VI V",         65, 2, MIN, "Hit the Road Jack, Andalusian"));
            add (made ("Dark", "i iv V i",           70, 1, MIN, "harmonic-minor cadence"));
            add (made ("Dark", "i VI V",             55, 2, MIN, "harmonic descent"));
            add (made ("Dark", "i VII VI VII",       30, 1, MIN | DOR | PHR, "bleak loop"));
            add (made ("Dark", "idim bII",           10, 4, LOC, "Locrian vamp"));
            add (made ("Dark", "idim bVI bvii iv",    8, 4, LOC, "Locrian drift"));

            // ---------------------------------------------------------------- Tense
            add (made ("Tense", "i iidim:0.5 V7:0.5 i",       60, 3, MIN, "minor cadence"));
            add (made ("Tense", "I #ivdim:0.5 V:0.5 I",       25, 3, MAJ, "passing diminished"));
            add (made ("Tense", "i bII:0.5 V:0.5 i",          30, 4, MIN, "Neapolitan"));
            add (made ("Tense", "i iv bII V",         20, 4, MIN, "Neapolitan build"));
            add (made ("Tense", "i V7 VI V7",         28, 3, MIN, "dominant pull"));

            // ---------------------------------------------------------------- Epic
            add (make ("i - VI - III - VII  (Zombie, epic minor)", "Epic", "i VI III VII", 85, 1, MIN));
            add (make ("i - VII - VI - VII  (All Along the Watchtower)", "Epic", "i VII VI VII", 80, 1, MIN));
            add (made ("Epic", "IV V I vi",          65, 1, MAJ, "Viva la Vida"));
            add (make ("i - VI - VII - i  (cinematic climb)", "Epic", "i VI VII i", 50, 1, MIN));
            add (make ("VI - VII - i - i  (rise to the tonic)", "Epic", "VI VII i i", 40, 1, MIN));
            add (made ("Epic", "i III VII VI",       45, 1, MIN, "heroic turn"));
            add (made ("Epic", "i iv VI VII",        40, 2, MIN, "rising drama"));

            // ---------------------------------------------------------------- Energetic
            add (made ("Energetic", "I bVII IV I",    65, 1, MAJ | MIX, "Sweet Home Alabama"));
            add (made ("Energetic", "I IV V IV",      55, 1, MAJ, "Wild Thing, garage rock"));
            add (made ("Energetic", "I IV bVII IV",   50, 2, MAJ | MIX, "driving rock"));
            add (made ("Energetic", "I bIII IV I",    45, 2, MAJ, "power-chord rock"));
            add (made ("Energetic", "i bIII bVII IV", 40, 2, DOR, "Dorian rock"));
            add (made ("Energetic", "I bIII bVII IV", 38, 2, MAJ, "classic rock"));

            // ---------------------------------------------------------------- Soulful
            add (make ("12-bar blues  (Johnny B. Goode, Hound Dog)", "Soulful", "I7 I7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7", 90, 2, MAJ | MIX, true));
            add (made ("Soulful", "I7 IV7",                          50, 1, MAJ | MIX, "blues vamp", true));
            add (made ("Soulful", "I7 I7 IV7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7", 40, 2, MAJ | MIX, "quick-change blues", true));
            add (make ("Minor blues  (12-bar)", "Soulful", "i7 i7 i7 i7 iv7 iv7 i7 i7 VI7 V7 i7 V7", 50, 3, MIN, true));
            add (made ("Soulful", "i7 IV7",                          55, 2, DOR, "Dorian funk"));
            add (made ("Soulful", "I7 V7 IV7 IV7 I7 V7 I7 V7",       30, 2, MAJ | MIX, "8-bar blues", true));

            // ---------------------------------------------------------------- Jazzy
            add (make ("ii7 - V7 - Imaj7  (the jazz basic)", "Jazzy", "ii7:0.5 V7:0.5 Imaj7", 95, 3, MAJ));
            add (make ("Imaj7 - vi7 - ii7 - V7  (Rhythm changes)", "Jazzy", "Imaj7 vi7 ii7:0.5 V7:0.5", 70, 3, MAJ));
            add (made ("Jazzy", "vi7 ii7 V7 Imaj7 IVmaj7 viim7b5 III7 vi7", 70, 4, MAJ, "Fly Me to the Moon"));
            add (made ("Jazzy", "iim7b5:0.5 V7:0.5 i7",                   70, 3, MIN, "minor ii-V-i"));
            add (made ("Jazzy", "vi7 ii7 V7 Imaj7",               65, 3, MAJ, "circle of fifths"));
            add (made ("Jazzy", "Imaj7 II7 ii7 bII7",             60, 4, MAJ, "The Girl from Ipanema"));
            add (made ("Jazzy", "i7 iv7 iim7b5 V7",               60, 4, MIN, "Blue Bossa"));
            add (made ("Jazzy", "iv7 bVII7 bIIImaj7 bVImaj7 iim7b5:0.5 V7:0.5 i7", 60, 4, MIN, "Autumn Leaves"));
            add (make ("iii7 - vi7 - ii7 - V7 - Imaj7  (long turnaround)", "Jazzy", "iii7:0.5 vi7:0.5 ii7:0.5 V7:0.5 Imaj7", 55, 3, MAJ));
            add (made ("Jazzy", "I III7 VI7 ii7",                  50, 4, MAJ, "All of Me (standard)"));
            add (made ("Jazzy", "Imaj7 VI7 ii7:0.5 V7:0.5",              45, 4, MAJ, "secondary dominant"));
            add (made ("Jazzy", "ii7:0.5 bII7:0.5 Imaj7",                 40, 5, MAJ, "tritone sub"));
            add (made ("Jazzy", "ii7:0.5 V7:0.5 iii7:0.5 VI7:0.5",                35, 4, MAJ, "ii-V chain"));
            add (made ("Jazzy", "iv7:0.5 bVII7:0.5 Imaj7",                30, 4, MAJ, "backdoor"));

            // Moods in menu order; inside a mood the most popular first, then the simplest, the rarer and
            // more complex ones sink to the bottom.
            std::stable_sort (list.begin(), list.end(), [] (const PresetDefinition& a, const PresetDefinition& b)
            {
                const int ma = moodIndex (a.category), mb = moodIndex (b.category);
                if (ma != mb) return ma < mb;
                if (a.popularity != b.popularity) return a.popularity > b.popularity;
                return a.complexity < b.complexity;
            });

            return list;
        }();

        return presets;
    }

    PresetSide presetSideForScale (ScaleType scale) noexcept
    {
        switch (scale)
        {
            case ScaleType::NaturalMinor:
            case ScaleType::HarmonicMinor:
            case ScaleType::MelodicMinor:
            case ScaleType::Dorian:
            case ScaleType::Phrygian:
            case ScaleType::Locrian:
            case ScaleType::MinorPentatonic:
            case ScaleType::Blues:
                return PresetSide::Minor;

            default:
                return PresetSide::Major;
        }
    }

    unsigned scalePitchMask (ScaleType scale) noexcept
    {
        std::array<int, 8> semitones {};
        const int count = getScaleIntervals (parentScale (scale), semitones);

        unsigned mask = 0;
        for (int i = 0; i < count; ++i)
            mask |= 1u << static_cast<unsigned> (semitones[static_cast<size_t> (i)] % 12);

        return mask;
    }

    bool presetFitsScaleNotes (const PresetDefinition& preset, ScaleType scale) noexcept
    {
        const unsigned scaleMask = scalePitchMask (scale);

        for (const auto& chord : preset.chords)
            if (! chord.rest && (semitoneMaskOf (chord) & ~scaleMask) != 0)
                return false;

        return true;
    }

    bool presetSuitsScale (const PresetDefinition& preset, ScaleType scale) noexcept
    {
        // Written for this scale (or, for the pentatonics, for the key they live in)...
        if ((preset.homeScales & scaleBit (parentScale (scale))) != 0)
            return true;

        // ...a blues-idiom progression suits Blues and both pentatonics...
        if (preset.blues && (scale == ScaleType::Blues || scale == ScaleType::MinorPentatonic || scale == ScaleType::MajorPentatonic))
            return true;

        // ...or every chord tone is a note of the scale.
        return presetFitsScaleNotes (preset, scale);
    }

    bool presetIsOffered (const PresetDefinition& preset, ScaleType scale, bool keyAware) noexcept
    {
        return ! keyAware || presetSuitsScale (preset, scale);
    }

    std::vector<int> popularPresetsForScale (ScaleType scale, size_t maxCount)
    {
        const auto& all = getAllPresets();
        struct Scored { int index; int score; };
        std::vector<Scored> scored;

        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto& p = all[i];
            if (! presetSuitsScale (p, scale) || p.popularity < 40)
                continue;

            const bool written = (p.homeScales & scaleBit (parentScale (scale))) != 0;
            const bool bluesFit = p.blues && (scale == ScaleType::Blues || scale == ScaleType::MinorPentatonic || scale == ScaleType::MajorPentatonic);
            scored.push_back ({ static_cast<int> (i), p.popularity + ((written || bluesFit) ? 1000 : 0) });
        }

        std::stable_sort (scored.begin(), scored.end(), [] (const Scored& a, const Scored& b) { return a.score > b.score; });

        std::vector<int> out;
        for (const auto& s : scored)
            if (out.size() < maxCount)
                out.push_back (s.index);
        return out;
    }

    progression::ProgressionModel buildProgressionFromPreset (const PresetDefinition& preset, int tonicPitchClass,
                                                               ScaleType scale, double beatsPerChord, bool adapt)
    {
        progression::ProgressionModel model;
        const auto diatonic = buildDiatonicChords (tonicPitchClass, scale);

        // The caller passes one bar; a preset only overrides that if it sets its own length.
        const double baseLength = preset.barFraction > 0.0 ? beatsPerChord * preset.barFraction : beatsPerChord;

        std::vector<progression::ChordEvent> events;
        double position = 0.0;

        for (const auto& chord : preset.chords)
        {
            const double length = adapt ? baseLength * static_cast<double> (chord.lengthFactor) : baseLength;

            progression::ChordEvent event;
            event.startBeats = position;
            event.lengthBeats = length;
            position += length;

            if (chord.rest)
            {
                event.rest = true;      // a silent block
                event.enabled = false;
                events.push_back (event);
                continue;
            }

            const int root = ((tonicPitchClass + chord.rootOffset) % 12 + 12) % 12;
            event.scaleDegree = -1;     // a borrowed/altered chord is not a degree of the scale: no hints

            for (const auto& d : diatonic)
                if (d.rootPitchClass == root && d.quality == chord.quality)
                    event.scaleDegree = d.scaleDegree;

            event.rootPitchClass = root;
            event.quality = chord.quality;
            event.extension = chord.extension;
            events.push_back (event);
        }

        for (const auto& event : events)
            model.addEvent (event);

        return model;
    }
}
