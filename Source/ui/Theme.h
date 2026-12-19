#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace fp::theme
{
inline const juce::Colour background   { 0xff0c0a0f };
inline const juce::Colour panel        { 0xff16131b };
inline const juce::Colour panelLight   { 0xff221d29 };
inline const juce::Colour outline      { 0xff3a3343 };
inline const juce::Colour text         { 0xffece8f1 };
inline const juce::Colour textDim      { 0xff8e8798 };
inline const juce::Colour accent       { 0xfff5b731 };   // warm amber, the "lit note" colour
inline const juce::Colour accentDark   { 0xff8a5f10 };
inline const juce::Colour rootNote     { 0xffe4575c };
inline const juce::Colour technique    { 0xff55d4c4 };   // bends, vibrato labels
inline const juce::Colour strumColour  { 0xff7fa8ff };

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::ComboBox::backgroundColourId, panelLight);
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::TextButton::buttonColourId, panelLight);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::trackColourId, accent);
        setColour (juce::Slider::backgroundColourId, panelLight);
        setColour (juce::Slider::thumbColourId, accent);
        setColour (juce::TooltipWindow::backgroundColourId, panelLight);
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, outline);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        auto r = bounds.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float radius = size * 0.5f;

        // arc track
        juce::Path track, value;
        track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, endAngle, true);
        g.setColour (outline);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float angle = startAngle + pos * (endAngle - startAngle);
        value.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, angle, true);
        g.setColour (accent);
        g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // knob body
        auto body = r.reduced (size * 0.16f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3540), body.getX(), body.getY(),
                                                 juce::Colour (0xff141118), body.getRight(), body.getBottom(), false));
        g.fillEllipse (body);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (body, 1.0f);

        // pointer
        const float pr = body.getWidth() * 0.5f;
        juce::Point<float> tip (c.x + std::sin (angle) * pr * 0.82f, c.y - std::cos (angle) * pr * 0.82f);
        juce::Point<float> base (c.x + std::sin (angle) * pr * 0.45f, c.y - std::cos (angle) * pr * 0.45f);
        g.setColour (accent);
        g.drawLine ({ base, tip }, 2.2f);

        // value in the middle, like an amp-style readout
        if (s.getProperties()["showValue"])
        {
            g.setColour (text);
            g.setFont (font (size * 0.24f, true));
            const auto v = s.getValue();
            g.drawText (juce::String (v, s.getMaximum() <= 1.0 ? 1 : 0), body.toNearestInt(), juce::Justification::centred);
        }
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto base = on ? accent : panelLight;
        if (over) base = base.brighter (0.12f);
        if (down) base = base.darker (0.15f);
        g.setColour (base);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? accent.brighter (0.3f) : outline);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (14.0f, h * 0.48f), true); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (panelLight);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (outline);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (accent);
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }
};
} // namespace fp::theme
