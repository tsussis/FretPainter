#pragma once

#include "EditorContext.h"

namespace fp
{
/**
    The virtual fretboard. In solo mode you draw notes on it:
      click            = place a note at the cursor (and hear it)
      drag across      = bend (drag further for bigger bends, come back to release)
      drag along       = slide to another fret
      wiggle           = vibrato
      shift + click    = add a note without moving the cursor (double stops)
      right-click      = technique menu
    In strum mode you click frets to build the chord shape.
*/
class FretboardView : public juce::Component, private juce::ChangeListener
{
public:
    explicit FretboardView (EditorContext&);
    ~FretboardView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Marker
    {
        enum Style { Lit, Ring, Ghost };
        int string = 0, fret = 0;
        Style style = Lit;
        float alpha = 1.0f, bend = 0.0f;
        bool selected = false;
        const Note* note = nullptr;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    // geometry: u runs along the neck (0 = nut, 1 = last fret), v across it (0 = top edge, 1 = bottom)
    juce::Point<float> point (float u, float v) const noexcept;
    float fretU (int fret) const noexcept;
    float noteU (int fret) const noexcept;
    float stringV (int string) const noexcept;
    float stringSpacing (float u) const noexcept;
    float halfHeight (float u) const noexcept;
    float centreY (float u) const noexcept;
    bool  hitTestFret (juce::Point<float>, int& string, int& fret) const;
    int   fretFromX (float x) const;
    float bendDirection (int string) const noexcept { return string >= 3 ? 1.0f : -1.0f; }

    void renderBoard();
    std::vector<Marker> collectMarkers() const;
    void drawStrings (juce::Graphics&, const std::vector<Marker>&);
    void drawMarker (juce::Graphics&, const Marker&);
    void drawTechniqueHints (juce::Graphics&, const Marker&);
    void drawGesturePreview (juce::Graphics&);

    EditorContext& ctx;
    juce::Image boardImage;
    bool boardDirty = true;
    float left = 0, right = 0, top = 0, bottom = 0, openWidth = 0;

    struct Gesture
    {
        bool active = false;
        int string = 0, fret = 0, existingId = -1;
        juce::Point<float> start, current;
        float bend = 0, maxBend = 0;
        bool released = false;
        int reversalsX = 0, reversalsY = 0, dirX = 0, dirY = 0;
        float lastX = 0, lastY = 0;
        int slideFret = -1;
        bool addWithoutAdvance = false;
        // strum mode
        int barreFret = -1;
    } gesture;

    int hoverString = -1, hoverFret = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretboardView)
};
} // namespace fp
