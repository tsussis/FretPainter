#pragma once

#include "EditorContext.h"

namespace fp
{
/**
    The strip under the fretboard. Its buttons change with the mode:
      Solo  - technique buttons that act on the selected note, note length, snap
      Strum - chord picker, down/up/chuck strums, strum patterns, strum speed
*/
class ToolPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit ToolPanel (EditorContext&);
    ~ToolPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();
    void toggleTechnique (int which);

    EditorContext& ctx;

    // solo
    juce::OwnedArray<juce::TextButton> techniqueButtons;
    juce::ComboBox lengthBox;
    juce::Label lengthLabel { {}, "Length" };

    // strum
    juce::ComboBox chordBox, patternBox;
    juce::TextButton downButton { "Down" }, upButton { "Up" }, chuckButton { "Chuck" },
                     fillButton { "Fill bar" }, palmButton { "P.M." };
    juce::Slider spreadSlider;
    juce::Label spreadLabel { {}, "Speed" };

    // shared
    juce::ComboBox gridBox;
    juce::Label gridLabel { {}, "Snap" };
    juce::TextButton deleteButton { "Delete" };
    juce::String info;
};
} // namespace fp
