#include "PluginEditor.h"

FretPainterEditor::FretPainterEditor (FretPainterProcessor& p)
    : AudioProcessorEditor (&p), processor (p), ctx (p),
      header (ctx), tab (ctx), fretboard (ctx), tools (ctx), amp (p)
{
    setLookAndFeel (&lookAndFeel);
    for (juce::Component* c : { (juce::Component*) &header, (juce::Component*) &tab, (juce::Component*) &fretboard,
                                (juce::Component*) &tools, (juce::Component*) &amp })
        addAndMakeVisible (c);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1000, 680, 2400, 1500);
    const int w = processor.uiState.getProperty ("width", 1240);
    const int h = processor.uiState.getProperty ("height", 820);
    setSize (w, h);
    startTimerHz (30);
}

FretPainterEditor::~FretPainterEditor()
{
    ctx.saveUiState();
    processor.uiState.setProperty ("width", getWidth(), nullptr);
    processor.uiState.setProperty ("height", getHeight(), nullptr);
    setLookAndFeel (nullptr);
}

void FretPainterEditor::paint (juce::Graphics& g)
{
    g.fillAll (fp::theme::background);
}

void FretPainterEditor::resized()
{
    auto r = getLocalBounds();
    header.setBounds (r.removeFromTop (50));
    amp.setBounds (r.removeFromBottom (118));
    tools.setBounds (r.removeFromBottom (62));
    tab.setBounds (r.removeFromTop (juce::jmax (200, (int) (r.getHeight() * 0.40f))));
    fretboard.setBounds (r);
}

void FretPainterEditor::timerCallback()
{
    header.refreshTransport();
    const bool playing = ctx.isPlaying();

    if (playing)
    {
        tab.ensureVisible (ctx.playhead());
        tab.repaint();
        fretboard.repaint();
    }
    else
    {
        // keep animating strings while they ring out after you click them
        auto& engine = processor.getEngine();
        for (int s = 0; s < fp::kNumStrings; ++s)
            if (engine.displayLevel[(size_t) s].load() > 0.02f) { fretboard.repaint(); break; }
        if (wasPlaying) { tab.repaint(); fretboard.repaint(); }
    }
    wasPlaying = playing;
}

bool FretPainterEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();

    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        ctx.deleteSelection();
        return true;
    }
    if (mods.isCommandDown() && (code == 'Z' || code == 'z'))
    {
        if (mods.isShiftDown() ? processor.redo() : processor.undo()) ctx.changed();
        return true;
    }
    if (mods.isCommandDown() && (code == 'Y' || code == 'y'))
    {
        if (processor.redo()) ctx.changed();
        return true;
    }
    if (code == juce::KeyPress::spaceKey)
    {
        processor.setInternalPlaying (! processor.isInternalPlaying(), ctx.snapDown (ctx.cursor));
        return true;
    }
    if (code == juce::KeyPress::leftKey)  { ctx.moveCursor (-ctx.grid); tab.ensureVisible (ctx.cursor); return true; }
    if (code == juce::KeyPress::rightKey) { ctx.moveCursor (ctx.grid);  tab.ensureVisible (ctx.cursor); return true; }

    // up / down move the selected note to the next string
    if ((code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) && ctx.song().findNote (ctx.selectedNote))
    {
        const int d = code == juce::KeyPress::upKey ? 1 : -1;
        ctx.modifySelectedNote ([d] (fp::Note& n) { n.string = juce::jlimit (0, fp::kNumStrings - 1, n.string + d); });
        return true;
    }

    // type a fret number for the selected note (two digits within a moment = 10..22)
    if (code >= '0' && code <= '9' && ! mods.isCommandDown() && ctx.song().findNote (ctx.selectedNote))
    {
        const int digit = code - '0';
        const auto now = juce::Time::getMillisecondCounter();
        int fret = digit;
        if (typedFret >= 1 && now - typedAt < 700 && typedFret * 10 + digit <= fp::kNumFrets) fret = typedFret * 10 + digit;
        typedFret = fret;
        typedAt = now;
        ctx.modifySelectedNote ([fret] (fp::Note& n) { n.fret = fret; });
        if (auto* n = ctx.song().findNote (ctx.selectedNote)) ctx.auditionNote (n->string, n->fret);
        return true;
    }
    return false;
}
