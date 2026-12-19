#include "Song.h"
#include <algorithm>

namespace fp
{
namespace
{
template <typename Vec>
auto* findById (Vec& v, int id) noexcept
{
    auto it = std::find_if (v.begin(), v.end(), [id] (const auto& x) { return x.id == id; });
    return it != v.end() ? &*it : nullptr;
}

juce::String fretsToString (const FretArray& f)
{
    juce::StringArray parts;
    for (auto x : f) parts.add (juce::String (x));
    return parts.joinIntoString (",");
}

FretArray fretsFromString (const juce::String& s, FretArray fallback)
{
    auto parts = juce::StringArray::fromTokens (s, ",", "");
    if (parts.size() != kNumStrings) return fallback;
    FretArray f {};
    for (int i = 0; i < kNumStrings; ++i) f[(size_t) i] = parts[i].getIntValue();
    return f;
}
} // namespace

Note*        Song::findNote  (int id) noexcept       { return findById (notes, id); }
const Note*  Song::findNote  (int id) const noexcept { return findById (notes, id); }
Strum*       Song::findStrum (int id) noexcept       { return findById (strums, id); }
const Strum* Song::findStrum (int id) const noexcept { return findById (strums, id); }

void Song::removeNote (int id)
{
    notes.erase (std::remove_if (notes.begin(), notes.end(), [id] (auto& n) { return n.id == id; }), notes.end());
}

void Song::removeStrum (int id)
{
    strums.erase (std::remove_if (strums.begin(), strums.end(), [id] (auto& s) { return s.id == id; }), strums.end());
}

void Song::sort()
{
    std::stable_sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    std::stable_sort (strums.begin(), strums.end(), [] (auto& a, auto& b) { return a.start < b.start; });
}

juce::ValueTree Song::toValueTree() const
{
    juce::ValueTree root ("Song");
    root.setProperty ("length", lengthBeats, nullptr);
    root.setProperty ("tuning", fretsToString (tuning), nullptr);
    root.setProperty ("nextId", nextId, nullptr);

    for (auto& n : notes)
    {
        juce::ValueTree v ("Note");
        v.setProperty ("id", n.id, nullptr);
        v.setProperty ("s", n.string, nullptr);
        v.setProperty ("f", n.fret, nullptr);
        v.setProperty ("t", n.start, nullptr);
        v.setProperty ("len", n.length, nullptr);
        v.setProperty ("vel", n.velocity, nullptr);
        v.setProperty ("bend", (int) n.bendType, nullptr);
        v.setProperty ("bendAmt", n.bendAmount, nullptr);
        v.setProperty ("vib", n.vibrato, nullptr);
        v.setProperty ("slide", n.slideTo, nullptr);
        v.setProperty ("legato", n.legato, nullptr);
        v.setProperty ("pm", n.palmMute, nullptr);
        v.setProperty ("harm", n.harmonic, nullptr);
        v.setProperty ("dead", n.dead, nullptr);
        root.appendChild (v, nullptr);
    }

    for (auto& s : strums)
    {
        juce::ValueTree v ("Strum");
        v.setProperty ("id", s.id, nullptr);
        v.setProperty ("t", s.start, nullptr);
        v.setProperty ("len", s.length, nullptr);
        v.setProperty ("frets", fretsToString (s.frets), nullptr);
        v.setProperty ("down", s.down, nullptr);
        v.setProperty ("spread", s.spreadMs, nullptr);
        v.setProperty ("vel", s.velocity, nullptr);
        v.setProperty ("pm", s.palmMute, nullptr);
        v.setProperty ("chuck", s.chuck, nullptr);
        v.setProperty ("name", s.name, nullptr);
        root.appendChild (v, nullptr);
    }
    return root;
}

Song Song::fromValueTree (const juce::ValueTree& root)
{
    Song song;
    if (! root.hasType ("Song")) return song;

    song.lengthBeats = juce::jlimit (1.0, 256.0, (double) root.getProperty ("length", 16.0));
    song.tuning      = fretsFromString (root.getProperty ("tuning").toString(), song.tuning);
    song.nextId      = root.getProperty ("nextId", 1);

    for (auto v : root)
    {
        if (v.hasType ("Note"))
        {
            Note n;
            n.id         = v.getProperty ("id", 0);
            n.string     = juce::jlimit (0, kNumStrings - 1, (int) v.getProperty ("s", 0));
            n.fret       = juce::jlimit (0, kNumFrets, (int) v.getProperty ("f", 0));
            n.start      = v.getProperty ("t", 0.0);
            n.length     = juce::jmax (1.0 / 32.0, (double) v.getProperty ("len", 0.5));
            n.velocity   = v.getProperty ("vel", 0.8f);
            n.bendType   = (BendType) juce::jlimit (0, 4, (int) v.getProperty ("bend", 0));
            n.bendAmount = v.getProperty ("bendAmt", 2.0f);
            n.vibrato    = v.getProperty ("vib", 0.0f);
            n.slideTo    = v.getProperty ("slide", -1);
            n.legato     = v.getProperty ("legato", false);
            n.palmMute   = v.getProperty ("pm", false);
            n.harmonic   = v.getProperty ("harm", false);
            n.dead       = v.getProperty ("dead", false);
            song.notes.push_back (n);
            song.nextId = juce::jmax (song.nextId, n.id + 1);
        }
        else if (v.hasType ("Strum"))
        {
            Strum s;
            s.id       = v.getProperty ("id", 0);
            s.start    = v.getProperty ("t", 0.0);
            s.length   = juce::jmax (1.0 / 32.0, (double) v.getProperty ("len", 1.0));
            s.frets    = fretsFromString (v.getProperty ("frets").toString(), s.frets);
            s.down     = v.getProperty ("down", true);
            s.spreadMs = v.getProperty ("spread", 22.0f);
            s.velocity = v.getProperty ("vel", 0.8f);
            s.palmMute = v.getProperty ("pm", false);
            s.chuck    = v.getProperty ("chuck", false);
            s.name     = v.getProperty ("name").toString();
            song.strums.push_back (s);
            song.nextId = juce::jmax (song.nextId, s.id + 1);
        }
    }
    song.sort();
    return song;
}
} // namespace fp
