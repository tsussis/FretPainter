#include "TabView.h"
#include "NoteMenu.h"
#include "Theme.h"

namespace fp
{
TabView::TabView (EditorContext& c) : ctx (c) { ctx.addChangeListener (this); }
TabView::~TabView() { ctx.removeChangeListener (this); }

// ---------------------------------------------------------------- geometry
float TabView::beatToX (double b) const noexcept { return gutter + (float) ((b - ctx.scrollBeat) * ctx.pxPerBeat); }
double TabView::xToBeat (float x) const noexcept { return ctx.scrollBeat + (double) (x - gutter) / ctx.pxPerBeat; }

float TabView::lineGap() const noexcept
{
    return ((float) getHeight() - ruler - laneHeight - 14.0f) / (float) kNumStrings;
}

float TabView::rowY (int string) const noexcept
{
    const int row = kNumStrings - 1 - string;   // high e on top, like real tab
    return ruler + 6.0f + lineGap() * ((float) row + 0.5f);
}

int TabView::stringFromY (float y) const noexcept
{
    const int row = juce::jlimit (0, kNumStrings - 1, (int) std::floor ((y - ruler - 6.0f) / lineGap()));
    return kNumStrings - 1 - row;
}

juce::Rectangle<float> TabView::laneArea() const noexcept
{
    return { gutter, (float) getHeight() - laneHeight - 4.0f, (float) getWidth() - gutter, laneHeight };
}

juce::Rectangle<float> TabView::pillFor (const Note& n) const
{
    const float h = juce::jmin (lineGap() * 0.9f, 18.0f);
    juce::String text = n.dead ? "x" : juce::String (n.fret);
    if (n.harmonic) text = "<" + text + ">";
    const float w = juce::jmax (h, theme::font (h * 0.8f, true).getStringWidthFloat (text) + 8.0f);
    return { beatToX (n.start) - 2.0f, rowY (n.string) - h * 0.5f, w, h };
}

int TabView::hitNote (juce::Point<float> p, bool& onEdge) const
{
    onEdge = false;
    for (auto it = ctx.song().notes.rbegin(); it != ctx.song().notes.rend(); ++it)
    {
        const auto& n = *it;
        const float x1 = beatToX (n.end());
        const float y = rowY (n.string);
        if (std::abs (p.y - y) > lineGap() * 0.5f) continue;
        if (p.x >= x1 - 6.0f && p.x <= x1 + 3.0f) { onEdge = true; return n.id; }
        if (pillFor (n).expanded (2.0f).contains (p) || (p.x >= beatToX (n.start) && p.x <= x1 && std::abs (p.y - y) < 6.0f))
            return n.id;
    }
    return -1;
}

int TabView::hitStrum (juce::Point<float> p, bool& onEdge) const
{
    onEdge = false;
    const auto lane = laneArea();
    if (! lane.expanded (0.0f, 2.0f).contains (p)) return -1;
    for (auto& s : ctx.song().strums)
    {
        const float x0 = beatToX (s.start), x1 = beatToX (s.end());
        if (p.x >= x1 - 6.0f && p.x <= x1 + 2.0f) { onEdge = true; return s.id; }
        if (p.x >= x0 - 2.0f && p.x < x1) return s.id;
    }
    return -1;
}

void TabView::ensureVisible (double beat)
{
    const double visible = ((double) getWidth() - gutter) / ctx.pxPerBeat;
    if (beat < ctx.scrollBeat || beat > ctx.scrollBeat + visible * 0.92)
    {
        ctx.scrollBeat = juce::jmax (0.0, std::floor (beat / 4.0) * 4.0);
        repaint();
    }
}

// ---------------------------------------------------------------- drawing
void TabView::drawNote (juce::Graphics& g, const Note& n, bool playing)
{
    const bool selected = n.id == ctx.selectedNote;
    const float x0 = beatToX (n.start), x1 = beatToX (n.end());
    const float y = rowY (n.string);
    const float gap = lineGap();
    auto pill = pillFor (n);

    // sustain bar
    g.setColour (theme::accent.withAlpha (selected ? 0.65f : (playing ? 0.6f : 0.28f)));
    g.fillRoundedRectangle (juce::Rectangle<float> (x0, y - 2.0f, juce::jmax (2.0f, x1 - x0 - 2.0f), 4.0f), 2.0f);

    g.setFont (theme::font (11.0f, true));

    // vibrato squiggle along the note
    if (n.vibrato > 0.0f)
    {
        juce::Path wave;
        const float wy = y - gap * 0.42f;
        const float amp = 1.2f + 2.3f * n.vibrato;
        bool first = true;
        for (float x = pill.getRight() + 2.0f; x < x1 - 2.0f; x += 1.5f)
        {
            const float yy = wy + std::sin ((x - x0) * 0.55f) * amp;
            if (first) { wave.startNewSubPath (x, yy); first = false; } else wave.lineTo (x, yy);
        }
        g.setColour (theme::technique);
        g.strokePath (wave, juce::PathStrokeType (1.4f));
    }

    // bend arrows, with "1/2", "full"... labels
    if (n.bendType != BendType::None)
    {
        g.setColour (theme::technique);
        const float bx = pill.getRight() + 1.0f;
        const float topY = y - gap * 0.95f;
        const float riseW = juce::jlimit (8.0f, 26.0f, (x1 - bx) * 0.4f);
        juce::Path p;
        auto head = [&g] (float x, float yy, float dir)
        {
            juce::Path h;
            h.addTriangle (x - 3.5f, yy, x + 3.5f, yy, x, yy + dir * 5.5f);
            g.fillPath (h);
        };
        switch (n.bendType)
        {
            case BendType::Bend:
                p.startNewSubPath (bx, y);
                p.quadraticTo (bx + riseW, y, bx + riseW, topY + 5.0f);
                head (bx + riseW, topY + 5.0f, -1.0f);
                break;
            case BendType::BendRelease:
            {
                p.startNewSubPath (bx, y);
                p.quadraticTo (bx + riseW, y, bx + riseW, topY + 5.0f);
                const float rx = juce::jmax (bx + riseW + 8.0f, x0 + (x1 - x0) * 0.6f);
                p.lineTo (rx, topY + 5.0f);
                p.quadraticTo (rx + riseW * 0.6f, topY + 5.0f, rx + riseW * 0.6f, y - 5.0f);
                head (rx + riseW * 0.6f, y - 5.0f, 1.0f);
                break;
            }
            case BendType::PreBend:
                p.startNewSubPath (pill.getCentreX(), pill.getY());
                p.lineTo (pill.getCentreX(), topY + 5.0f);
                head (pill.getCentreX(), topY + 5.0f, -1.0f);
                break;
            case BendType::PreBendRelease:
                p.startNewSubPath (pill.getCentreX(), pill.getY());
                p.lineTo (pill.getCentreX(), topY + 3.0f);
                p.quadraticTo (bx + riseW, topY + 3.0f, bx + riseW, y - 5.0f);
                head (bx + riseW, y - 5.0f, 1.0f);
                break;
            case BendType::None: break;
        }
        g.strokePath (p, juce::PathStrokeType (1.5f));
        auto label = bendLabel (n.bendAmount);
        g.drawText (label, juce::Rectangle<float> (40.0f, 12.0f).withCentre ({ bx + riseW, topY - 3.0f }).toNearestInt(),
                    juce::Justification::centred);
    }

    // slide line to the target fret
    if (n.slideTo >= 0 && n.slideTo != n.fret)
    {
        const float dir = n.slideTo > n.fret ? -1.0f : 1.0f;
        const float sx0 = pill.getRight() + 2.0f, sx1 = juce::jmax (sx0 + 10.0f, x1 - 14.0f);
        g.setColour (theme::technique);
        g.drawLine (sx0, y + dir * 5.0f, sx1, y - dir * 5.0f, 1.6f);
        g.setColour (theme::text.withAlpha (0.8f));
        g.drawText ("(" + juce::String (n.slideTo) + ")", juce::Rectangle<float> (26.0f, 12.0f).withCentre ({ sx1 + 10.0f, y }).toNearestInt(),
                    juce::Justification::centred);
    }

    // hammer-on / pull-off arc from the previous note on this string
    if (n.legato)
    {
        const Note* prev = nullptr;
        for (auto& o : ctx.song().notes)
            if (o.string == n.string && o.start < n.start - 1.0e-6 && (prev == nullptr || o.start > prev->start)) prev = &o;
        const float px = prev ? pillFor (*prev).getCentreX() : x0 - 20.0f;
        juce::Path arc;
        arc.startNewSubPath (px, y - gap * 0.45f);
        arc.quadraticTo ((px + pill.getCentreX()) * 0.5f, y - gap * 0.95f, pill.getCentreX(), y - gap * 0.45f);
        g.setColour (theme::text.withAlpha (0.75f));
        g.strokePath (arc, juce::PathStrokeType (1.2f));
        const bool up = prev == nullptr || n.fret > prev->fret;
        g.drawText (up ? "H" : "P", juce::Rectangle<float> (14.0f, 12.0f).withCentre ({ (px + pill.getCentreX()) * 0.5f, y - gap * 0.95f }).toNearestInt(),
                    juce::Justification::centred);
    }

    if (n.palmMute)
    {
        g.setColour (theme::textDim);
        g.drawText ("PM", juce::Rectangle<float> (24.0f, 11.0f).withCentre ({ pill.getCentreX(), y + gap * 0.5f }).toNearestInt(),
                    juce::Justification::centred);
    }

    // the fret number itself
    const bool lit = selected || playing;
    if (playing)
    {
        g.setColour (theme::accent.withAlpha (0.3f));
        g.fillRoundedRectangle (pill.expanded (4.0f), 7.0f);
    }
    g.setColour (lit ? theme::accent : juce::Colour (0xff1d1924));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (lit ? theme::accent.brighter (0.3f) : theme::outline.brighter (0.3f));
    g.drawRoundedRectangle (pill, 5.0f, 1.0f);
    g.setColour (lit ? juce::Colours::black : theme::text);
    g.setFont (theme::font (pill.getHeight() * 0.8f, true));
    juce::String text = n.dead ? "x" : juce::String (n.fret);
    if (n.harmonic) text = "<" + text + ">";
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred);
}

void TabView::drawStrum (juce::Graphics& g, const Strum& s, bool playing)
{
    const bool selected = s.id == ctx.selectedStrum;
    const float x0 = beatToX (s.start), x1 = beatToX (s.end());
    const auto lane = laneArea();
    const auto colour = selected || playing ? theme::accent : theme::strumColour;

    // frets in the staff
    g.setFont (theme::font (11.0f, true));
    for (int str = 0; str < kNumStrings; ++str)
    {
        const int f = s.frets[(size_t) str];
        if (f < 0 && ! s.chuck) continue;
        auto r = juce::Rectangle<float> (16.0f, 13.0f).withCentre ({ x0 + 8.0f, rowY (str) });
        g.setColour (juce::Colour (0xff1d1924));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (colour.withAlpha (0.95f));
        g.drawText (s.chuck ? "x" : juce::String (f), r.toNearestInt(), juce::Justification::centred);
    }

    // block in the strum lane
    auto box = juce::Rectangle<float> (x0, lane.getY() + 2.0f, juce::jmax (6.0f, x1 - x0 - 2.0f), lane.getHeight() - 4.0f);
    g.setColour (colour.withAlpha (selected ? 0.35f : 0.16f));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (colour.withAlpha (0.8f));
    g.drawRoundedRectangle (box, 4.0f, selected ? 1.6f : 1.0f);

    // arrow: down-strum points down, up-strum up
    const float ax = x0 + 8.0f, ay0 = box.getY() + 5.0f, ay1 = box.getBottom() - 5.0f;
    juce::Path arrow;
    if (s.down) { arrow.startNewSubPath (ax, ay0); arrow.lineTo (ax, ay1 - 4.0f); arrow.addTriangle (ax - 4, ay1 - 5, ax + 4, ay1 - 5, ax, ay1); }
    else        { arrow.startNewSubPath (ax, ay1); arrow.lineTo (ax, ay0 + 4.0f); arrow.addTriangle (ax - 4, ay0 + 5, ax + 4, ay0 + 5, ax, ay0); }
    g.strokePath (arrow, juce::PathStrokeType (1.8f));
    g.fillPath (arrow);

    if (box.getWidth() > 26.0f)
    {
        g.setColour (theme::text);
        g.setFont (theme::font (11.0f, true));
        juce::String label = s.chuck ? "chuck" : s.name;
        if (s.palmMute) label << " PM";
        g.drawText (label, box.withTrimmedLeft (16.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }
}

void TabView::paint (juce::Graphics& g)
{
    const auto& song = ctx.song();
    const float w = (float) getWidth(), h = (float) getHeight();
    g.fillAll (theme::background);

    const double firstBeat = std::floor (ctx.scrollBeat);
    const double lastBeat = xToBeat (w) + 1.0;

    // bars shading + grid
    for (double b = firstBeat; b < lastBeat; b += ctx.grid)
    {
        const float x = beatToX (b);
        const bool isBeat = std::abs (b - std::round (b)) < 1.0e-6;
        const bool isBar = isBeat && ((int) std::round (b)) % 4 == 0;
        if (isBar && ((int) std::round (b) / 4) % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.018f));
            g.fillRect (x, ruler, (float) (4.0 * ctx.pxPerBeat), h - ruler);
        }
        g.setColour (juce::Colours::white.withAlpha (isBar ? 0.22f : (isBeat ? 0.08f : 0.035f)));
        g.drawVerticalLine ((int) x, ruler, h);
        if (isBar)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::font (11.0f, true));
            g.drawText (juce::String ((int) std::round (b) / 4 + 1), (int) x + 4, 3, 30, 16, juce::Justification::centredLeft);
        }
    }

    // past the end of the loop
    const float endX = beatToX (song.lengthBeats);
    if (endX < w)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (endX, 0.0f, w - endX, h);
        g.setColour (theme::accent.withAlpha (0.6f));
        g.drawVerticalLine ((int) endX, 0.0f, h);
        g.setFont (theme::font (10.0f, true));
        g.drawText ("LOOP", (int) endX + 4, 3, 40, 14, juce::Justification::centredLeft);
    }

    // staff lines and string names
    for (int s = 0; s < kNumStrings; ++s)
    {
        const float y = rowY (s);
        g.setColour (theme::outline.brighter (0.25f));
        g.drawHorizontalLine ((int) y, gutter, juce::jmin (w, endX));
        auto name = pitchClassName (song.tuning[(size_t) s]);
        if (s == kNumStrings - 1) name = name.toLowerCase();
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.0f, true));
        g.drawText (name, 0, (int) (y - 8), (int) gutter - 10, 16, juce::Justification::centredRight);
    }

    // strum lane label
    const auto lane = laneArea();
    g.setColour (theme::panel);
    g.fillRect (juce::Rectangle<float> (0.0f, lane.getY(), gutter - 2.0f, lane.getHeight()));
    g.setColour (theme::textDim);
    g.setFont (theme::font (9.5f, true));
    g.drawText ("STRUM", juce::Rectangle<float> (0.0f, lane.getY(), gutter - 4.0f, lane.getHeight()).toNearestInt(), juce::Justification::centred);

    const bool playing = ctx.isPlaying();
    const double ph = ctx.playhead();

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (juce::Rectangle<int> ((int) gutter, 0, getWidth() - (int) gutter, getHeight()));
        for (auto& s : song.strums)
            drawStrum (g, s, playing && ph >= s.start && ph < s.end());
        for (auto& n : song.notes)
            drawNote (g, n, playing && ph >= n.start && ph < n.end());
    }

    // edit cursor: where the next note you draw will go
    {
        const float x = beatToX (ctx.cursor);
        if (x >= gutter)
        {
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            const float dashes[] { 4.0f, 3.0f };
            g.drawDashedLine ({ x, ruler, x, h }, dashes, 2, 1.2f);
            juce::Path tri;
            tri.addTriangle (x - 5, ruler - 7, x + 5, ruler - 7, x, ruler);
            g.fillPath (tri);
        }
    }

    // playhead
    if (playing)
    {
        const float x = beatToX (ph);
        if (x >= gutter)
        {
            g.setColour (theme::accent.withAlpha (0.25f));
            g.fillRect (x - 3.0f, ruler, 6.0f, h - ruler);
            g.setColour (theme::accent);
            g.drawVerticalLine ((int) x, 0.0f, h);
        }
    }

    g.setColour (theme::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, w);
}

// ---------------------------------------------------------------- mouse
void TabView::mouseMove (const juce::MouseEvent& e)
{
    bool edge = false;
    if (hitNote (e.position, edge) >= 0 || hitStrum (e.position, edge) >= 0)
        setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::IBeamCursor);
}

void TabView::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::None;
    dragUndoPushed = false;
    bool edge = false;

    if (const int id = hitNote (e.position, edge); id >= 0)
    {
        if (e.mods.isPopupMenu()) { showNoteMenu (ctx, id, this); return; }
        ctx.mode = EditorContext::Mode::Solo;
        ctx.selectNote (id);
        const auto* n = ctx.song().findNote (id);
        drag = edge ? Drag::ResizeNote : Drag::MoveNote;
        dragId = id;
        dragOrigStart = n->start;
        dragOrigLength = n->length;
        dragOrigString = n->string;
        dragDownBeat = xToBeat (e.position.x);
        ctx.auditionNote (n->string, n->fret);
        return;
    }

    if (const int id = hitStrum (e.position, edge); id >= 0)
    {
        ctx.mode = EditorContext::Mode::Strum;
        ctx.selectStrum (id);
        const auto* s = ctx.song().findStrum (id);
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Down strum", true, s->down && ! s->chuck);
            m.addItem (2, "Up strum", true, ! s->down && ! s->chuck);
            m.addItem (3, "Chuck (muted)", true, s->chuck);
            m.addItem (4, "Palm mute", true, s->palmMute);
            m.addSeparator();
            m.addItem (5, "Use current chord shape");
            m.addItem (6, "Delete strum");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, id] (int r)
            {
                if (r == 6) { ctx.selectStrum (id); ctx.deleteSelection(); return; }
                const auto chord = ctx.chord;
                const auto name = ctx.chordName();
                if (r > 0) ctx.edit ([&] (Song& song)
                {
                    if (auto* st = song.findStrum (id))
                    {
                        if (r == 1) { st->down = true;  st->chuck = false; }
                        if (r == 2) { st->down = false; st->chuck = false; }
                        if (r == 3) st->chuck = ! st->chuck;
                        if (r == 4) st->palmMute = ! st->palmMute;
                        if (r == 5) { st->frets = chord; st->name = name; }
                    }
                });
            });
            return;
        }
        drag = edge ? Drag::ResizeStrum : Drag::MoveStrum;
        dragId = id;
        dragOrigStart = s->start;
        dragOrigLength = s->length;
        dragDownBeat = xToBeat (e.position.x);
        ctx.auditionChord (s->frets);
        return;
    }

    // empty space: move the cursor
    drag = Drag::Cursor;
    ctx.selectedNote = ctx.selectedStrum = -1;
    ctx.cursor = juce::jlimit (0.0, ctx.song().lengthBeats - ctx.grid, ctx.snapDown (juce::jmax (0.0, xToBeat (e.position.x))));
    ctx.changed();
}

void TabView::mouseDrag (const juce::MouseEvent& e)
{
    const double beat = xToBeat (e.position.x);
    const double L = ctx.song().lengthBeats;

    auto editLive = [this] (const std::function<void (Song&)>& fn)
    {
        ctx.edit (fn, ! dragUndoPushed);   // only the first change of a drag goes on the undo stack
        dragUndoPushed = true;
    };

    switch (drag)
    {
        case Drag::Cursor:
            ctx.cursor = juce::jlimit (0.0, L - ctx.grid, ctx.snapDown (juce::jmax (0.0, beat)));
            ctx.changed();
            break;
        case Drag::MoveNote:
        {
            const double start = juce::jlimit (0.0, L - ctx.grid, ctx.snap (dragOrigStart + (beat - dragDownBeat)));
            const int str = e.mods.isShiftDown() ? dragOrigString : stringFromY (e.position.y);
            const auto* n = ctx.song().findNote (dragId);
            if (n && (std::abs (n->start - start) > 1.0e-6 || n->string != str))
            {
                editLive ([&] (Song& s) { if (auto* x = s.findNote (dragId)) { x->start = start; x->string = str; } });
                ctx.cursor = start;
            }
            break;
        }
        case Drag::ResizeNote:
        {
            const double len = juce::jmax (ctx.grid * 0.5, ctx.snap (dragOrigLength + (beat - dragDownBeat)));
            const auto* n = ctx.song().findNote (dragId);
            if (n && std::abs (n->length - len) > 1.0e-6)
                editLive ([&] (Song& s) { if (auto* x = s.findNote (dragId)) x->length = juce::jmin (len, L - x->start); });
            break;
        }
        case Drag::MoveStrum:
        {
            const double start = juce::jlimit (0.0, L - ctx.grid, ctx.snap (dragOrigStart + (beat - dragDownBeat)));
            const auto* st = ctx.song().findStrum (dragId);
            if (st && std::abs (st->start - start) > 1.0e-6)
                editLive ([&] (Song& s) { if (auto* x = s.findStrum (dragId)) x->start = start; });
            break;
        }
        case Drag::ResizeStrum:
        {
            const double len = juce::jmax (ctx.grid * 0.5, ctx.snap (dragOrigLength + (beat - dragDownBeat)));
            const auto* st = ctx.song().findStrum (dragId);
            if (st && std::abs (st->length - len) > 1.0e-6)
                editLive ([&] (Song& s) { if (auto* x = s.findStrum (dragId)) x->length = juce::jmin (len, L - x->start); });
            break;
        }
        case Drag::None: break;
    }
}

void TabView::mouseUp (const juce::MouseEvent&) { drag = Drag::None; }

void TabView::mouseDoubleClick (const juce::MouseEvent& e)
{
    bool edge = false;
    if (hitNote (e.position, edge) >= 0 || hitStrum (e.position, edge) >= 0) return;

    ctx.cursor = juce::jlimit (0.0, ctx.song().lengthBeats - ctx.grid, ctx.snapDown (juce::jmax (0.0, xToBeat (e.position.x))));
    if (laneArea().contains (e.position))
    {
        ctx.mode = EditorContext::Mode::Strum;
        ctx.addStrumAtCursor (true, false);
    }
    else if (e.position.y > ruler)
    {
        ctx.mode = EditorContext::Mode::Solo;
        const int s = stringFromY (e.position.y);
        ctx.addNoteAtCursor (s, ctx.lastFret, {}, false);
        ctx.auditionNote (s, ctx.lastFret);
    }
}

void TabView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const double anchor = xToBeat (e.position.x);
        ctx.pxPerBeat = juce::jlimit (20.0, 320.0, ctx.pxPerBeat * (w.deltaY > 0 ? 1.15 : 1.0 / 1.15));
        ctx.scrollBeat = juce::jmax (0.0, anchor - (e.position.x - gutter) / ctx.pxPerBeat);
    }
    else
    {
        const float delta = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        ctx.scrollBeat = juce::jlimit (0.0, juce::jmax (0.0, ctx.song().lengthBeats - 1.0),
                                       ctx.scrollBeat - delta * 600.0 / ctx.pxPerBeat);
    }
    repaint();
}
} // namespace fp
