#pragma once

#include "EditorContext.h"

namespace fp
{
/** Top bar: mode switch, play/stop, tempo, loop length, scale and tuning, undo/redo. */
class HeaderBar : public juce::Component, private juce::ChangeListener
{
public:
    explicit HeaderBar (EditorContext&);
    ~HeaderBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshTransport();

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();

    EditorContext& ctx;
    juce::TextButton soloButton { "SOLO" }, strumButton { "STRUM" }, playButton { "Play" },
                     undoButton { "Undo" }, redoButton { "Redo" }, scaleToggle { "Scale" };
    juce::Slider bpmSlider;
    juce::ComboBox lengthBox, keyBox, scaleBox, tuningBox;
    juce::Label bpmLabel;
};
} // namespace fp
