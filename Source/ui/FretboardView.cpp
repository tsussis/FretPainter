#include "FretboardView.h"
#include "NoteMenu.h"
#include "Theme.h"

namespace fp
{
namespace
{
constexpr float kStringTop = 0.09f, kStringSpan = 0.82f;
constexpr float kNutTaper = 0.80f;   // the nut end looks smaller: a hint of perspective

float realFretPos (int n) { return 1.0f - std::pow (2.0f, -(float) n / 12.0f); }

/** Bend amounts a drawn gesture snaps to: 1/4, 1/2, full, 1 1/2, 2 steps (in semitones). */
float quantiseBend (float raw)
{
    if (raw < 0.35f) return 0.0f;
    const float steps[] { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f };
    float best = steps[0];
    for (auto s : steps) if (std::abs (raw - s) < std::abs (raw - best)) best = s;
    return best;
}
} // namespace

FretboardView::FretboardView (EditorContext& c) : ctx (c)
{
    ctx.addChangeListener (this);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

FretboardView::~FretboardView() { ctx.removeChangeListener (this); }

void FretboardView::resized()
{
    openWidth = 46.0f;
    left   = openWidth + 14.0f;
    right  = (float) getWidth() - 18.0f;
    top    = 44.0f;
    bottom = (float) getHeight() - 16.0f;
    boardDirty = true;
}

// ---------------------------------------------------------------- geometry
float FretboardView::halfHeight (float u) const noexcept
{
    return (bottom - top) * 0.5f * (kNutTaper + (1.0f - kNutTaper) * u);
}

float FretboardView::centreY (float u) const noexcept
{
    return (top + bottom) * 0.5f + (u - 0.5f) * (bottom - top) * 0.05f;
}

juce::Point<float> FretboardView::point (float u, float v) const noexcept
{
    const float x = left + u * (right - left);
    const float h = halfHeight (u);
    return { x, centreY (u) - h + v * 2.0f * h };
}

float FretboardView::fretU (int n) const noexcept
{
    // halfway between real fret spacing and even spacing: looks real, high frets stay clickable
    return 0.55f * realFretPos (n) / realFretPos (kNumFrets) + 0.45f * (float) n / (float) kNumFrets;
}

float FretboardView::noteU (int fret) const noexcept
{
    if (fret <= 0) return -(openWidth * 0.55f) / (right - left);
    const float a = fretU (fret - 1), b = fretU (fret);
    return a + 0.62f * (b - a);   // fingers sit just behind the fret wire
}

float FretboardView::stringV (int s) const noexcept
{
    const int row = kNumStrings - 1 - s;   // high e drawn on top, matching the tab
    return kStringTop + (float) row * kStringSpan / (float) (kNumStrings - 1);
}

float FretboardView::stringSpacing (float u) const noexcept
{
    return 2.0f * halfHeight (u) * kStringSpan / (float) (kNumStrings - 1);
}

int FretboardView::fretFromX (float x) const
{
    const float u = (x - left) / (right - left);
    if (u < 0.0f) return 0;
    for (int n = 1; n <= kNumFrets; ++n)
        if (u <= fretU (n)) return n;
    return kNumFrets;
}

bool FretboardView::hitTestFret (juce::Point<float> p, int& string, int& fret) const
{
    const float u = (p.x - left) / (right - left);
    if (p.x < left - openWidth - 6.0f || u > 1.02f) return false;
    fret = fretFromX (p.x);

    const float uc = juce::jmax (0.0f, u);
    const float h = halfHeight (uc);
    const float v = (p.y - (centreY (uc) - h)) / (2.0f * h);
    const float rowF = (v - kStringTop) / (kStringSpan / (float) (kNumStrings - 1));
    const int row = juce::roundToInt (rowF);
    if (row < 0 || row >= kNumStrings || std::abs (rowF - (float) row) > 0.75f) return false;
    string = kNumStrings - 1 - row;
    return true;
}

// ---------------------------------------------------------------- static board image
void FretboardView::renderBoard()
{
    const float scale = juce::Component::getApproximateScaleFactorForComponent (this);
    const int w = juce::jmax (1, getWidth()), h = juce::jmax (1, getHeight());
    boardImage = juce::Image (juce::Image::ARGB, juce::roundToInt (w * scale), juce::roundToInt (h * scale), true);
    juce::Graphics g (boardImage);
    g.addTransform (juce::AffineTransform::scale (scale));

    // stage-light background
    juce::ColourGradient bg (juce::Colour (0xff2b1630), (float) w * 0.55f, (float) h * 0.55f,
                             juce::Colour (0xff09070b), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

    auto quad = [this] (float u0, float u1, float v0, float v1)
    {
        juce::Path p;
        p.startNewSubPath (point (u0, v0));
        p.lineTo (point (u1, v0));
        p.lineTo (point (u1, v1));
        p.lineTo (point (u0, v1));
        p.closeSubPath();
        return p;
    };

    // drop shadow under the neck
    {
        auto shadow = quad (-0.02f, 1.02f, 0.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillPath (shadow, juce::AffineTransform::translation (0.0f, 10.0f));
    }

    // rosewood board
    auto board = quad (0.0f, 1.03f, 0.0f, 1.0f);
    {
        juce::ColourGradient wood (juce::Colour (0xff23140d), 0.0f, top, juce::Colour (0xff1d110b), 0.0f, bottom, false);
        wood.addColour (0.45, juce::Colour (0xff3d2517));
        wood.addColour (0.6,  juce::Colour (0xff36200f));
        g.setGradientFill (wood);
        g.fillPath (board);

        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (board);
        juce::Random rng (1234);
        for (int i = 0; i < 90; ++i)
        {
            const float v = rng.nextFloat();
            const float phase = rng.nextFloat() * 6.0f, freq = 3.0f + rng.nextFloat() * 9.0f;
            juce::Path grain;
            for (float u = -0.02f; u <= 1.05f; u += 0.01f)
            {
                auto pt = point (u, v + 0.006f * std::sin (u * freq + phase));
                if (u <= -0.02f) grain.startNewSubPath (pt); else grain.lineTo (pt);
            }
            const bool dark = rng.nextBool();
            g.setColour (dark ? juce::Colours::black.withAlpha (0.10f + 0.12f * rng.nextFloat())
                              : juce::Colour (0xffc08a5a).withAlpha (0.03f + 0.04f * rng.nextFloat()));
            g.strokePath (grain, juce::PathStrokeType (0.5f + rng.nextFloat() * 1.3f));
        }
    }

    // pearl block inlays
    auto inlay = [&] (int fret, float v0, float v1)
    {
        const float a = fretU (fret - 1), b = fretU (fret), wdt = b - a;
        auto p = quad (a + wdt * 0.2f, b - wdt * 0.2f, v0, v1);
        juce::ColourGradient pearl (juce::Colour (0xfff4efe4), point (a, v0).x, point (a, v0).y,
                                    juce::Colour (0xffc9c2b5), point (b, v1).x, point (b, v1).y, false);
        g.setGradientFill (pearl);
        g.setOpacity (0.85f);
        g.fillPath (p);
        g.setOpacity (1.0f);
    };
    for (int f : { 3, 5, 7, 9, 15, 17, 19, 21 }) inlay (f, 0.38f, 0.62f);
    inlay (12, 0.16f, 0.36f);
    inlay (12, 0.64f, 0.84f);

    // cream binding
    g.setColour (juce::Colour (0xffe9dfc6));
    { juce::Path p; p.startNewSubPath (point (0.0f, 0.0f)); p.lineTo (point (1.03f, 0.0f)); g.strokePath (p, juce::PathStrokeType (3.0f)); }
    { juce::Path p; p.startNewSubPath (point (0.0f, 1.0f)); p.lineTo (point (1.03f, 1.0f)); g.strokePath (p, juce::PathStrokeType (3.0f)); }

    // fret wires
    for (int n = 1; n <= kNumFrets; ++n)
    {
        const float u = fretU (n);
        const auto a = point (u, -0.005f), b = point (u, 1.005f);
        const float t = 3.2f - 1.0f * u;
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine (a.x + 2.0f, a.y, b.x + 2.0f, b.y, t);
        juce::ColourGradient metal (juce::Colour (0xff8b8b92), a.x - t, a.y, juce::Colour (0xffe8e8ee), a.x + t, a.y, false);
        g.setGradientFill (metal);
        g.drawLine (a.x, a.y, b.x, b.y, t);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawLine (a.x - t * 0.25f, a.y, b.x - t * 0.25f, b.y, 0.7f);
    }

    // bone nut
    {
        auto nut = quad (-0.012f, 0.0f, -0.01f, 1.01f);
        g.setColour (juce::Colour (0xffece4d2));
        g.fillPath (nut);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.strokePath (nut, juce::PathStrokeType (1.0f));
    }

    // "open strings" zone left of the nut
    {
        auto zone = juce::Rectangle<float> (left - openWidth - 10.0f, point (0, 0).y - 4.0f,
                                            openWidth - 2.0f, point (0, 1).y - point (0, 0).y + 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.035f));
        g.fillRoundedRectangle (zone, 6.0f);
        g.setColour (theme::textDim.withAlpha (0.6f));
        g.setFont (theme::font (10.0f, true));
        g.drawText ("OPEN", zone.withHeight (14.0f).translated (0.0f, -16.0f).toNearestInt(), juce::Justification::centred);
    }
    boardDirty = false;
}

// ---------------------------------------------------------------- markers
std::vector<FretboardView::Marker> FretboardView::collectMarkers() const
{
    std::vector<Marker> out;
    const auto& song = ctx.song();
    auto& engine = ctx.proc.getEngine();

    if (ctx.isPlaying())
    {
        // what's sounding right now comes straight from the audio engine
        for (int s = 0; s < kNumStrings; ++s)
        {
            const int f = engine.displayFret[(size_t) s].load();
            if (f < 0) continue;
            Marker m;
            m.string = s; m.fret = f; m.style = Marker::Lit;
            m.alpha = juce::jlimit (0.35f, 1.0f, engine.displayLevel[(size_t) s].load() + 0.3f);
            m.bend = engine.displayBend[(size_t) s].load();
            out.push_back (m);
        }
        if (ctx.mode == EditorContext::Mode::Solo)
        {
            // upcoming notes as rings, so you can see where the hand goes next
            const double ph = ctx.playhead();
            std::array<bool, kNumStrings> used {};
            for (auto& n : song.notes)
            {
                double ahead = n.start - ph;
                if (ahead < 0) ahead += song.lengthBeats;
                if (ahead <= 0.02 || ahead > 1.5 || used[(size_t) n.string]) continue;
                used[(size_t) n.string] = true;
                Marker m;
                m.string = n.string; m.fret = n.fret; m.style = Marker::Ring;
                m.alpha = (float) (1.0 - ahead / 1.5) * 0.9f;
                m.note = &n;
                out.push_back (m);
            }
        }
        return out;
    }

    if (ctx.mode == EditorContext::Mode::Strum)
    {
        for (int s = 0; s < kNumStrings; ++s)
        {
            Marker m;
            m.string = s; m.fret = ctx.chord[(size_t) s]; m.style = Marker::Lit;
            out.push_back (m);
        }
        return out;
    }

    // stopped, solo: notes under the cursor, plus the ones just before as ghosts
    for (auto& n : song.notes)
    {
        const bool atCursor = ctx.cursor >= n.start - 1.0e-6 && ctx.cursor < n.end() - 1.0e-6;
        const bool justBefore = ! atCursor && n.end() <= ctx.cursor + 1.0e-6 && n.end() > ctx.cursor - 1.01;
        if (! atCursor && ! justBefore) continue;
        Marker m;
        m.string = n.string; m.fret = n.fret; m.note = &n;
        m.selected = n.id == ctx.selectedNote;
        if (atCursor)
        {
            m.style = Marker::Lit;
            m.alpha = std::abs (n.start - ctx.cursor) < 1.0e-6 ? 1.0f : 0.55f;   // still ringing from earlier
        }
        else
        {
            m.style = Marker::Ghost;
            m.alpha = 0.6f;
        }
        out.push_back (m);
    }
    return out;
}

void FretboardView::drawStrings (juce::Graphics& g, const std::vector<Marker>& markers)
{
    const auto now = (float) juce::Time::getMillisecondCounterHiRes() * 0.001f;
    auto& engine = ctx.proc.getEngine();

    for (int s = 0; s < kNumStrings; ++s)
    {
        const float v = stringV (s);
        const float thick = (3.3f - 0.42f * (float) s) * (0.85f + 0.15f * (bottom - top) / 300.0f);
        const bool wound = s <= 2;
        const auto colour = wound ? juce::Colour (0xffcbbfa8) : juce::Colour (0xffe2e2e8);

        // where is this string pressed, and how far is it bent?
        const Marker* lit = nullptr;
        for (auto& m : markers)
            if (m.string == s && m.style == Marker::Lit && m.fret >= 0) lit = &m;

        float bendSemis = lit ? lit->bend : 0.0f;
        if (gesture.active && gesture.string == s && ctx.mode == EditorContext::Mode::Solo) bendSemis = gesture.bend;
        if (! lit && ! gesture.active) bendSemis = 0.0f;
        if (lit && ! ctx.isPlaying() && lit->note && lit->note->bendType != BendType::None && ! gesture.active)
            bendSemis = 0.0f;   // stopped: show the bend as an arrow, not a bent string

        const int fret = gesture.active && gesture.string == s && ctx.mode == EditorContext::Mode::Solo
                             ? gesture.fret : (lit ? lit->fret : -1);

        juce::Path path;
        const auto start = point (-0.012f, v);
        const auto end = point (1.03f, v);
        path.startNewSubPath (start);
        juce::Point<float> fretted = end;
        if (fret > 0 && std::abs (bendSemis) > 0.01f)
        {
            const float u = noteU (fret);
            fretted = point (u, v).translated (0.0f, bendDirection (s) * bendSemis * stringSpacing (u) * 0.33f);
            // the bent string makes a gentle curve from the nut, through the finger, to the bridge
            path.quadraticTo (point (u * 0.6f, v).translated (0.0f, (fretted.y - point (u, v).y) * 0.6f), fretted);
            path.quadraticTo (point (u + (1.03f - u) * 0.35f, v).translated (0.0f, (fretted.y - point (u, v).y) * 0.5f), end);
        }
        else
        {
            if (fret > 0) fretted = point (noteU (fret), v);
            else if (fret == 0) fretted = start;
            path.lineTo (end);
        }

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.strokePath (path, juce::PathStrokeType (thick), juce::AffineTransform::translation (0.0f, thick + 1.0f));
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thick));
        if (wound)
        {
            juce::Path dashed;
            const float dashes[] { 1.0f, 1.6f };
            juce::PathStrokeType (thick * 0.8f).createDashedStroke (dashed, path, dashes, 2);
            g.setColour (colour.brighter (0.2f));
            g.fillPath (dashed);
        }
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.strokePath (path, juce::PathStrokeType (juce::jmax (0.6f, thick * 0.3f)), juce::AffineTransform::translation (0.0f, -thick * 0.25f));

        // the ringing part of the string glows (from the finger to the bridge)
        const float level = ctx.isPlaying() || engine.displayLevel[(size_t) s].load() > 0.02f
                                ? engine.displayLevel[(size_t) s].load() : 0.0f;
        if (level > 0.02f && fret >= 0)
        {
            juce::Path glow;
            const int steps = 60;
            for (int i = 0; i <= steps; ++i)
            {
                const float t = (float) i / (float) steps;
                auto p = fretted + (end - fretted) * t;
                // a little shimmer so the string looks alive
                p.y += std::sin (t * 40.0f + now * 50.0f) * level * 1.2f * std::sin (t * juce::MathConstants<float>::pi);
                if (i == 0) glow.startNewSubPath (p); else glow.lineTo (p);
            }
            g.setColour (theme::accent.withAlpha (0.18f * level));
            g.strokePath (glow, juce::PathStrokeType (thick + 8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (theme::accent.withAlpha (0.35f * level));
            g.strokePath (glow, juce::PathStrokeType (thick + 3.0f));
            g.setColour (theme::accent.brighter (0.4f).withAlpha (0.9f * level));
            g.strokePath (glow, juce::PathStrokeType (juce::jmax (1.2f, thick * 0.7f)));
        }
    }
}

void FretboardView::drawMarker (juce::Graphics& g, const Marker& m)
{
    const float v = stringV (m.string);

    if (m.fret < 0)
    {
        // muted string (strum mode): an X in the open zone
        const auto p = point (noteU (0), v);
        g.setColour (theme::rootNote.withAlpha (0.9f));
        const float r = 6.0f;
        g.drawLine (p.x - r, p.y - r, p.x + r, p.y + r, 2.5f);
        g.drawLine (p.x - r, p.y + r, p.x + r, p.y - r, 2.5f);
        return;
    }

    const float u = noteU (m.fret);
    auto p = point (u, v);
    if (m.fret > 0 && std::abs (m.bend) > 0.01f)
        p.y += bendDirection (m.string) * m.bend * stringSpacing (u) * 0.33f;

    const float r = juce::jlimit (8.0f, 15.0f, stringSpacing (juce::jmax (0.0f, u)) * 0.42f);
    auto circle = juce::Rectangle<float> (r * 2, r * 2).withCentre (p);
    const auto label = juce::String (m.fret);

    switch (m.style)
    {
        case Marker::Lit:
        {
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (theme::accent.withAlpha (0.10f * m.alpha));
                g.fillEllipse (circle.expanded ((float) i * 4.0f));
            }
            g.setColour (theme::accent.withAlpha (m.alpha));
            g.fillEllipse (circle);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawEllipse (circle, 1.2f);
            g.setColour (juce::Colours::black);
            g.setFont (theme::font (r * 1.15f, true));
            g.drawText (m.fret == 0 ? "0" : label, circle.toNearestInt(), juce::Justification::centred);
            break;
        }
        case Marker::Ring:
        {
            g.setColour (juce::Colour (0xff15121a).withAlpha (0.85f * m.alpha));
            g.fillEllipse (circle);
            g.setColour (theme::accent.withAlpha (m.alpha));
            g.drawEllipse (circle.reduced (1.0f), 2.0f);
            g.drawEllipse (circle.expanded (5.0f), 1.0f);
            g.setColour (theme::text.withAlpha (m.alpha));
            g.setFont (theme::font (r * 1.05f, true));
            g.drawText (label, circle.toNearestInt(), juce::Justification::centred);
            break;
        }
        case Marker::Ghost:
        {
            g.setColour (juce::Colours::white.withAlpha (0.18f * m.alpha));
            g.fillEllipse (circle);
            g.setColour (juce::Colours::white.withAlpha (0.45f * m.alpha));
            g.drawEllipse (circle, 1.0f);
            g.setColour (theme::text.withAlpha (0.7f * m.alpha));
            g.setFont (theme::font (r * 1.0f, true));
            g.drawText (label, circle.toNearestInt(), juce::Justification::centred);
            break;
        }
    }

    if (m.selected)
    {
        g.setColour (juce::Colours::white);
        g.drawEllipse (circle.expanded (4.0f), 1.6f);
    }
}

void FretboardView::drawTechniqueHints (juce::Graphics& g, const Marker& m)
{
    if (m.note == nullptr || m.style != Marker::Lit || ctx.isPlaying() || gesture.active) return;
    const auto& n = *m.note;
    const float u = noteU (n.fret);
    const auto p = point (u, stringV (n.string));
    const float r = juce::jlimit (8.0f, 15.0f, stringSpacing (juce::jmax (0.0f, u)) * 0.42f);
    g.setColour (theme::technique);
    g.setFont (theme::font (12.0f, true));

    if (n.bendType != BendType::None)
    {
        const float dir = bendDirection (n.string);
        const float len = r + 10.0f + 8.0f * n.bendAmount;
        juce::Path arrow;
        arrow.startNewSubPath (p.translated (r * 0.7f, 0.0f));
        arrow.quadraticTo (p.translated (r + 12.0f, 0.0f), p.translated (r + 12.0f, dir * len));
        g.strokePath (arrow, juce::PathStrokeType (2.0f));
        const auto tip = p.translated (r + 12.0f, dir * len);
        juce::Path head;
        head.addTriangle (tip.translated (-4.5f, 0.0f), tip.translated (4.5f, 0.0f), tip.translated (0.0f, dir * 7.0f));
        g.fillPath (head);
        auto text = bendLabel (n.bendAmount);
        if (n.bendType == BendType::BendRelease)    text << " + rel";
        if (n.bendType == BendType::PreBend)        text = "pre " + text;
        if (n.bendType == BendType::PreBendRelease) text = "pre " + text + " rel";
        g.drawText (text, juce::Rectangle<float> (70.0f, 14.0f).withCentre (tip.translated (34.0f, dir * 4.0f)).toNearestInt(),
                    juce::Justification::centredLeft);
    }

    if (n.vibrato > 0.0f)
    {
        juce::Path wave;
        const float y = p.y - r - 7.0f;
        for (int i = 0; i <= 24; ++i)
        {
            const float x = p.x - r + (float) i * (r * 2.0f / 24.0f);
            const float yy = y + std::sin ((float) i * 0.8f) * (1.5f + 2.5f * n.vibrato);
            if (i == 0) wave.startNewSubPath (x, yy); else wave.lineTo (x, yy);
        }
        g.strokePath (wave, juce::PathStrokeType (1.6f));
    }

    if (n.slideTo >= 0 && n.slideTo != n.fret)
    {
        const auto target = point (noteU (n.slideTo), stringV (n.string));
        const float dirX = target.x > p.x ? 1.0f : -1.0f;
        const auto a = p.translated (dirX * (r + 3.0f), 0.0f), b = target.translated (-dirX * (r + 3.0f), 0.0f);
        const float dashes[] { 5.0f, 4.0f };
        g.drawDashedLine ({ a, b }, dashes, 2, 2.0f);
        juce::Path head;
        head.addTriangle (b.translated (0.0f, -5.0f), b.translated (0.0f, 5.0f), b.translated (dirX * 8.0f, 0.0f));
        g.fillPath (head);
        Marker t;
        t.string = n.string; t.fret = n.slideTo; t.style = Marker::Ring; t.alpha = 0.8f;
        drawMarker (g, t);
    }

    juce::StringArray tags;
    if (n.legato)   tags.add ("H/P");
    if (n.palmMute) tags.add ("P.M.");
    if (n.harmonic) tags.add ("harm.");
    if (n.dead)     tags.add ("x");
    if (! tags.isEmpty())
    {
        g.setColour (theme::text.withAlpha (0.85f));
        g.setFont (theme::font (11.0f, true));
        g.drawText (tags.joinIntoString (" "), juce::Rectangle<float> (80.0f, 14.0f).withCentre (p.translated (0.0f, r + 11.0f)).toNearestInt(),
                    juce::Justification::centred);
    }
}

void FretboardView::drawGesturePreview (juce::Graphics& g)
{
    if (! gesture.active || ctx.mode != EditorContext::Mode::Solo) return;
    const float u = noteU (gesture.fret);
    const auto p = point (u, stringV (gesture.string));

    g.setFont (theme::font (14.0f, true));
    juce::String text;
    if (gesture.reversalsX + gesture.reversalsY >= 3) text = "vibrato";
    else if (gesture.maxBend > 0.0f)
        text = (gesture.released ? "bend " + bendLabel (gesture.maxBend) + " + release" : "bend " + bendLabel (gesture.bend > 0 ? gesture.bend : gesture.maxBend));
    else if (gesture.slideFret >= 0 && gesture.slideFret != gesture.fret)
    {
        text = "slide " + juce::String (gesture.fret) + " > " + juce::String (gesture.slideFret);
        const auto target = point (noteU (gesture.slideFret), stringV (gesture.string));
        g.setColour (theme::technique);
        g.drawLine ({ p, target }, 3.0f);
        Marker t; t.string = gesture.string; t.fret = gesture.slideFret; t.style = Marker::Ring;
        drawMarker (g, t);
    }
    if (text.isEmpty()) return;

    auto box = juce::Rectangle<float> (theme::font (14.0f, true).getStringWidthFloat (text) + 16.0f, 22.0f)
                   .withCentre (p.translated (0.0f, -34.0f));
    box = box.withX (juce::jlimit (4.0f, (float) getWidth() - box.getWidth() - 4.0f, box.getX()))
             .withY (juce::jmax (2.0f, box.getY()));
    g.setColour (juce::Colour (0xee15121a));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (theme::technique);
    g.drawRoundedRectangle (box, 6.0f, 1.2f);
    g.drawText (text, box.toNearestInt(), juce::Justification::centred);
}

void FretboardView::paint (juce::Graphics& g)
{
    if (boardDirty || ! boardImage.isValid()) renderBoard();
    g.drawImage (boardImage, getLocalBounds().toFloat());

    const auto markers = collectMarkers();
    const auto& song = ctx.song();

    // scale overlay: where the "safe" notes are
    if (ctx.showScale && ctx.mode == EditorContext::Mode::Solo)
    {
        for (int s = 0; s < kNumStrings; ++s)
            for (int f = 0; f <= kNumFrets; ++f)
            {
                const int midi = song.midiNoteFor (s, f);
                if (! ctx.isInScale (midi)) continue;
                const auto p = point (noteU (f), stringV (s));
                const bool root = ctx.isRoot (midi);
                const float r = root ? 5.0f : 4.0f;
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.fillEllipse (juce::Rectangle<float> (r * 2 + 2, r * 2 + 2).withCentre (p));
                g.setColour (root ? theme::rootNote : juce::Colours::white.withAlpha (0.75f));
                g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (p));
            }
    }

    drawStrings (g, markers);

    // fret numbers above the neck; the ones in use light up
    std::array<bool, kNumFrets + 1> active {};
    for (auto& m : markers) if (m.fret >= 0 && m.style == Marker::Lit) active[(size_t) m.fret] = true;
    for (int f = 1; f <= kNumFrets; ++f)
    {
        const auto p = point (noteU (f), 0.0f).translated (0.0f, -20.0f);
        const bool on = active[(size_t) f];
        g.setColour (on ? theme::accent : theme::text.withAlpha (f % 12 == 0 || f == 3 || f == 5 || f == 7 || f == 9 ? 0.85f : 0.45f));
        g.setFont (theme::font (on ? 19.0f : 14.0f, true));
        g.drawText (juce::String (f), juce::Rectangle<float> (40.0f, 22.0f).withCentre (p).toNearestInt(), juce::Justification::centred);
    }

    for (auto& m : markers) if (m.style != Marker::Lit) drawMarker (g, m);
    for (auto& m : markers) if (m.style == Marker::Lit) drawMarker (g, m);
    for (auto& m : markers) drawTechniqueHints (g, m);

    // hover hint
    if (hoverString >= 0 && ! gesture.active && ! ctx.isPlaying())
    {
        const auto p = point (noteU (hoverFret), stringV (hoverString));
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre (p), 1.5f);
        g.setFont (theme::font (11.0f, true));
        g.setColour (theme::text);
        g.drawText (noteName (song.midiNoteFor (hoverString, hoverFret), true),
                    juce::Rectangle<float> (40.0f, 14.0f).withCentre (p.translated (0.0f, -18.0f)).toNearestInt(),
                    juce::Justification::centred);
    }

    drawGesturePreview (g);

    // big label, top-left: the scale, or the chord being built
    g.setFont (theme::font (18.0f, true));
    juce::String title;
    if (ctx.mode == EditorContext::Mode::Strum)
    {
        auto name = ctx.chordName();
        title = name.isEmpty() ? "Build a chord" : name;
    }
    else if (ctx.showScale)
    {
        title = pitchClassName (ctx.scaleRoot) + " " + scaleLibrary()[(size_t) ctx.scaleIndex].name;
    }
    g.setColour (theme::text);
    g.drawText (title, 14, 6, 300, 22, juce::Justification::centredLeft);
}

// ---------------------------------------------------------------- mouse
void FretboardView::mouseMove (const juce::MouseEvent& e)
{
    int s, f;
    if (hitTestFret (e.position, s, f)) { hoverString = s; hoverFret = f; }
    else hoverString = hoverFret = -1;
    repaint();
}

void FretboardView::mouseExit (const juce::MouseEvent&)
{
    hoverString = hoverFret = -1;
    repaint();
}

void FretboardView::mouseDown (const juce::MouseEvent& e)
{
    int s, f;
    if (! hitTestFret (e.position, s, f)) return;

    if (ctx.mode == EditorContext::Mode::Strum)
    {
        if (f == 0) ctx.chord[(size_t) s] = ctx.chord[(size_t) s] == 0 ? -1 : 0;
        else        ctx.chord[(size_t) s] = ctx.chord[(size_t) s] == f ? -1 : f;
        gesture = {};
        gesture.active = true;
        gesture.string = s;
        gesture.barreFret = f;
        ctx.changed();
        return;
    }

    // solo mode: is there already a note here, on this string, starting at the cursor?
    int existing = -1;
    for (auto& n : ctx.song().notes)
        if (n.string == s && std::abs (n.start - ctx.cursor) < 1.0e-6) existing = n.id;

    if (e.mods.isPopupMenu())
    {
        if (existing >= 0) showNoteMenu (ctx, existing, this);
        return;
    }

    gesture = {};
    gesture.active = true;
    gesture.string = s;
    gesture.fret = f;
    gesture.existingId = (existing >= 0 && ctx.song().findNote (existing)->fret == f) ? existing : -1;
    gesture.start = gesture.current = e.position;
    gesture.lastX = e.position.x;
    gesture.lastY = e.position.y;
    gesture.addWithoutAdvance = e.mods.isShiftDown();
    ctx.auditionNote (s, f);
    repaint();
}

void FretboardView::mouseDrag (const juce::MouseEvent& e)
{
    if (! gesture.active) return;

    if (ctx.mode == EditorContext::Mode::Strum)
    {
        // drag across strings to make a barre at the same fret
        int s, f;
        if (gesture.barreFret > 0 && hitTestFret (e.position, s, f))
        {
            const int lo = juce::jmin (s, gesture.string), hi = juce::jmax (s, gesture.string);
            for (int i = lo; i <= hi; ++i) ctx.chord[(size_t) i] = gesture.barreFret;
            ctx.changed();
        }
        return;
    }

    gesture.current = e.position;
    const float u = noteU (gesture.fret);
    const float spacing = stringSpacing (juce::jmax (0.0f, u));

    // across the string = bend
    const float across = std::abs (e.position.y - gesture.start.y) / spacing;
    const float raw = across * 2.0f;   // one string-spacing = a full-step bend
    gesture.bend = quantiseBend (raw);
    gesture.maxBend = juce::jmax (gesture.maxBend, gesture.bend);
    gesture.released = gesture.maxBend >= 1.0f && raw < gesture.maxBend * 0.35f;

    // back-and-forth = vibrato
    auto track = [] (float pos, float& last, int& dir, int& reversals)
    {
        const float d = pos - last;
        if (std::abs (d) < 4.0f) return;
        const int nd = d > 0 ? 1 : -1;
        if (dir != 0 && nd != dir) ++reversals;
        dir = nd;
        last = pos;
    };
    track (e.position.x, gesture.lastX, gesture.dirX, gesture.reversalsX);
    track (e.position.y, gesture.lastY, gesture.dirY, gesture.reversalsY);
    const bool vibrato = gesture.reversalsX + gesture.reversalsY >= 3;

    // along the string = slide
    const int alongFret = fretFromX (e.position.x);
    gesture.slideFret = (! vibrato && gesture.maxBend == 0.0f && alongFret != gesture.fret && across < 0.6f) ? alongFret : -1;

    if (vibrato) gesture.bend = 0.0f;
    ctx.auditionBend (gesture.string, gesture.released ? 0.0f : juce::jmin (raw, 4.0f) * (gesture.maxBend > 0 ? 1.0f : 0.0f));
    repaint();
}

void FretboardView::mouseUp (const juce::MouseEvent&)
{
    if (! gesture.active) return;
    gesture.active = false;

    if (ctx.mode == EditorContext::Mode::Strum)
    {
        ctx.auditionChord (ctx.chord);
        if (ctx.selectedStrum >= 0)
        {
            const int id = ctx.selectedStrum;
            const auto frets = ctx.chord;
            const auto name = ctx.chordName();
            ctx.edit ([&] (Song& s) { if (auto* st = s.findStrum (id)) { st->frets = frets; st->name = name; } });
        }
        ctx.changed();
        return;
    }

    ctx.auditionBend (gesture.string, 0.0f);

    const bool vibrato = gesture.reversalsX + gesture.reversalsY >= 3;
    const int reversals = gesture.reversalsX + gesture.reversalsY;
    const bool bent = gesture.maxBend > 0.0f && ! vibrato;
    const bool slid = gesture.slideFret >= 0 && gesture.slideFret != gesture.fret;
    const bool anyTechnique = vibrato || bent || slid;
    const auto g = gesture;

    auto apply = [g, vibrato, bent, slid, reversals] (Note& n)
    {
        if (bent)
        {
            n.bendType = g.released ? BendType::BendRelease : BendType::Bend;
            n.bendAmount = g.maxBend;
        }
        if (vibrato) n.vibrato = juce::jlimit (0.3f, 1.0f, 0.2f + 0.06f * (float) reversals);
        if (slid) n.slideTo = g.slideFret;
    };

    if (g.existingId >= 0)
    {
        if (anyTechnique)
        {
            ctx.selectNote (g.existingId);
            ctx.modifySelectedNote (apply);
        }
        else ctx.selectNote (g.existingId);
    }
    else
    {
        ctx.addNoteAtCursor (g.string, g.fret, apply, ! g.addWithoutAdvance);
    }
    repaint();
}
} // namespace fp
