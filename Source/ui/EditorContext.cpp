#include "EditorContext.h"

namespace fp
{
EditorContext::EditorContext (FretPainterProcessor& p) : proc (p)
{
    loadUiState();
}

void EditorContext::edit (const std::function<void (Song&)>& fn, bool undoable)
{
    if (undoable) proc.pushUndo();
    Song s = song();
    fn (s);
    proc.setSong (s);
    changed();
}

int EditorContext::addNoteAtCursor (int string, int fret, const std::function<void (Note&)>& tweak, bool advance)
{
    int newId = -1;
    const double start = juce::jlimit (0.0, song().lengthBeats - grid, cursor);
    edit ([&] (Song& s)
    {
        // a string can only play one note at a time: replace anything starting here
        s.notes.erase (std::remove_if (s.notes.begin(), s.notes.end(), [&] (const Note& n)
                       { return n.string == string && std::abs (n.start - start) < 1.0e-6; }), s.notes.end());
        // and shorten a note that would still be ringing on that string
        for (auto& n : s.notes)
            if (n.string == string && n.start < start && n.end() > start)
                n.length = start - n.start;

        Note n;
        n.id = s.nextId++;
        n.string = string;
        n.fret = fret;
        n.start = start;
        n.length = juce::jmin (noteLength, s.lengthBeats - start);
        if (tweak) tweak (n);
        s.notes.push_back (n);
        newId = n.id;
    });
    selectedNote = newId;
    selectedStrum = -1;
    lastFret = fret;
    if (advance) cursor = juce::jmin (song().lengthBeats - grid, start + noteLength);
    changed();
    return newId;
}

void EditorContext::deleteSelection()
{
    if (selectedNote >= 0)
    {
        const int id = selectedNote;
        edit ([id] (Song& s) { s.removeNote (id); });
        selectedNote = -1;
    }
    else if (selectedStrum >= 0)
    {
        const int id = selectedStrum;
        edit ([id] (Song& s) { s.removeStrum (id); });
        selectedStrum = -1;
    }
    changed();
}

void EditorContext::modifySelectedNote (const std::function<void (Note&)>& fn)
{
    if (song().findNote (selectedNote) == nullptr) return;
    const int id = selectedNote;
    edit ([&] (Song& s) { if (auto* n = s.findNote (id)) fn (*n); });
}

int EditorContext::addStrumAtCursor (bool down, bool chuck)
{
    int newId = -1;
    const double start = juce::jlimit (0.0, song().lengthBeats - grid, cursor);
    edit ([&] (Song& s)
    {
        s.strums.erase (std::remove_if (s.strums.begin(), s.strums.end(),
                        [&] (const Strum& x) { return std::abs (x.start - start) < 1.0e-6; }), s.strums.end());
        Strum st;
        st.id = s.nextId++;
        st.start = start;
        st.length = juce::jmin (grid, s.lengthBeats - start);
        st.frets = chord;
        st.down = down;
        st.chuck = chuck;
        st.palmMute = strumPalmMute;
        st.spreadMs = strumSpreadMs;
        st.velocity = down ? 0.85f : 0.68f;
        st.name = chordName();
        s.strums.push_back (st);
        newId = st.id;
    });
    selectedStrum = newId;
    selectedNote = -1;
    cursor = juce::jmin (song().lengthBeats - grid, start + grid);
    changed();
    return newId;
}

void EditorContext::fillBarWithPattern()
{
    const auto& pats = strumPatterns();
    const auto& pat = pats[(size_t) juce::jlimit (0, (int) pats.size() - 1, patternIndex)];
    const double barStart = std::floor (cursor / 4.0) * 4.0;
    if (barStart >= song().lengthBeats) return;

    edit ([&] (Song& s)
    {
        s.strums.erase (std::remove_if (s.strums.begin(), s.strums.end(), [&] (const Strum& x)
                        { return x.start >= barStart - 1.0e-6 && x.start < barStart + 4.0 - 1.0e-6; }), s.strums.end());
        for (int i = 0; i < pat.steps.length(); ++i)
        {
            const auto c = pat.steps[i];
            if (c == '-') continue;
            Strum st;
            st.id = s.nextId++;
            st.start = barStart + i * 0.5;
            if (st.start >= s.lengthBeats) break;
            // ring until the next strum in the pattern
            int next = i + 1;
            while (next < pat.steps.length() && pat.steps[next] == '-') ++next;
            st.length = (next - i) * 0.5;
            st.frets = chord;
            st.down = c != 'U';
            st.chuck = c == 'X';
            st.palmMute = strumPalmMute;
            st.spreadMs = strumSpreadMs;
            st.velocity = (i % 2 == 0) ? 0.85f : 0.66f;   // accents on the beat
            st.name = chordName();
            s.strums.push_back (st);
        }
    });
    cursor = juce::jmin (song().lengthBeats - grid, barStart + 4.0);
    changed();
}

void EditorContext::moveCursor (double beats)
{
    cursor = juce::jlimit (0.0, song().lengthBeats - grid, snap (cursor + beats));
    changed();
}

void EditorContext::selectNote (int id)
{
    selectedNote = id;
    selectedStrum = -1;
    if (auto* n = song().findNote (id)) { cursor = n->start; lastFret = n->fret; }
    changed();
}

void EditorContext::selectStrum (int id)
{
    selectedStrum = id;
    selectedNote = -1;
    if (auto* s = song().findStrum (id)) { cursor = s->start; chord = s->frets; }
    changed();
}

void EditorContext::auditionNote (int string, int fret)
{
    AuditionMessage m;
    m.type = AuditionMessage::Pluck;
    m.string = string;
    m.fret = fret;
    proc.audition (m);
}

void EditorContext::auditionChord (const FretArray& frets)
{
    AuditionMessage m;
    m.type = AuditionMessage::Chord;
    m.frets = frets;
    proc.audition (m);
}

void EditorContext::auditionBend (int string, float semis)
{
    AuditionMessage m;
    m.type = AuditionMessage::Bend;
    m.string = string;
    m.value = semis;
    proc.audition (m);
}

bool EditorContext::isInScale (int midi) const
{
    const auto& sc = scaleLibrary()[(size_t) juce::jlimit (0, (int) scaleLibrary().size() - 1, scaleIndex)];
    const int pc = ((midi - scaleRoot) % 12 + 12) % 12;
    return std::find (sc.intervals.begin(), sc.intervals.end(), pc) != sc.intervals.end();
}

const Note* EditorContext::noteAt (int string, double beat) const
{
    for (auto& n : song().notes)
        if (n.string == string && beat >= n.start - 1.0e-6 && beat < n.end() - 1.0e-6)
            return &n;
    return nullptr;
}

void EditorContext::saveUiState()
{
    auto& u = proc.uiState;
    u.setProperty ("mode", (int) mode, nullptr);
    u.setProperty ("grid", grid, nullptr);
    u.setProperty ("noteLength", noteLength, nullptr);
    u.setProperty ("scaleRoot", scaleRoot, nullptr);
    u.setProperty ("scaleIndex", scaleIndex, nullptr);
    u.setProperty ("showScale", showScale, nullptr);
    u.setProperty ("zoom", pxPerBeat, nullptr);
    u.setProperty ("pattern", patternIndex, nullptr);
}

void EditorContext::loadUiState()
{
    auto& u = proc.uiState;
    mode         = (Mode) (int) u.getProperty ("mode", 0);
    grid         = u.getProperty ("grid", 0.5);
    noteLength   = u.getProperty ("noteLength", 0.5);
    scaleRoot    = u.getProperty ("scaleRoot", 9);
    scaleIndex   = u.getProperty ("scaleIndex", 0);
    showScale    = u.getProperty ("showScale", true);
    pxPerBeat    = u.getProperty ("zoom", 70.0);
    patternIndex = u.getProperty ("pattern", 2);
}
} // namespace fp
