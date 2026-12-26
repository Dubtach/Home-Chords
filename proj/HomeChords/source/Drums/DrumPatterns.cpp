#include "DrumPatterns.h"

namespace drums
{
    namespace
    {
        //                 name            category        K                 S                 H(closed)        O(open)           C(clap)           R(rim/perc)
        constexpr Pattern table[numPatterns] = {
            { "Boom Bap",       "Hip-hop",      { "X.....x..x.x....", "....X.......X...", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "Lo-fi",          "Hip-hop",      { "X......x..x.....", "....x.o.....x..o", "x.x.x.x.x.x.x.xo", "................", "................", "................" } },
            { "Trap",           "Hip-hop",      { "X.......x.x.....", "........X.......", "x.x.xxx.x.x.xxxx", "..............x.", "........x.......", "................" } },
            { "Half-time",      "Hip-hop",      { "X.......x.......", "........X.......", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "4-on-the-floor", "Dance",        { "X...X...X...X...", "................", "x.x.x.x.x.x.x.x.", "..x...x...x...x.", "....x.......x...", "................" } },
            { "Deep House",     "Dance",        { "X...X...X...X...", "................", ".o.o.o.o.o.o.o.o", "..x...x...x...x.", "....x.......x...", "...x.......x...." } },
            { "Breakbeat",      "Dance",        { "X.....x...x.....", "....X..o.o..X...", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "DnB",            "Dance",        { "X.........x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "Pop",            "Pop / Rock",   { "X.......x.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "Rock",           "Pop / Rock",   { "X.......X.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "..............x.", "................", "................" } },
            { "Ballad",         "Pop / Rock",   { "X.......x.......", "................", "x...x...x...x...", "................", "................", "....x.......x..." } },
            { "Disco",          "Pop / Rock",   { "X...X...X...X...", "....X.......X...", "x.x.x.x.x.x.x.x.", "..x...x...x...x.", "................", "................" } },
            { "Bossa",          "Latin / World",{ "X.....x.X.....x.", "................", "x.x.x.x.x.x.x.x.", "................", "................", "x..x..x...x..x.." } },
            { "Reggaeton",      "Latin / World",{ "X...X...X...X...", "...X..X....X..X.", "x.x.x.x.x.x.x.x.", "................", "................", "................" } },
            { "Afrobeat",       "Latin / World",{ "X..x..x...x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "................", "................", "x..x..x..x..x..." } },
            { "Reggae",         "Latin / World",{ "........X.......", "........X.......", "x.x.x.x.x.x.x.x.", "................", "................", "....x.......x..." } }
        };

        // Snare roll on the last four steps of a fill bar; the kick and hats drop out.
        constexpr int fillSnare[4] = { 70, 85, 100, 122 };
    }

    const Pattern& pattern (int index) noexcept
    {
        return table[juce::jlimit (0, numPatterns - 1, index)];
    }

    int hitVelocity (int patternIndex, int row, int step) noexcept
    {
        if (row < 0 || row >= numRows || step < 0 || step >= stepsPer4Beats)
            return 0;

        switch (pattern (patternIndex).rows[row][step])
        {
            case 'X': return 124;
            case 'x': return 100;
            case 'o': return 55;
            default:  return 0;
        }
    }

    int fillVelocity (int row, int stepFromEnd) noexcept
    {
        if (row == 1 && stepFromEnd >= 0 && stepFromEnd < 4)
            return fillSnare[stepFromEnd];
        return 0;
    }

    int gmNote (int row) noexcept
    {
        static constexpr int notes[numRows] = { 36, 38, 42, 46, 39, 37 };
        return notes[juce::jlimit (0, numRows - 1, row)];
    }
}
