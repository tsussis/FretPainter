#include "Theory.h"
#include <cmath>

namespace fp
{
const std::vector<ChordShape>& chordLibrary()
{
    // frets listed low E -> high e, -1 = muted
    static const std::vector<ChordShape> lib {
        { "C",     { -1, 3, 2, 0, 1, 0 } },
        { "Cmaj7", { -1, 3, 2, 0, 0, 0 } },
        { "C7",    { -1, 3, 2, 3, 1, 0 } },
        { "Cadd9", { -1, 3, 2, 0, 3, 0 } },
        { "D",     { -1, -1, 0, 2, 3, 2 } },
        { "Dm",    { -1, -1, 0, 2, 3, 1 } },
        { "D7",    { -1, -1, 0, 2, 1, 2 } },
        { "Dsus2", { -1, -1, 0, 2, 3, 0 } },
        { "Dsus4", { -1, -1, 0, 2, 3, 3 } },
        { "E",     { 0, 2, 2, 1, 0, 0 } },
        { "Em",    { 0, 2, 2, 0, 0, 0 } },
        { "E7",    { 0, 2, 0, 1, 0, 0 } },
        { "Em7",   { 0, 2, 0, 0, 0, 0 } },
        { "F",     { 1, 3, 3, 2, 1, 1 } },
        { "Fmaj7", { -1, -1, 3, 2, 1, 0 } },
        { "F#m",   { 2, 4, 4, 2, 2, 2 } },
        { "G",     { 3, 2, 0, 0, 0, 3 } },
        { "G7",    { 3, 2, 0, 0, 0, 1 } },
        { "A",     { -1, 0, 2, 2, 2, 0 } },
        { "Am",    { -1, 0, 2, 2, 1, 0 } },
        { "A7",    { -1, 0, 2, 0, 2, 0 } },
        { "Am7",   { -1, 0, 2, 0, 1, 0 } },
        { "Asus2", { -1, 0, 2, 2, 0, 0 } },
        { "Asus4", { -1, 0, 2, 2, 3, 0 } },
        { "Bm",    { -1, 2, 4, 4, 3, 2 } },
        { "B7",    { -1, 2, 1, 2, 0, 2 } },
        { "Bb",    { -1, 1, 3, 3, 3, 1 } },
        { "E5",    { 0, 2, 2, -1, -1, -1 } },
        { "A5",    { -1, 0, 2, 2, -1, -1 } },
        { "D5",    { -1, -1, 0, 2, 3, -1 } },
        { "G5",    { 3, 5, 5, -1, -1, -1 } },
        { "C5",    { -1, 3, 5, 5, -1, -1 } },
        { "F5",    { 1, 3, 3, -1, -1, -1 } },
    };
    return lib;
}

const std::vector<ScaleDef>& scaleLibrary()
{
    static const std::vector<ScaleDef> lib {
        { "Minor Pentatonic", { 0, 3, 5, 7, 10 } },
        { "Major Pentatonic", { 0, 2, 4, 7, 9 } },
        { "Blues",            { 0, 3, 5, 6, 7, 10 } },
        { "Natural Minor",    { 0, 2, 3, 5, 7, 8, 10 } },
        { "Major",            { 0, 2, 4, 5, 7, 9, 11 } },
        { "Dorian",           { 0, 2, 3, 5, 7, 9, 10 } },
        { "Mixolydian",       { 0, 2, 4, 5, 7, 9, 10 } },
        { "Harmonic Minor",   { 0, 2, 3, 5, 7, 8, 11 } },
        { "Phrygian",         { 0, 1, 3, 5, 7, 8, 10 } },
    };
    return lib;
}

const std::vector<TuningDef>& tuningLibrary()
{
    static const std::vector<TuningDef> lib {
        { "Standard (E A D G B E)", { 40, 45, 50, 55, 59, 64 } },
        { "Eb Standard",            { 39, 44, 49, 54, 58, 63 } },
        { "Drop D",                 { 38, 45, 50, 55, 59, 64 } },
        { "D Standard",             { 38, 43, 48, 53, 57, 62 } },
        { "Drop C",                 { 36, 43, 48, 53, 57, 62 } },
        { "Open G",                 { 38, 43, 50, 55, 59, 62 } },
        { "Open D",                 { 38, 45, 50, 54, 57, 62 } },
        { "DADGAD",                 { 38, 45, 50, 55, 57, 62 } },
    };
    return lib;
}

const std::vector<StrumPattern>& strumPatterns()
{
    static const std::vector<StrumPattern> lib {
        { "Quarter downs",     "D-D-D-D-" },
        { "Eighths D/U",       "DUDUDUDU" },
        { "Folk  D-DU-UDU",    "D-DU-UDU" },
        { "Pop  D-D-UDU-",     "D-D-UDU-" },
        { "Rock  DDUDUDU-",    "DD-UDUDU" },
        { "Reggae offbeat",    "-U-U-U-U" },
        { "Funk  D-XUD-XU",    "D-XUD-XU" },
        { "Ballad  D--UD-U-",  "D--UD-U-" },
    };
    return lib;
}

juce::String pitchClassName (int pc)
{
    static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
    return names[((pc % 12) + 12) % 12];
}

juce::String noteName (int midiNote, bool withOctave)
{
    auto s = pitchClassName (midiNote);
    if (withOctave) s << (midiNote / 12 - 1);
    return s;
}

juce::String detectChordName (const FretArray& frets, const FretArray& tuning)
{
    int mask = 0, bass = -1, count = 0;
    for (int s = 0; s < kNumStrings; ++s)
    {
        if (frets[(size_t) s] < 0) continue;
        int midi = tuning[(size_t) s] + frets[(size_t) s];
        if (bass < 0) bass = midi % 12;
        mask |= 1 << (midi % 12);
        ++count;
    }
    if (count == 0) return {};

    struct Quality { const char* suffix; std::vector<int> iv; };
    static const std::vector<Quality> qualities {
        { "",     { 0, 4, 7 } },     { "m",    { 0, 3, 7 } },     { "7",    { 0, 4, 7, 10 } },
        { "maj7", { 0, 4, 7, 11 } }, { "m7",   { 0, 3, 7, 10 } }, { "sus2", { 0, 2, 7 } },
        { "sus4", { 0, 5, 7 } },     { "add9", { 0, 2, 4, 7 } },  { "dim",  { 0, 3, 6 } },
        { "aug",  { 0, 4, 8 } },     { "m7b5", { 0, 3, 6, 10 } }, { "6",    { 0, 4, 7, 9 } },
        { "m6",   { 0, 3, 7, 9 } },  { "5",    { 0, 7 } },
    };

    // Exact match first, preferring the bass note as the root.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int r = 0; r < 12; ++r)
        {
            int root = pass == 0 ? bass : r;
            if (pass == 1 && r == bass) continue;
            for (auto& q : qualities)
            {
                int qm = 0;
                for (int i : q.iv) qm |= 1 << ((root + i) % 12);
                if (qm == mask)
                {
                    auto name = pitchClassName (root) + q.suffix;
                    if (root != bass) name << "/" << pitchClassName (bass);
                    return name;
                }
            }
            if (pass == 0) break;
        }
    }

    if (count == 1) return pitchClassName (bass);
    return pitchClassName (bass) + "?";
}

juce::String bendLabel (float semis)
{
    const float whole = semis / 2.0f;
    if (std::abs (whole - 0.25f) < 0.05f) return "1/4";
    if (std::abs (whole - 0.5f)  < 0.05f) return "1/2";
    if (std::abs (whole - 1.0f)  < 0.05f) return "full";
    if (std::abs (whole - 1.5f)  < 0.05f) return "1 1/2";
    if (std::abs (whole - 2.0f)  < 0.05f) return "2";
    return juce::String (whole, 2);
}
} // namespace fp
