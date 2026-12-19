#include "AmpSim.h"

namespace fp
{
void AmpSim::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
    oversampling->initProcessing ((size_t) maxBlockSize);

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlockSize, 1 };
    for (auto* f : { &inputHighPass, &lowShelf, &midPeak, &highShelf, &cabLow, &cabResonance, &cabHigh1, &cabHigh2 })
        f->prepare (spec);

    echoBuffer.setSize (2, (int) (sampleRate * 2.0) + 1);
    reverb.setSampleRate (sampleRate);

    for (auto* s : { &drive, &makeup, &master, &echoMix })
        s->reset (sampleRate, 0.05);

    cached = { -1, -1, -1, -1, -1, -1, 0, 0 };
    reset();
}

void AmpSim::reset()
{
    if (oversampling) oversampling->reset();
    for (auto* f : { &inputHighPass, &lowShelf, &midPeak, &highShelf, &cabLow, &cabResonance, &cabHigh1, &cabHigh2 })
        f->reset();
    echoBuffer.clear();
    echoWrite = 0;
    reverb.reset();
}

void AmpSim::updateFilters (const AmpParams& p)
{
    if (p.gain == cached.gain && p.bass == cached.bass && p.mids == cached.mids && p.treble == cached.treble)
        return;
    cached = p;

    auto db = [] (float knob) { return juce::Decibels::decibelsToGain ((knob - 5.0f) * 2.6f); };
    const float g = p.gain / 10.0f;

    *inputHighPass.coefficients = *Coeffs::makeHighPass (sr, 70.0 + 90.0 * g);
    *lowShelf.coefficients      = *Coeffs::makeLowShelf (sr, 110.0, 0.7, db (p.bass));
    *midPeak.coefficients       = *Coeffs::makePeakFilter (sr, 750.0, 0.8, db (p.mids));
    *highShelf.coefficients     = *Coeffs::makeHighShelf (sr, 3200.0, 0.7, db (p.treble));
    // a speaker cabinet: no deep lows, a resonance bump, highs rolled off (more so when driven)
    *cabLow.coefficients        = *Coeffs::makeHighPass (sr, 75.0, 0.7);
    *cabResonance.coefficients  = *Coeffs::makePeakFilter (sr, 2200.0, 1.2, juce::Decibels::decibelsToGain (2.5f));
    const double cut = juce::jmap ((double) g, 9500.0, 5200.0);
    *cabHigh1.coefficients      = *Coeffs::makeLowPass (sr, cut, 0.7);
    *cabHigh2.coefficients      = *Coeffs::makeLowPass (sr, cut * 1.25, 0.6);
}

void AmpSim::process (juce::AudioBuffer<float>& buffer, int numSamples, const AmpParams& p)
{
    updateFilters (p);

    const float g = p.gain / 10.0f;
    drive.setTargetValue (juce::Decibels::decibelsToGain (g * 42.0f));
    makeup.setTargetValue (juce::Decibels::decibelsToGain (-g * 30.0f));
    master.setTargetValue (juce::Decibels::decibelsToGain (p.masterDb));
    echoMix.setTargetValue (p.echo / 10.0f * 0.45f);

    float* mono = buffer.getWritePointer (0);
    juce::dsp::AudioBlock<float> block (&mono, 1, (size_t) numSamples);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    inputHighPass.process (ctx);

    // drive stage, oversampled so heavy distortion doesn't alias
    {
        auto up = oversampling->processSamplesUp (block);
        float* x = up.getChannelPointer (0);
        const int n = (int) up.getNumSamples();
        constexpr float bias = 0.12f;
        const float biasOut = std::tanh (bias);
        for (int i = 0; i < n; ++i)
        {
            const float d = (i & 1) == 0 ? drive.getNextValue() : drive.getCurrentValue();
            const float m = (i & 1) == 0 ? makeup.getNextValue() : makeup.getCurrentValue();
            // asymmetric soft clipping, like a tube stage
            x[i] = (std::tanh (x[i] * d + bias) - biasOut) * m;
        }
        oversampling->processSamplesDown (block);
    }

    for (auto* f : { &lowShelf, &midPeak, &highShelf, &cabLow, &cabResonance, &cabHigh1, &cabHigh2 })
        f->process (ctx);

    // to stereo
    if (buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    // echo: dotted-eighth, synced to tempo, ping-ponging between left and right
    if (buffer.getNumChannels() > 1)
    {
        const int delaySamples = juce::jlimit (1, echoBuffer.getNumSamples() - 1,
                                               (int) (sr * 60.0 / juce::jmax (20.0, p.bpm) * 0.75));
        float* L = buffer.getWritePointer (0);
        float* R = buffer.getWritePointer (1);
        float* eL = echoBuffer.getWritePointer (0);
        float* eR = echoBuffer.getWritePointer (1);
        const int size = echoBuffer.getNumSamples();
        for (int i = 0; i < numSamples; ++i)
        {
            const int r = (echoWrite - delaySamples + size) % size;
            const float dl = eL[r], dr = eR[r];
            const float mix = echoMix.getNextValue();
            eL[echoWrite] = L[i] + dr * 0.38f;
            eR[echoWrite] = dl * 0.38f;
            L[i] += dl * mix;
            R[i] += dr * mix;
            echoWrite = (echoWrite + 1) % size;
        }

        juce::Reverb::Parameters rp;
        rp.roomSize = 0.62f;
        rp.damping  = 0.45f;
        rp.wetLevel = p.reverb / 10.0f * 0.45f;
        rp.dryLevel = 1.0f - p.reverb / 10.0f * 0.25f;
        rp.width    = 1.0f;
        reverb.setParameters (rp);
        reverb.processStereo (L, R, numSamples);
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        auto m = master;   // copy so each channel gets the same ramp
        for (int i = 0; i < numSamples; ++i)
            d[i] = juce::jlimit (-1.5f, 1.5f, d[i] * m.getNextValue());
    }
    master.skip (numSamples);
}
} // namespace fp
