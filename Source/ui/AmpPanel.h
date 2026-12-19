#pragma once

#include "PluginProcessor.h"

namespace fp
{
/** Amp-style knobs along the bottom, all automatable from the DAW. */
class AmpPanel : public juce::Component, private juce::Timer
{
public:
    explicit AmpPanel (FretPainterProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    juce::OwnedArray<Knob> knobs;
    void timerCallback() override;
    void rebuildPickupList();

    FretPainterProcessor& processor;
    juce::ComboBox soundBox, guitarBox, pickupBox;
    juce::Label soundLabel { {}, "Sound" }, guitarLabel { {}, "Guitar" }, pickupLabel { {}, "Pickup" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soundAttachment, guitarAttachment;
    static constexpr float kGuitarCells = 4.4f;   // width of the Sound / Guitar / Pickup area, in knob widths
    int shownGuitar = -1, shownPickup = -1;
};
} // namespace fp
