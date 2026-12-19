#pragma once

#include "EditorContext.h"

namespace fp
{
/**
    The tab timeline: six lines with fret numbers, bend arrows, vibrato
    squiggles, slides and hammer-on arcs, plus a lane for strums.
      click empty space  = move the cursor (where the next note goes)
      drag a note        = move it in time or to another string
      drag a note's end  = change its length
      double-click       = add a note (staff) or a strum (bottom lane)
      right-click        = technique menu
      mouse wheel        = scroll,  Ctrl/Cmd + wheel = zoom
*/
class TabView : public juce::Component, private juce::ChangeListener
{
public:
    explicit TabView (EditorContext&);
    ~TabView() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void ensureVisible (double beat);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    float  beatToX (double beat) const noexcept;
    double xToBeat (float x) const noexcept;
    float  rowY (int string) const noexcept;
    int    stringFromY (float y) const noexcept;
    float  lineGap() const noexcept;
    juce::Rectangle<float> laneArea() const noexcept;
    juce::Rectangle<float> pillFor (const Note&) const;
    int    hitNote (juce::Point<float>, bool& onEdge) const;
    int    hitStrum (juce::Point<float>, bool& onEdge) const;

    void drawNote (juce::Graphics&, const Note&, bool playing);
    void drawStrum (juce::Graphics&, const Strum&, bool playing);

    EditorContext& ctx;

    enum class Drag { None, Cursor, MoveNote, ResizeNote, MoveStrum, ResizeStrum };
    Drag drag = Drag::None;
    int dragId = -1;
    double dragOrigStart = 0, dragOrigLength = 0, dragDownBeat = 0;
    int dragOrigString = 0;
    bool dragUndoPushed = false;

    static constexpr float gutter = 42.0f, ruler = 22.0f, laneHeight = 30.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabView)
};
} // namespace fp
