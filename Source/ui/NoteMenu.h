#pragma once

#include "EditorContext.h"

namespace fp
{
/** Right-click menu with every technique for one note. Used by the tab and the fretboard. */
inline void showNoteMenu (EditorContext& ctx, int noteId, juce::Component* target)
{
    const auto* n = ctx.song().findNote (noteId);
    if (n == nullptr) return;
    ctx.selectNote (noteId);

    juce::PopupMenu bend;
    auto isBend = [n] (BendType t, float a) { return n->bendType == t && std::abs (n->bendAmount - a) < 0.01f; };
    bend.addItem (10, "1/4 (blues curl)", true, isBend (BendType::Bend, 0.5f));
    bend.addItem (11, "1/2 step",          true, isBend (BendType::Bend, 1.0f));
    bend.addItem (12, "Full step",         true, isBend (BendType::Bend, 2.0f));
    bend.addItem (13, "1 1/2 steps",       true, isBend (BendType::Bend, 3.0f));
    bend.addSeparator();
    bend.addItem (14, "Bend + release (full)", true, n->bendType == BendType::BendRelease);
    bend.addItem (15, "Pre-bend (full)",       true, n->bendType == BendType::PreBend);
    bend.addItem (16, "Pre-bend + release",    true, n->bendType == BendType::PreBendRelease);
    bend.addSeparator();
    bend.addItem (17, "No bend", true, n->bendType == BendType::None);

    juce::PopupMenu vib;
    vib.addItem (20, "None",   true, n->vibrato <= 0.0f);
    vib.addItem (21, "Light",  true, n->vibrato > 0.0f && n->vibrato < 0.5f);
    vib.addItem (22, "Wide",   true, n->vibrato >= 0.5f);

    juce::PopupMenu slide;
    slide.addItem (30, "None", true, n->slideTo < 0);
    for (int d : { -5, -3, -2, 2, 3, 5 })
    {
        const int target = n->fret + d;
        if (target < 0 || target > kNumFrets) continue;
        slide.addItem (40 + d + 10, (d > 0 ? "Up to fret " : "Down to fret ") + juce::String (target), true, n->slideTo == target);
    }

    juce::PopupMenu m;
    m.addSectionHeader ("Note: fret " + juce::String (n->fret));
    m.addSubMenu ("Bend", bend);
    m.addSubMenu ("Vibrato", vib);
    m.addSubMenu ("Slide", slide);
    m.addItem (60, "Hammer-on / pull-off", true, n->legato);
    m.addItem (61, "Palm mute", true, n->palmMute);
    m.addItem (62, "Harmonic", true, n->harmonic);
    m.addItem (63, "Dead note (x)", true, n->dead);
    m.addSeparator();
    m.addItem (70, "Delete note");

    const int fret = n->fret;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withMousePosition(),
                     [&ctx, noteId, fret] (int r)
    {
        if (r == 0) return;
        if (r == 70) { ctx.selectNote (noteId); ctx.deleteSelection(); return; }
        ctx.selectNote (noteId);
        ctx.modifySelectedNote ([r, fret] (Note& x)
        {
            switch (r)
            {
                case 10: x.bendType = BendType::Bend; x.bendAmount = 0.5f; break;
                case 11: x.bendType = BendType::Bend; x.bendAmount = 1.0f; break;
                case 12: x.bendType = BendType::Bend; x.bendAmount = 2.0f; break;
                case 13: x.bendType = BendType::Bend; x.bendAmount = 3.0f; break;
                case 14: x.bendType = BendType::BendRelease; x.bendAmount = 2.0f; break;
                case 15: x.bendType = BendType::PreBend; x.bendAmount = 2.0f; break;
                case 16: x.bendType = BendType::PreBendRelease; x.bendAmount = 2.0f; break;
                case 17: x.bendType = BendType::None; break;
                case 20: x.vibrato = 0.0f; break;
                case 21: x.vibrato = 0.35f; break;
                case 22: x.vibrato = 0.8f; break;
                case 30: x.slideTo = -1; break;
                case 60: x.legato = ! x.legato; break;
                case 61: x.palmMute = ! x.palmMute; break;
                case 62: x.harmonic = ! x.harmonic; break;
                case 63: x.dead = ! x.dead; break;
                default:
                    if (r >= 35 && r <= 55) x.slideTo = juce::jlimit (0, kNumFrets, fret + (r - 50));
                    break;
            }
        });
    });
}
} // namespace fp
