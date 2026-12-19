#include "HeaderBar.h"
#include "Theme.h"

namespace fp
{
HeaderBar::HeaderBar (EditorContext& c) : ctx (c)
{
    for (auto* b : { &soloButton, &strumButton, &playButton, &undoButton, &redoButton, &scaleToggle })
        addAndMakeVisible (b);

    soloButton.setTooltip ("Solo mode: draw single notes, bends, slides and vibrato on the fretboard");
    strumButton.setTooltip ("Strum mode: build chords on the fretboard and place strums");
    soloButton.setRadioGroupId (1);
    strumButton.setRadioGroupId (1);
    soloButton.onClick  = [this] { ctx.mode = EditorContext::Mode::Solo;  ctx.changed(); };
    strumButton.onClick = [this] { ctx.mode = EditorContext::Mode::Strum; ctx.changed(); };

    playButton.setTooltip ("Preview the pattern (when your DAW is playing, it follows the DAW instead)");
    playButton.onClick = [this]
    {
        ctx.proc.setInternalPlaying (! ctx.proc.isInternalPlaying(), ctx.snapDown (ctx.cursor));
        refreshTransport();
    };

    undoButton.onClick = [this] { if (ctx.proc.undo()) ctx.changed(); };
    redoButton.onClick = [this] { if (ctx.proc.redo()) ctx.changed(); };
    undoButton.setTooltip ("Undo (Ctrl/Cmd + Z)");
    redoButton.setTooltip ("Redo (Ctrl/Cmd + Shift + Z)");

    scaleToggle.setClickingTogglesState (true);
    scaleToggle.setTooltip ("Show the scale's notes on the fretboard (red dots are the root)");
    scaleToggle.onClick = [this] { ctx.showScale = scaleToggle.getToggleState(); ctx.changed(); };

    addAndMakeVisible (bpmSlider);
    bpmSlider.setSliderStyle (juce::Slider::LinearBar);
    bpmSlider.setRange (40.0, 260.0, 1.0);
    bpmSlider.setValue (120.0, juce::dontSendNotification);
    bpmSlider.setTextValueSuffix (" BPM");
    bpmSlider.setTooltip ("Tempo for the preview. Inside a DAW the DAW's tempo is used.");
    bpmSlider.onValueChange = [this] { ctx.proc.setInternalBpm (bpmSlider.getValue()); };

    addAndMakeVisible (lengthBox);
    for (int bars : { 1, 2, 4, 8, 16 })
        lengthBox.addItem (juce::String (bars) + (bars == 1 ? " bar" : " bars"), bars);
    lengthBox.setTooltip ("How long the pattern is before it loops");
    lengthBox.onChange = [this]
    {
        const double beats = lengthBox.getSelectedId() * 4.0;
        if (std::abs (beats - ctx.song().lengthBeats) > 1.0e-6)
            ctx.edit ([beats] (Song& s) { s.lengthBeats = beats; });
    };

    addAndMakeVisible (keyBox);
    for (int i = 0; i < 12; ++i) keyBox.addItem (pitchClassName (i), i + 1);
    keyBox.setTooltip ("Key (root note) of the scale overlay");
    keyBox.onChange = [this] { ctx.scaleRoot = keyBox.getSelectedId() - 1; ctx.changed(); };

    addAndMakeVisible (scaleBox);
    for (int i = 0; i < (int) scaleLibrary().size(); ++i) scaleBox.addItem (scaleLibrary()[(size_t) i].name, i + 1);
    scaleBox.onChange = [this] { ctx.scaleIndex = scaleBox.getSelectedId() - 1; ctx.changed(); };

    addAndMakeVisible (tuningBox);
    for (int i = 0; i < (int) tuningLibrary().size(); ++i) tuningBox.addItem (tuningLibrary()[(size_t) i].name, i + 1);
    tuningBox.setTooltip ("Guitar tuning");
    tuningBox.onChange = [this]
    {
        const int idx = tuningBox.getSelectedId() - 1;
        if (idx < 0) return;
        const auto t = tuningLibrary()[(size_t) idx].notes;
        if (t != ctx.song().tuning) ctx.edit ([t] (Song& s) { s.tuning = t; });
    };

    ctx.addChangeListener (this);
    refresh();
}

HeaderBar::~HeaderBar() { ctx.removeChangeListener (this); }

void HeaderBar::refresh()
{
    soloButton.setToggleState (ctx.mode == EditorContext::Mode::Solo, juce::dontSendNotification);
    strumButton.setToggleState (ctx.mode == EditorContext::Mode::Strum, juce::dontSendNotification);
    scaleToggle.setToggleState (ctx.showScale, juce::dontSendNotification);
    lengthBox.setSelectedId (juce::jmax (1, (int) std::round (ctx.song().lengthBeats / 4.0)), juce::dontSendNotification);
    keyBox.setSelectedId (ctx.scaleRoot + 1, juce::dontSendNotification);
    scaleBox.setSelectedId (ctx.scaleIndex + 1, juce::dontSendNotification);
    int tuningId = 0;
    for (int i = 0; i < (int) tuningLibrary().size(); ++i)
        if (tuningLibrary()[(size_t) i].notes == ctx.song().tuning) tuningId = i + 1;
    tuningBox.setSelectedId (tuningId, juce::dontSendNotification);
    undoButton.setEnabled (ctx.proc.canUndo());
    redoButton.setEnabled (ctx.proc.canRedo());
    refreshTransport();
}

void HeaderBar::refreshTransport()
{
    const bool host = ctx.proc.isHostPlaying();
    const bool internal = ctx.proc.isInternalPlaying();
    playButton.setButtonText (host ? "DAW" : (internal ? "Stop" : "Play"));
    playButton.setToggleState (host || internal, juce::dontSendNotification);
    if (ctx.proc.hasHostTempo())
    {
        bpmSlider.setEnabled (false);
        bpmSlider.setValue (ctx.proc.getCurrentBpm(), juce::dontSendNotification);
    }
    else bpmSlider.setEnabled (true);
}

void HeaderBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    g.setColour (theme::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    // logo: a lit "note" and the name
    const float cy = (float) getHeight() * 0.5f;
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (theme::accent.withAlpha (0.12f));
        g.fillEllipse (juce::Rectangle<float> (12.0f + i * 5.0f, 12.0f + i * 5.0f).withCentre ({ 24.0f, cy }));
    }
    g.setColour (theme::accent);
    g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ 24.0f, cy }));
    g.setFont (theme::font (19.0f, true));
    g.setColour (theme::text);
    g.drawText ("FRET", 40, 0, 60, getHeight(), juce::Justification::centredLeft);
    g.setColour (theme::accent);
    g.drawText ("PAINTER", 89, 0, 90, getHeight(), juce::Justification::centredLeft);
}

void HeaderBar::resized()
{
    auto r = getLocalBounds().reduced (8, 9);
    r.removeFromLeft (180);
    soloButton.setBounds (r.removeFromLeft (72));
    r.removeFromLeft (4);
    strumButton.setBounds (r.removeFromLeft (72));
    r.removeFromLeft (16);
    playButton.setBounds (r.removeFromLeft (64));
    r.removeFromLeft (6);
    bpmSlider.setBounds (r.removeFromLeft (92));
    r.removeFromLeft (6);
    lengthBox.setBounds (r.removeFromLeft (84));

    redoButton.setBounds (r.removeFromRight (52));
    r.removeFromRight (4);
    undoButton.setBounds (r.removeFromRight (52));
    r.removeFromRight (14);
    tuningBox.setBounds (r.removeFromRight (juce::jmin (170, juce::jmax (110, r.getWidth() / 3))));
    r.removeFromRight (10);
    scaleBox.setBounds (r.removeFromRight (juce::jmin (150, juce::jmax (100, r.getWidth() / 2))));
    r.removeFromRight (4);
    keyBox.setBounds (r.removeFromRight (58));
    r.removeFromRight (4);
    scaleToggle.setBounds (r.removeFromRight (60));
}
} // namespace fp
