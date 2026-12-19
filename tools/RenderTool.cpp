// A developer tool, not part of the plugin: renders the current pattern to a WAV
// file and takes screenshots of the editor, so changes can be checked without a DAW.
//   FretPainterRender out.wav [seconds]
//   FretPainterRender --screenshot out.png [solo|strum|playing]
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void setParam (FretPainterProcessor& proc, const char* id, float plainValue)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

static int gSound = 0;   // 0 = sampled, 1 = modelled (--model)

/** Offline renders must not start before the recorded notes are decoded. */
static void prepareSound (FretPainterProcessor& proc)
{
    setParam (proc, "sound", (float) gSound);
    juce::SharedResourcePointer<fp::SampleLibrary> lib;
    lib->waitUntilReady();
}

static int writeWav (const juce::File& file, const juce::AudioBuffer<float>& out, double sr)
{
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), sr, (unsigned) out.getNumChannels(), 24, {}, 0));
    if (w == nullptr) return 1;
    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    return 0;
}

/** Plays single MIDI notes through a nearly clean amp, for checking the guitar models. */
static int renderNotes (const juce::File& file, int guitar, int pickup, const juce::StringArray& notes)
{
    FretPainterProcessor proc;
    const double sr = 48000.0;
    const int block = 256;
    setParam (proc, "guitar", (float) guitar);
    setParam (proc, "pickup", (float) pickup);
    setParam (proc, "gain", 0.0f); setParam (proc, "echo", 0.0f); setParam (proc, "reverb", 0.0f);
    setParam (proc, "bass", 5.0f); setParam (proc, "mids", 5.0f); setParam (proc, "treble", 5.0f);
    setParam (proc, "humanize", 0.0f);
    prepareSound (proc);
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);

    const int perNote = (int) (2.5 * sr);
    const int total = perNote * notes.size();
    juce::AudioBuffer<float> out (1, total), buf (2, block);
    for (int pos = 0, idx = 0; pos < total; pos += block)
    {
        juce::MidiBuffer midi;
        if (pos % perNote < block && idx < notes.size())
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, notes[idx].getIntValue(), (juce::uint8) 100), 0);
            ++idx;
        }
        if ((pos + block) % perNote < block)
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        const int n = juce::jmin (block, total - pos);
        buf.setSize (2, n, false, false, true);
        proc.processBlock (buf, midi);
        out.copyFrom (0, pos, buf, 0, 0, n);
    }
    std::printf ("wrote %s  peak=%.3f\n", file.getFullPathName().toRawUTF8(), out.getMagnitude (0, total));
    return writeWav (file, out, sr);
}

static int renderWav (const juce::File& file, double seconds, int guitar = -1, int pickup = -1)
{
    FretPainterProcessor proc;
    if (guitar >= 0) setParam (proc, "guitar", (float) guitar);
    if (pickup >= 0) setParam (proc, "pickup", (float) pickup);
    prepareSound (proc);
    const double sr = 48000.0;
    const int block = 256;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    proc.setInternalPlaying (true, 0.0);

    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total), buf (2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool bad = false;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        buf.setSize (2, n, false, false, true);
        proc.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
        {
            out.copyFrom (ch, pos, buf, ch, 0, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v)) bad = true;
                peak = juce::jmax (peak, std::abs (v));
            }
        }
    }
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), sr, 2, 24, {}, 0));
    if (w == nullptr) return 1;
    w->writeFromAudioSampleBuffer (out, 0, total);
    std::printf ("wrote %s  peak=%.3f  finite=%s\n", file.getFullPathName().toRawUTF8(), peak, bad ? "NO" : "yes");
    return bad ? 2 : 0;
}

static int screenshot (const juce::File& file, const juce::String& what)
{
    juce::ScopedJuceInitialiser_GUI gui;
    FretPainterProcessor proc;
    proc.setPlayConfigDetails (0, 2, 48000.0, 256);
    proc.prepareToPlay (48000.0, 256);
    if (what == "strum") proc.uiState.setProperty ("mode", 1, nullptr);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (1240, 820);

    if (what == "playing")
    {
        // run audio for a moment so the fretboard shows notes ringing
        proc.setInternalPlaying (true, 3.5);
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        for (int i = 0; i < 48000 * 3 / 10 / 256; ++i) proc.processBlock (buf, midi);
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
    ed.reset();
    return 0;
}

static int selfTest()
{
    int failures = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; };

    // 1. saving and loading a project keeps the song and the knobs
    FretPainterProcessor a;
    auto song = a.getSong();
    song.notes[0].bendType = fp::BendType::PreBend;
    song.notes[0].vibrato = 0.7f;
    song.tuning = { 38, 45, 50, 55, 59, 64 };
    a.setSong (song);
    a.apvts.getParameter ("gain")->setValueNotifyingHost (0.9f);
    juce::MemoryBlock state;
    a.getStateInformation (state);

    FretPainterProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    const auto& s2 = b.getSong();
    check (s2.notes.size() == song.notes.size() && s2.strums.size() == song.strums.size(), "state: note/strum counts survive save+load");
    check (s2.notes[0].bendType == fp::BendType::PreBend && std::abs (s2.notes[0].vibrato - 0.7f) < 1e-4f, "state: techniques survive");
    check (s2.tuning[0] == 38, "state: tuning survives");
    check (std::abs (b.apvts.getParameter ("gain")->getValue() - 0.9f) < 0.01f, "state: knob values survive");

    // 2. live MIDI input plays (transport stopped)
    b.setPlayConfigDetails (0, 2, 48000.0, 512);
    b.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
    float peak = 0;
    for (int i = 0; i < 40; ++i)
    {
        b.processBlock (buf, midi);
        midi.clear();
        peak = juce::jmax (peak, buf.getMagnitude (0, 0, 512));
    }
    check (peak > 0.01f, "midi: a played key makes sound");

    // 3. undo / redo
    auto s3 = b.getSong();
    b.pushUndo();
    s3.notes.clear();
    b.setSong (s3);
    check (b.getSong().notes.empty(), "undo: edit applied");
    b.undo();
    check (! b.getSong().notes.empty(), "undo: edit undone");
    b.redo();
    check (b.getSong().notes.empty(), "undo: edit redone");

    std::printf ("%d failure(s)\n", failures);
    return failures;
}

int main (int argc, char** argv)
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    if (args.contains ("--model")) { gSound = 1; args.removeString ("--model"); }
    if (args.size() >= 1 && args[0] == "--selftest")
        return selfTest();
    if (args.size() >= 2 && args[0] == "--screenshot")
        return screenshot (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), args[2]);
    if (args.size() >= 4 && args[0] == "--notes")
        return renderNotes (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), args[2].getIntValue(), args[3].getIntValue(),
                            juce::StringArray (args.begin() + 4, args.size() - 4));
    if (args.size() >= 1)
        return renderWav (juce::File::getCurrentWorkingDirectory().getChildFile (args[0]), args.size() > 1 ? args[1].getDoubleValue() : 10.0,
                          args.size() > 2 ? args[2].getIntValue() : -1, args.size() > 3 ? args[3].getIntValue() : -1);
    std::puts ("usage: FretPainterRender [--model] out.wav [seconds [guitar pickup]] | --notes out.wav guitar pickup midiNote... | --screenshot out.png [solo|strum|playing]");
    return 1;
}
