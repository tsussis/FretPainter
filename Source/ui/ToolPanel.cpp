#include "ToolPanel.h"
#include "Theme.h"

namespace fp
{
namespace
{
enum Tech { HalfBend, BendHalfStep, FullBend, BendRelease, PreBend, Vibrato, SlideUp, SlideDown, Legato, PalmMute, Harmonic, Dead, NumTech };
const char* techNames[] { "1/4", "1/2", "Full", "Bend+Rel", "Pre-bend", "Vibrato", "Slide Up", "Slide Dn", "H/P", "P.M.", "Harm.", "Dead" };
const char* techTips[] {
    "Quarter-step 'blues curl' bend",
    "Half-step bend (1 semitone)",
    "Full-step bend (2 semitones). Or drag across the string on the fretboard.",
    "Bend up, then release back down",
    "Bend before picking, then pick the bent note",
    "Vibrato. Or wiggle the mouse while placing the note.",
    "Slide up 2 frets. Or drag along the string.",
    "Slide down 2 frets",
    "Hammer-on / pull-off: no new pick attack",
    "Palm mute: chunky, short notes",
    "Harmonic (natural on frets 12, 7, 5... otherwise a pinch harmonic)",
    "Dead / muted note (x)" };

struct LengthDef { const char* name; double beats; };
const LengthDef lengths[] { { "1/32", 0.125 }, { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/8 dot", 0.75 }, { "1/4", 1.0 },
                            { "1/4 dot", 1.5 }, { "1/2", 2.0 }, { "Whole", 4.0 }, { "1/8 trip", 1.0 / 3.0 }, { "1/16 trip", 1.0 / 6.0 } };
} // namespace

ToolPanel::ToolPanel (EditorContext& c) : ctx (c)
{
    for (int i = 0; i < NumTech; ++i)
    {
        auto* b = techniqueButtons.add (new juce::TextButton (techNames[i]));
        b->setTooltip (techTips[i]);
        b->onClick = [this, i] { toggleTechnique (i); };
        addAndMakeVisible (b);
    }

    auto setupLengths = [] (juce::ComboBox& box)
    {
        for (int i = 0; i < (int) std::size (lengths); ++i) box.addItem (lengths[i].name, i + 1);
    };
    addAndMakeVisible (lengthBox);
    setupLengths (lengthBox);
    lengthBox.setTooltip ("Length of new notes (also changes the selected note)");
    lengthBox.onChange = [this]
    {
        const int i = lengthBox.getSelectedId() - 1;
        if (i < 0) return;
        ctx.noteLength = lengths[i].beats;
        if (ctx.song().findNote (ctx.selectedNote))
            ctx.modifySelectedNote ([this] (Note& n) { n.length = juce::jmin (ctx.noteLength, ctx.song().lengthBeats - n.start); });
    };

    addAndMakeVisible (gridBox);
    setupLengths (gridBox);
    gridBox.setTooltip ("Snap: the rhythmic grid notes line up to");
    gridBox.onChange = [this]
    {
        const int i = gridBox.getSelectedId() - 1;
        if (i >= 0) { ctx.grid = lengths[i].beats; ctx.changed(); }
    };

    for (auto* l : { &lengthLabel, &gridLabel, &spreadLabel })
    {
        addAndMakeVisible (l);
        l->setFont (theme::font (11.0f, true));
        l->setColour (juce::Label::textColourId, theme::textDim);
        l->setJustificationType (juce::Justification::centredRight);
    }

    // strum controls
    addAndMakeVisible (chordBox);
    chordBox.setTooltip ("Pick a chord shape, or click frets on the fretboard to make your own");
    for (int i = 0; i < (int) chordLibrary().size(); ++i) chordBox.addItem (chordLibrary()[(size_t) i].name, i + 1);
    chordBox.setTextWhenNothingSelected ("Custom");
    chordBox.onChange = [this]
    {
        const int i = chordBox.getSelectedId() - 1;
        if (i < 0) return;
        ctx.chord = chordLibrary()[(size_t) i].frets;
        ctx.auditionChord (ctx.chord);
        if (ctx.song().findStrum (ctx.selectedStrum))
        {
            const int id = ctx.selectedStrum;
            const auto frets = ctx.chord;
            const auto name = ctx.chordName();
            ctx.edit ([&] (Song& s) { if (auto* st = s.findStrum (id)) { st->frets = frets; st->name = name; } });
        }
        ctx.changed();
    };

    addAndMakeVisible (downButton);
    addAndMakeVisible (upButton);
    addAndMakeVisible (chuckButton);
    downButton.setTooltip ("Add a down-strum of the current chord at the cursor");
    upButton.setTooltip ("Add an up-strum at the cursor");
    chuckButton.setTooltip ("Add a muted percussive 'chuck' at the cursor");
    downButton.onClick  = [this] { ctx.addStrumAtCursor (true, false); };
    upButton.onClick    = [this] { ctx.addStrumAtCursor (false, false); };
    chuckButton.onClick = [this] { ctx.addStrumAtCursor (true, true); };

    addAndMakeVisible (patternBox);
    for (int i = 0; i < (int) strumPatterns().size(); ++i) patternBox.addItem (strumPatterns()[(size_t) i].name, i + 1);
    patternBox.setTooltip ("Strum pattern (D = down, U = up, X = chuck, - = rest), one bar of 8ths");
    patternBox.onChange = [this] { ctx.patternIndex = patternBox.getSelectedId() - 1; };

    addAndMakeVisible (fillButton);
    fillButton.setTooltip ("Fill the bar at the cursor with this pattern, using the current chord");
    fillButton.onClick = [this] { ctx.fillBarWithPattern(); };

    addAndMakeVisible (palmButton);
    palmButton.setClickingTogglesState (true);
    palmButton.setTooltip ("Palm-mute new strums (or toggle it on the selected strum)");
    palmButton.onClick = [this]
    {
        ctx.strumPalmMute = palmButton.getToggleState();
        if (ctx.song().findStrum (ctx.selectedStrum))
        {
            const int id = ctx.selectedStrum;
            const bool pm = ctx.strumPalmMute;
            ctx.edit ([&] (Song& s) { if (auto* st = s.findStrum (id)) st->palmMute = pm; });
        }
    };

    addAndMakeVisible (spreadSlider);
    spreadSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    spreadSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    spreadSlider.setRange (4.0, 60.0, 1.0);
    spreadSlider.setTooltip ("Strum speed: how far apart the strings are hit (left = fast, right = slow)");
    spreadSlider.onValueChange = [this] { ctx.strumSpreadMs = (float) spreadSlider.getValue(); };
    spreadSlider.onDragEnd = [this]
    {
        if (ctx.song().findStrum (ctx.selectedStrum))
        {
            const int id = ctx.selectedStrum;
            const float v = ctx.strumSpreadMs;
            ctx.edit ([&] (Song& s) { if (auto* st = s.findStrum (id)) st->spreadMs = v; });
        }
    };

    addAndMakeVisible (deleteButton);
    deleteButton.setTooltip ("Delete the selected note or strum (Delete key)");
    deleteButton.onClick = [this] { ctx.deleteSelection(); };

    ctx.addChangeListener (this);
    refresh();
}

ToolPanel::~ToolPanel() { ctx.removeChangeListener (this); }

void ToolPanel::toggleTechnique (int which)
{
    if (ctx.song().findNote (ctx.selectedNote) == nullptr) return;
    ctx.modifySelectedNote ([which] (Note& n)
    {
        auto setBend = [&n] (BendType t, float amt)
        {
            const bool same = n.bendType == t && std::abs (n.bendAmount - amt) < 0.01f;
            n.bendType = same ? BendType::None : t;
            n.bendAmount = amt;
        };
        auto setSlide = [&n] (int d)
        {
            const int target = juce::jlimit (0, kNumFrets, n.fret + d);
            n.slideTo = (n.slideTo == target) ? -1 : target;
        };
        switch (which)
        {
            case HalfBend:     setBend (BendType::Bend, 0.5f); break;
            case FullBend:     setBend (BendType::Bend, 2.0f); break;
            case BendHalfStep: setBend (BendType::Bend, 1.0f); break;
            case BendRelease:  setBend (BendType::BendRelease, n.bendAmount > 0.4f ? n.bendAmount : 2.0f); break;
            case PreBend:      setBend (BendType::PreBendRelease, n.bendAmount > 0.4f ? n.bendAmount : 2.0f); break;
            case Vibrato:      n.vibrato = n.vibrato > 0.0f ? 0.0f : 0.6f; break;
            case SlideUp:      setSlide (2); break;
            case SlideDown:    setSlide (-2); break;
            case Legato:       n.legato = ! n.legato; break;
            case PalmMute:     n.palmMute = ! n.palmMute; break;
            case Harmonic:     n.harmonic = ! n.harmonic; break;
            case Dead:         n.dead = ! n.dead; break;
            default: break;
        }
    });
}

void ToolPanel::refresh()
{
    const bool solo = ctx.mode == EditorContext::Mode::Solo;
    for (auto* b : techniqueButtons) b->setVisible (solo);
    lengthBox.setVisible (solo);
    lengthLabel.setVisible (solo);
    for (juce::Component* c : { (juce::Component*) &chordBox, (juce::Component*) &patternBox, (juce::Component*) &downButton,
                                (juce::Component*) &upButton, (juce::Component*) &chuckButton, (juce::Component*) &fillButton,
                                (juce::Component*) &palmButton, (juce::Component*) &spreadSlider, (juce::Component*) &spreadLabel })
        c->setVisible (! solo);

    for (int i = 0; i < (int) std::size (lengths); ++i)
    {
        if (std::abs (lengths[i].beats - ctx.grid) < 1.0e-6) gridBox.setSelectedId (i + 1, juce::dontSendNotification);
        if (std::abs (lengths[i].beats - ctx.noteLength) < 1.0e-6) lengthBox.setSelectedId (i + 1, juce::dontSendNotification);
    }

    const auto* n = ctx.song().findNote (ctx.selectedNote);
    if (n != nullptr)
        for (int i = 0; i < (int) std::size (lengths); ++i)
            if (std::abs (lengths[i].beats - n->length) < 1.0e-6) lengthBox.setSelectedId (i + 1, juce::dontSendNotification);

    for (int i = 0; i < NumTech; ++i)
    {
        bool on = false;
        if (n != nullptr)
        {
            switch (i)
            {
                case HalfBend:     on = n->bendType == BendType::Bend && std::abs (n->bendAmount - 0.5f) < 0.01f; break;
                case FullBend:     on = n->bendType == BendType::Bend && std::abs (n->bendAmount - 2.0f) < 0.01f; break;
                case BendHalfStep: on = n->bendType == BendType::Bend && std::abs (n->bendAmount - 1.0f) < 0.01f; break;
                case BendRelease:  on = n->bendType == BendType::BendRelease; break;
                case PreBend:      on = n->bendType == BendType::PreBend || n->bendType == BendType::PreBendRelease; break;
                case Vibrato:      on = n->vibrato > 0.0f; break;
                case SlideUp:      on = n->slideTo > n->fret; break;
                case SlideDown:    on = n->slideTo >= 0 && n->slideTo < n->fret; break;
                case Legato:       on = n->legato; break;
                case PalmMute:     on = n->palmMute; break;
                case Harmonic:     on = n->harmonic; break;
                case Dead:         on = n->dead; break;
                default: break;
            }
        }
        techniqueButtons[i]->setToggleState (on, juce::dontSendNotification);
        techniqueButtons[i]->setEnabled (n != nullptr);
    }

    // strum side: show which library chord matches the current shape
    int chordId = 0;
    for (int i = 0; i < (int) chordLibrary().size(); ++i)
        if (chordLibrary()[(size_t) i].frets == ctx.chord) chordId = i + 1;
    chordBox.setSelectedId (chordId, juce::dontSendNotification);
    patternBox.setSelectedId (ctx.patternIndex + 1, juce::dontSendNotification);
    spreadSlider.setValue (ctx.strumSpreadMs, juce::dontSendNotification);
    if (const auto* st = ctx.song().findStrum (ctx.selectedStrum))
    {
        palmButton.setToggleState (st->palmMute, juce::dontSendNotification);
        spreadSlider.setValue (st->spreadMs, juce::dontSendNotification);
    }
    else palmButton.setToggleState (ctx.strumPalmMute, juce::dontSendNotification);

    deleteButton.setEnabled (n != nullptr || ctx.song().findStrum (ctx.selectedStrum) != nullptr);

    // a line of help, or details of what's selected
    if (solo)
    {
        if (n != nullptr)
            info = "String " + juce::String (kNumStrings - n->string) + "  |  fret " + juce::String (n->fret) + "  |  "
                 + noteName (ctx.song().midiNoteFor (n->string, n->fret), true) + "  |  beat "
                 + juce::String (n->start + 1.0, 2) + "   -   right-click a note for every technique";
        else
            info = "Click the fretboard to place a note at the cursor.  Drag across a string = bend, along it = slide, wiggle = vibrato.  Shift+click = double-stop.";
    }
    else
    {
        info = "Click frets to build a chord (click left of the nut for open / muted, drag down a fret for a barre).  "
               "Then add strums at the cursor or fill a bar with a pattern.";
    }

    resized();
    repaint();
}

void ToolPanel::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    g.setColour (theme::outline);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.5f));
    g.drawText (info, getLocalBounds().reduced (12, 0).removeFromBottom (20), juce::Justification::centredLeft, true);
}

void ToolPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromBottom (18);
    auto row = r;

    deleteButton.setBounds (row.removeFromRight (64));
    row.removeFromRight (10);
    gridBox.setBounds (row.removeFromRight (86));
    gridLabel.setBounds (row.removeFromRight (40));
    row.removeFromRight (6);

    if (ctx.mode == EditorContext::Mode::Solo)
    {
        lengthBox.setBounds (row.removeFromRight (86));
        lengthLabel.setBounds (row.removeFromRight (48));
        row.removeFromRight (8);
        const int n = techniqueButtons.size();
        const int w = juce::jmax (40, (row.getWidth() - (n - 1) * 4) / n);
        for (auto* b : techniqueButtons)
        {
            b->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (4);
        }
    }
    else
    {
        chordBox.setBounds (row.removeFromLeft (90));
        row.removeFromLeft (10);
        downButton.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (4);
        upButton.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (4);
        chuckButton.setBounds (row.removeFromLeft (64));
        row.removeFromLeft (14);
        patternBox.setBounds (row.removeFromLeft (170));
        row.removeFromLeft (4);
        fillButton.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (14);
        palmButton.setBounds (row.removeFromLeft (54));
        row.removeFromLeft (8);
        spreadLabel.setBounds (row.removeFromLeft (46));
        spreadSlider.setBounds (row.removeFromLeft (juce::jmin (160, juce::jmax (60, row.getWidth()))));
    }
}
} // namespace fp
