#pragma once

#include "StringVoice.h"
#include "model/Song.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace fp
{
struct TransportState
{
    bool   playing = false;
    double ppq     = 0.0;    // position in beats
    double bpm     = 120.0;
};

struct EngineParams
{
    float tone     = 0.6f;   // pick brightness 0..1
    float sustain  = 0.6f;   // how long strings ring 0..1
    float humanize = 0.3f;   // timing / velocity looseness 0..1
    int   pickup   = 2;      // 0 neck, 1 middle, 2 bridge
};

/** Messages from the editor so you can hear notes while you draw them. */
struct AuditionMessage
{
    enum Type { Pluck, Chord, Bend, Release };
    Type      type   = Pluck;
    int       string = 0;
    int       fret   = 0;
    float     value  = 0.0f;
    FretArray frets  { -1, -1, -1, -1, -1, -1 };
};

class AuditionQueue
{
public:
    bool push (const AuditionMessage& m)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 == 0) return false;
        items[(size_t) (n1 > 0 ? s1 : s2)] = m;
        fifo.finishedWrite (1);
        return true;
    }
    bool pop (AuditionMessage& m)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (1, s1, n1, s2, n2);
        if (n1 + n2 == 0) return false;
        m = items[(size_t) (n1 > 0 ? s1 : s2)];
        fifo.finishedRead (1);
        return true;
    }
private:
    juce::AbstractFifo fifo { 128 };
    std::array<AuditionMessage, 128> items;
};

class GuitarEngine
{
public:
    void prepare (double sampleRate, int maxBlockSize);

    /** Renders mono guitar into `out` (which it overwrites). */
    void process (float* out, int numSamples, const Song& song, const TransportState& transport,
                  const EngineParams& params, const juce::MidiBuffer& midi, AuditionQueue& audition);

    // Read by the editor to animate the fretboard.
    std::array<std::atomic<int>,   kNumStrings> displayFret {};
    std::array<std::atomic<float>, kNumStrings> displayBend {};
    std::array<std::atomic<float>, kNumStrings> displayLevel {};
    std::atomic<double> playheadBeat { 0.0 };
    std::atomic<bool>   transportRunning { false };

private:
    enum class Source { Pattern, Live, Audition };

    struct PlayEvent
    {
        juce::int64 time = 0;
        int    string = 0, fret = 0;
        float  velocity = 0.8f;
        double durSamples = 0;       // <= 0 means "until released"
        BendType bendType = BendType::None;
        float  bendAmount = 0, vibrato = 0;
        int    slideTo = -1;
        bool   legato = false, palmMute = false, harmonic = false, dead = false;
        Source source = Source::Pattern;
        int    midiNote = -1;
    };

    struct StringState
    {
        StringVoice voice;
        bool   held = false;
        int    fret = 0;
        float  baseMidi = 40, harmonicMult = 1;
        double elapsed = 0, dur = 0;
        BendType bendType = BendType::None;
        float  bendAmount = 0, vibrato = 0, vibPhase = 0;
        int    slideTo = -1;
        Source source = Source::Pattern;
        int    midiNote = -1;
        float  auditionBend = 0, currentBend = 0;
        int    displayHold = 0;
    };

    void schedulePattern (const Song&, const TransportState&, const EngineParams&, int numSamples);
    void handleMidi (const juce::MidiBuffer&, const Song&);
    void handleAudition (AuditionQueue&, const Song&);
    void fire (const PlayEvent&, const Song&);
    void releaseString (StringState&);
    void releaseAll (bool patternOnly);
    void addEvent (const PlayEvent&);
    float pitchOffset (StringState&);

    double sr = 44100.0;
    std::array<StringState, kNumStrings> strings;
    std::vector<PlayEvent> pending;
    juce::int64 clock = 0;
    double lastPpqEnd = 0, samplesPerBeat = 22050;
    bool wasPlaying = false;
    float wheelBend = 0, modWheel = 0, handPosition = 5;
    EngineParams currentParams;
    juce::Random rng;
};
} // namespace fp
