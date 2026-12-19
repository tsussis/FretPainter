#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include <vector>

namespace fp
{
constexpr int kNumStrings = 6;
constexpr int kNumFrets   = 22;

using FretArray = std::array<int, kNumStrings>;

/** How a note's pitch is bent. Amounts are in semitones (1 = "1/2", 2 = "full"). */
enum class BendType : int
{
    None = 0,
    Bend,            // pick, then bend up
    BendRelease,     // pick, bend up, come back down
    PreBend,         // bend silently first, then pick
    PreBendRelease   // pick an already-bent string and let it down
};

/** One picked note in solo mode. Strings are 0 = low E (thickest) ... 5 = high e. */
struct Note
{
    int    id       = 0;
    int    string   = 0;
    int    fret     = 0;
    double start    = 0.0;   // in beats (quarter notes) from the start of the pattern
    double length   = 0.5;   // in beats
    float  velocity = 0.8f;  // 0..1

    BendType bendType   = BendType::None;
    float    bendAmount = 2.0f;
    float    vibrato    = 0.0f;   // 0 = none ... 1 = wide
    int      slideTo    = -1;     // target fret of a slide, -1 = no slide
    bool     legato     = false;  // hammer-on / pull-off: no new pick attack
    bool     palmMute   = false;
    bool     harmonic   = false;
    bool     dead       = false;  // muted "x" note

    double end() const noexcept { return start + length; }
};

/** One strum of a chord in strum mode. */
struct Strum
{
    int       id       = 0;
    double    start    = 0.0;
    double    length   = 1.0;
    FretArray frets    { -1, -1, -1, -1, -1, -1 };  // -1 = string not played
    bool      down     = true;
    float     spreadMs = 22.0f;   // time between neighbouring strings
    float     velocity = 0.8f;
    bool      palmMute = false;
    bool      chuck    = false;   // percussive muted strum
    juce::String name;

    double end() const noexcept { return start + length; }
};

/** The whole pattern: everything the plugin plays. Loops every lengthBeats. */
struct Song
{
    std::vector<Note>  notes;
    std::vector<Strum> strums;
    double    lengthBeats = 16.0;
    FretArray tuning      { 40, 45, 50, 55, 59, 64 };   // MIDI notes of the open strings, E A D G B E
    int       nextId      = 1;

    int midiNoteFor (int string, int fret) const noexcept { return tuning[(size_t) string] + fret; }

    Note*        findNote  (int id) noexcept;
    const Note*  findNote  (int id) const noexcept;
    Strum*       findStrum (int id) noexcept;
    const Strum* findStrum (int id) const noexcept;

    void removeNote  (int id);
    void removeStrum (int id);
    void sort();

    juce::ValueTree toValueTree() const;
    static Song     fromValueTree (const juce::ValueTree&);
};
} // namespace fp
