#include "AmpPanel.h"
#include "Theme.h"

namespace fp
{
AmpPanel::AmpPanel (FretPainterProcessor& p)
{
    struct Def { const char* id; const char* name; const char* tip; };
    const Def defs[] {
        { "gain",     "Gain",     "Amp drive: low = clean, high = crunch / lead" },
        { "bass",     "Bass",     "Low end" },
        { "mids",     "Mids",     "Midrange: push it for lead tones" },
        { "treble",   "Treble",   "Top end" },
        { "echo",     "Echo",     "Dotted-eighth echo, synced to tempo" },
        { "reverb",   "Reverb",   "Room / hall reverb" },
        { "master",   "Master",   "Output level" },
        { "tone",     "Pick",     "Picking brightness: soft thumb to hard pick" },
        { "sustain",  "Sustain",  "How long strings ring" },
        { "humanize", "Humanize", "Little timing and velocity variations, like a real player" },
    };

    for (auto& d : defs)
    {
        auto* k = knobs.add (new Knob());
        k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k->slider.setTooltip (d.tip);
        k->slider.getProperties().set ("showValue", juce::String (d.id) != "master");
        k->slider.setPopupDisplayEnabled (true, true, this);
        k->label.setText (d.name, juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setFont (theme::font (12.0f, true));
        k->label.setColour (juce::Label::textColourId, theme::textDim);
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
        k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, d.id, k->slider);
    }

    addAndMakeVisible (pickupBox);
    pickupBox.addItemList ({ "Neck", "Middle", "Bridge" }, 1);
    pickupBox.setTooltip ("Neck = warm and round, Bridge = bright and biting");
    pickupAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "pickup", pickupBox);
    addAndMakeVisible (pickupLabel);
    pickupLabel.setFont (theme::font (12.0f, true));
    pickupLabel.setColour (juce::Label::textColourId, theme::textDim);
    pickupLabel.setJustificationType (juce::Justification::centred);
}

void AmpPanel::paint (juce::Graphics& g)
{
    juce::ColourGradient grad (juce::Colour (0xff1a161f), 0, 0, juce::Colour (0xff0f0d12), 0, (float) getHeight(), false);
    g.setGradientFill (grad);
    g.fillAll();
    g.setColour (theme::outline);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    g.setFont (theme::font (11.0f, true));
    g.setColour (theme::accent);
    g.drawText ("AMP", 14, 8, 60, 14, juce::Justification::centredLeft);
    g.setColour (theme::textDim);
    g.drawText ("GUITAR", 14 + (getWidth() - 24) * 7 / 11 + 4, 8, 80, 14, juce::Justification::centredLeft);

    // divider between amp and guitar sections
    const int x = 14 + (getWidth() - 24) * 7 / 11;
    g.setColour (theme::outline);
    g.drawVerticalLine (x, 10.0f, (float) getHeight() - 10.0f);
}

void AmpPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 6);
    r.removeFromTop (16);
    const int total = knobs.size() + 1;
    const int w = r.getWidth() / total;
    for (int i = 0; i < knobs.size(); ++i)
    {
        auto cell = r.removeFromLeft (w);
        auto* k = knobs[i];
        k->label.setBounds (cell.removeFromBottom (16));
        k->slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), cell.getHeight()), cell.getHeight()));
    }
    auto cell = r;
    pickupLabel.setBounds (cell.removeFromBottom (16));
    pickupBox.setBounds (cell.withSizeKeepingCentre (juce::jmin (90, cell.getWidth() - 6), 26));
}
} // namespace fp
