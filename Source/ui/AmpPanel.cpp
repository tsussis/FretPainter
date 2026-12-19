#include "AmpPanel.h"
#include "Theme.h"

namespace fp
{
AmpPanel::AmpPanel (FretPainterProcessor& p) : processor (p)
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

    addAndMakeVisible (soundBox);
    soundBox.addItemList ({ "Sampled", "Modelled" }, 1);
    soundBox.setTooltip ("Sampled: real recorded guitar notes, re-voiced for the guitar and pickup you choose.\n"
                         "Modelled: a pure physical model of the strings (lighter on memory, very smooth bends).");
    soundAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "sound", soundBox);

    addAndMakeVisible (guitarBox);
    for (auto& m : models::all()) guitarBox.addItem (m.name, guitarBox.getNumItems() + 1);
    guitarAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "guitar", guitarBox);

    // The pickup switch has different positions on each guitar, so its list is rebuilt
    // whenever the guitar changes and it talks to the parameter directly.
    addAndMakeVisible (pickupBox);
    pickupBox.onChange = [this]
    {
        const int idx = pickupBox.getSelectedItemIndex();
        if (idx < 0 || idx == shownPickup) return;
        shownPickup = idx;
        if (auto* param = processor.apvts.getParameter ("pickup"))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) idx));
            param->endChangeGesture();
        }
    };

    for (auto* l : { &soundLabel, &guitarLabel, &pickupLabel })
    {
        addAndMakeVisible (*l);
        l->setFont (theme::font (12.0f, true));
        l->setColour (juce::Label::textColourId, theme::textDim);
        l->setJustificationType (juce::Justification::centred);
    }
    timerCallback();
    startTimerHz (10);
}

void AmpPanel::rebuildPickupList()
{
    const auto& m = models::get (shownGuitar);
    pickupBox.clear (juce::dontSendNotification);
    for (int i = 0; i < m.numSwitchPositions; ++i)
        pickupBox.addItem (m.switchPositions[(size_t) i].label, i + 1);
    guitarBox.setTooltip (m.description);
    pickupBox.setTooltip (juce::String ("Pickup switch on the ") + m.name);
    shownPickup = -1;
}

void AmpPanel::timerCallback()
{
    const int guitar = (int) processor.apvts.getRawParameterValue ("guitar")->load();
    if (guitar != shownGuitar)
    {
        shownGuitar = guitar;
        rebuildPickupList();
    }
    const auto& m = models::get (guitar);
    const int pickup = juce::jlimit (0, m.numSwitchPositions - 1,
                                     (int) processor.apvts.getRawParameterValue ("pickup")->load());
    if (pickup != shownPickup)
    {
        shownPickup = pickup;
        pickupBox.setSelectedItemIndex (pickup, juce::dontSendNotification);
    }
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
    // divider between amp and guitar sections (7 amp knobs, then the guitar controls)
    const float w = (float) (getWidth() - 24) / ((float) knobs.size() + kGuitarCells);
    const int x = 12 + (int) (7.0f * w);
    g.drawText ("GUITAR", x + 6, 8, 80, 14, juce::Justification::centredLeft);

    g.setColour (theme::outline);
    g.drawVerticalLine (x, 10.0f, (float) getHeight() - 10.0f);
}

void AmpPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 6);
    r.removeFromTop (16);
    const int w = (int) ((float) r.getWidth() / ((float) knobs.size() + kGuitarCells));
    for (int i = 0; i < knobs.size(); ++i)
    {
        auto cell = r.removeFromLeft (w);
        auto* k = knobs[i];
        k->label.setBounds (cell.removeFromBottom (16));
        k->slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), cell.getHeight()), cell.getHeight()));
    }
    auto soundCell = r.removeFromLeft (r.getWidth() * 27 / 100);
    soundLabel.setBounds (soundCell.removeFromBottom (16));
    soundBox.setBounds (soundCell.withSizeKeepingCentre (soundCell.getWidth() - 8, 26));
    auto guitarCell = r.removeFromLeft (r.getWidth() * 55 / 100);
    guitarLabel.setBounds (guitarCell.removeFromBottom (16));
    guitarBox.setBounds (guitarCell.withSizeKeepingCentre (guitarCell.getWidth() - 8, 26));
    auto cell = r;
    pickupLabel.setBounds (cell.removeFromBottom (16));
    pickupBox.setBounds (cell.withSizeKeepingCentre (cell.getWidth() - 8, 26));
}
} // namespace fp
