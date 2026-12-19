#pragma once

#include <juce_dsp/juce_dsp.h>

namespace fp
{
struct AmpParams
{
    float gain = 3, bass = 5, mids = 6, treble = 6, echo = 2, reverb = 2;   // knobs 0..10
    float masterDb = -6;
    double bpm = 120;
};

/** Takes mono guitar in channel 0 and produces the stereo amp/effects output. */
class AmpSim
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, int numSamples, const AmpParams& p);

private:
    void updateFilters (const AmpParams& p);

    using Filter = juce::dsp::IIR::Filter<float>;
    using Coeffs = juce::dsp::IIR::Coefficients<float>;

    double sr = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    Filter inputHighPass, lowShelf, midPeak, highShelf, cabLow, cabResonance, cabHigh1, cabHigh2;
    AmpParams cached { -1, -1, -1, -1, -1, -1, 0, 0 };

    juce::AudioBuffer<float> echoBuffer;
    int echoWrite = 0;
    juce::Reverb reverb;
    juce::SmoothedValue<float> drive, makeup, master, echoMix;
};
} // namespace fp
