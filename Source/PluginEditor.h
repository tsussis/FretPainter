#pragma once

#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/EditorContext.h"
#include "ui/HeaderBar.h"
#include "ui/TabView.h"
#include "ui/FretboardView.h"
#include "ui/ToolPanel.h"
#include "ui/AmpPanel.h"

class FretPainterEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit FretPainterEditor (FretPainterProcessor&);
    ~FretPainterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;

    FretPainterProcessor& processor;
    fp::theme::LookAndFeel lookAndFeel;
    fp::EditorContext ctx;
    fp::HeaderBar header;
    fp::TabView tab;
    fp::FretboardView fretboard;
    fp::ToolPanel tools;
    fp::AmpPanel amp;
    juce::TooltipWindow tooltips { this, 600 };

    bool wasPlaying = false;
    int typedFret = -1;
    juce::uint32 typedAt = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretPainterEditor)
};
