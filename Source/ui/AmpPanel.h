#pragma once

#include "PluginProcessor.h"

namespace fp
{
/** Amp-style knobs along the bottom, all automatable from the DAW. */
class AmpPanel : public juce::Component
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
    juce::ComboBox pickupBox;
    juce::Label pickupLabel { {}, "Pickup" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pickupAttachment;
};
} // namespace fp
