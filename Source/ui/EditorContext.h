#pragma once

#include "PluginProcessor.h"
#include "model/Theory.h"
#include <functional>

namespace fp
{
/**
    Everything the editor's panels share: the current mode, the edit cursor,
    the selection, the chord being built, and the actions that change the song.
    Panels listen to it (it's a ChangeBroadcaster) and repaint when it changes.
*/
class EditorContext : public juce::ChangeBroadcaster
{
public:
    explicit EditorContext (FretPainterProcessor& p);

    enum class Mode { Solo, Strum };

    FretPainterProcessor& proc;
    Mode   mode = Mode::Solo;
    double cursor = 0.0;       // where the next drawn note goes (beats)
    double grid = 0.5;         // snap size (beats)
    double noteLength = 0.5;   // length of newly drawn notes
    int    selectedNote = -1;
    int    selectedStrum = -1;
    FretArray chord { -1, 0, 2, 2, 1, 0 };
    int    scaleRoot = 9;      // A
    int    scaleIndex = 0;     // minor pentatonic
    bool   showScale = true;
    double pxPerBeat = 70.0;
    double scrollBeat = 0.0;
    int    lastFret = 5;
    float  strumSpreadMs = 22.0f;
    bool   strumPalmMute = false;
    int    patternIndex = 2;

    const Song& song() const noexcept { return proc.getSong(); }

    /** Changes the song (with undo) and tells everyone. */
    void edit (const std::function<void (Song&)>& fn, bool undoable = true);
    void changed() { sendSynchronousChangeMessage(); }

    double snap (double beat) const noexcept { return std::round (beat / grid) * grid; }
    double snapDown (double beat) const noexcept { return std::floor (beat / grid + 1.0e-6) * grid; }
    bool   isPlaying() const noexcept { return proc.isHostPlaying() || proc.isInternalPlaying(); }
    double playhead() const noexcept  { return proc.getEngine().playheadBeat.load(); }

    // --- actions ---------------------------------------------------------
    int  addNoteAtCursor (int string, int fret, const std::function<void (Note&)>& tweak = {}, bool advance = true);
    void deleteSelection();
    void modifySelectedNote (const std::function<void (Note&)>& fn);
    int  addStrumAtCursor (bool down, bool chuck);
    void fillBarWithPattern();
    void moveCursor (double beats);
    void selectNote (int id);
    void selectStrum (int id);

    void auditionNote (int string, int fret);
    void auditionChord (const FretArray& frets);
    void auditionBend (int string, float semis);

    juce::String chordName() const { return detectChordName (chord, song().tuning); }
    bool isInScale (int midi) const;
    bool isRoot (int midi) const { return ((midi - scaleRoot) % 12 + 12) % 12 == 0; }

    /** Notes on a string that overlap the given time. */
    const Note* noteAt (int string, double beat) const;

    void saveUiState();
    void loadUiState();
};
} // namespace fp
