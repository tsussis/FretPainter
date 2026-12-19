#pragma once

#include "Song.h"

namespace fp
{
struct ChordShape { juce::String name; FretArray frets; };
struct ScaleDef   { juce::String name; std::vector<int> intervals; };
struct TuningDef  { juce::String name; FretArray notes; };

/** A strum pattern over one bar of 4/4, written in 8th-note steps: 'D' down, 'U' up, 'X' chuck, '-' rest. */
struct StrumPattern { juce::String name; juce::String steps; };

const std::vector<ChordShape>&   chordLibrary();
const std::vector<ScaleDef>&     scaleLibrary();
const std::vector<TuningDef>&    tuningLibrary();
const std::vector<StrumPattern>& strumPatterns();

juce::String noteName (int midiNote, bool withOctave = false);
juce::String pitchClassName (int pc);

/** Names the chord a fret shape makes ("Am", "G7", "E5" ...), or "" if it can't tell. */
juce::String detectChordName (const FretArray& frets, const FretArray& tuning);

/** Turns a semitone bend amount into guitar notation: 1 -> "1/2", 2 -> "full", 3 -> "1 1/2". */
juce::String bendLabel (float semitones);
} // namespace fp
