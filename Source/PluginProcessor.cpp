#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace fp;

namespace
{
/** A short demo riff so the plugin makes sound the first time it's opened. */
Song makeDemoSong()
{
    Song s;
    s.lengthBeats = 16.0;
    auto add = [&] (int str, int fret, double t, double len, auto&& tweak)
    {
        Note n;
        n.id = s.nextId++;
        n.string = str; n.fret = fret; n.start = t; n.length = len;
        tweak (n);
        s.notes.push_back (n);
    };
    auto plain = [] (Note&) {};

    // A minor pentatonic phrase with a bend, vibrato, a slide and a hammer-on
    add (3, 5, 0.0, 0.5, plain);
    add (3, 7, 0.5, 0.5, [] (Note& n) { n.legato = true; });
    add (4, 5, 1.0, 0.5, plain);
    add (4, 8, 1.5, 1.5, [] (Note& n) { n.bendType = BendType::BendRelease; n.bendAmount = 2.0f; });
    add (5, 5, 3.0, 1.0, [] (Note& n) { n.vibrato = 0.6f; });
    add (4, 5, 4.0, 0.5, plain);
    add (3, 7, 4.5, 2.0, [] (Note& n) { n.bendType = BendType::Bend; n.bendAmount = 2.0f; n.vibrato = 0.5f; });
    add (3, 5, 6.5, 0.5, plain);
    add (2, 7, 7.0, 1.0, [] (Note& n) { n.slideTo = 9; });

    // then a strummed progression: Am - F - C - G
    struct Ch { const char* name; FretArray f; };
    const Ch chords[] { { "Am", { -1, 0, 2, 2, 1, 0 } }, { "F", { 1, 3, 3, 2, 1, 1 } },
                        { "C",  { -1, 3, 2, 0, 1, 0 } }, { "G", { 3, 2, 0, 0, 0, 3 } } };
    const char* pattern = "D-DU-UDU";
    for (int bar = 0; bar < 2; ++bar)
        for (int step = 0; step < 8; ++step)
        {
            if (pattern[step] == '-') continue;
            Strum st;
            st.id = s.nextId++;
            st.start = 8.0 + bar * 4.0 + step * 0.5;
            st.length = 0.5;
            const auto& c = chords[bar * 2 + (step >= 4 ? 1 : 0)];
            st.frets = c.f;
            st.name = c.name;
            st.down = pattern[step] == 'D';
            st.velocity = st.down ? 0.85f : 0.65f;
            s.strums.push_back (st);
        }
    s.sort();
    return s;
}
} // namespace

FretPainterProcessor::FretPainterProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Params", createLayout())
{
    pGain     = apvts.getRawParameterValue ("gain");
    pBass     = apvts.getRawParameterValue ("bass");
    pMids     = apvts.getRawParameterValue ("mids");
    pTreble   = apvts.getRawParameterValue ("treble");
    pEcho     = apvts.getRawParameterValue ("echo");
    pReverb   = apvts.getRawParameterValue ("reverb");
    pMaster   = apvts.getRawParameterValue ("master");
    pPickup   = apvts.getRawParameterValue ("pickup");
    pGuitar   = apvts.getRawParameterValue ("guitar");
    pSound    = apvts.getRawParameterValue ("sound");
    pTone     = apvts.getRawParameterValue ("tone");
    pHumanize = apvts.getRawParameterValue ("humanize");
    pSustain  = apvts.getRawParameterValue ("sustain");

    editSong = makeDemoSong();
    publishSong();
    startTimer (500);
}

FretPainterProcessor::~FretPainterProcessor() { stopTimer(); }

juce::AudioProcessorValueTreeState::ParameterLayout FretPainterProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto knob = [&] (const char* id, const char* name, float def)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 10.0f, 0.01f), def));
    };
    knob ("gain",   "Gain",   3.0f);
    knob ("bass",   "Bass",   5.0f);
    knob ("mids",   "Mids",   6.0f);
    knob ("treble", "Treble", 6.0f);
    knob ("echo",   "Echo",   1.5f);
    knob ("reverb", "Reverb", 2.5f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Master",
                                                  NormalisableRange<float> (-36.0f, 6.0f, 0.1f), -4.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    StringArray guitarNames;
    for (auto& m : fp::models::all()) guitarNames.add (m.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "guitar", 1 }, "Guitar", guitarNames, 0));
    // The meaning of each switch position depends on the guitar (5-way vs 3-way); 1 is always the bridge.
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "pickup", 2 }, "Pickup",
                                                   StringArray { "Position 1", "Position 2", "Position 3", "Position 4", "Position 5" }, 0));
    // Sampled = recorded notes re-voiced for the chosen guitar; Modelled = pure physical model
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "sound", 1 }, "Sound", StringArray { "Sampled", "Modelled" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Pick Tone", NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "humanize", 1 }, "Humanize", NormalisableRange<float> (0.0f, 1.0f), 0.3f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sustain", 1 }, "Sustain", NormalisableRange<float> (0.0f, 1.0f), 0.55f));
    return l;
}

bool FretPainterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void FretPainterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    amp.prepare (sampleRate, samplesPerBlock);
}

void FretPainterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // --- where are we in the song? The DAW's transport wins; otherwise our own play button.
    TransportState ts;
    ts.bpm = internalBpm.load();
    bool hostTempo = false, hostRunning = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) { ts.bpm = *bpm; hostTempo = true; }
            if (pos->getIsPlaying())
                if (auto ppq = pos->getPpqPosition())
                {
                    ts.playing = true;
                    ts.ppq = *ppq;
                    hostRunning = true;
                }
        }
    }
    if (! hostRunning && internalPlaying.load())
    {
        ts.playing = true;
        ts.ppq = internalPpq.load();
        internalPpq = ts.ppq + n * ts.bpm / 60.0 / getSampleRate();
    }
    hostPlaying = hostRunning;
    hostTempoKnown = hostTempo;
    currentBpm = ts.bpm;

    // --- grab the latest song without ever waiting on the editor
    {
        const juce::SpinLock::ScopedTryLockType lock (songLock);
        if (lock.isLocked() && audioSong != liveSong) audioSong = liveSong;
    }
    if (audioSong == nullptr) return;

    EngineParams ep;
    ep.tone     = pTone->load();
    ep.sustain  = pSustain->load();
    ep.humanize = pHumanize->load();
    ep.pickup   = (int) pPickup->load();
    ep.guitar   = (int) pGuitar->load();
    ep.sampled  = pSound->load() < 0.5f;

    engine.process (buffer.getWritePointer (0), n, *audioSong, ts, ep, midi, auditionQueue);

    AmpParams ap;
    ap.gain = pGain->load(); ap.bass = pBass->load(); ap.mids = pMids->load(); ap.treble = pTreble->load();
    ap.echo = pEcho->load(); ap.reverb = pReverb->load(); ap.masterDb = pMaster->load(); ap.bpm = ts.bpm;
    amp.process (buffer, n, ap);

    midi.clear();
}

// ---------------------------------------------------------------------------
void FretPainterProcessor::setSong (const Song& s)
{
    editSong = s;
    editSong.sort();
    publishSong();
}

void FretPainterProcessor::publishSong()
{
    auto next = std::make_shared<const Song> (editSong);
    const juce::SpinLock::ScopedLockType lock (songLock);
    if (liveSong) retired.push_back (liveSong);   // freed later on this thread, never on the audio thread
    liveSong = std::move (next);
}

void FretPainterProcessor::timerCallback()
{
    const juce::SpinLock::ScopedLockType lock (songLock);
    retired.erase (std::remove_if (retired.begin(), retired.end(), [] (auto& p) { return p.use_count() == 1; }),
                   retired.end());
}

void FretPainterProcessor::pushUndo()
{
    undoStack.push_back (editSong);
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

bool FretPainterProcessor::undo()
{
    if (undoStack.empty()) return false;
    redoStack.push_back (editSong);
    setSong (undoStack.back());
    undoStack.pop_back();
    return true;
}

bool FretPainterProcessor::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back (editSong);
    setSong (redoStack.back());
    redoStack.pop_back();
    return true;
}

void FretPainterProcessor::setInternalPlaying (bool shouldPlay, double fromBeat)
{
    if (shouldPlay) internalPpq = fromBeat;
    internalPlaying = shouldPlay;
}

// ---------------------------------------------------------------------------
void FretPainterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("FretPainter");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (editSong.toValueTree(), nullptr);
    root.appendChild (uiState.createCopy(), nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, dest);
}

void FretPainterProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("FretPainter")) return;

    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);

    auto song = root.getChildWithName ("Song");
    if (song.isValid()) setSong (Song::fromValueTree (song));

    auto ui = root.getChildWithName ("UI");
    if (ui.isValid()) uiState = ui.createCopy();

    undoStack.clear();
    redoStack.clear();
}

juce::AudioProcessorEditor* FretPainterProcessor::createEditor() { return new FretPainterEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FretPainterProcessor(); }
