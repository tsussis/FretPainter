#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>

namespace fp
{
/**
    One physically-modelled guitar string (an extended Karplus-Strong model).

    A short burst of shaped noise (the "pick") is fed into a delay line whose
    length sets the pitch. Each time the wave travels around the loop it passes
    through a gentle low-pass filter (strings lose their highs first) and a gain
    that sets how long the note rings. Changing the delay length while the
    string rings bends the pitch smoothly, which is what makes bends, slides and
    vibrato sound natural instead of "re-triggered".
*/
class StringVoice
{
public:
    struct Pluck
    {
        float frequency    = 110.0f;
        float velocity     = 0.8f;
        float brightness   = 0.6f;  // 0 = dark/thumb, 1 = bright/pick
        float pickPosition = 0.16f; // fraction of string length from the bridge
        float t60          = 4.0f;  // seconds to decay by 60 dB
        float damping      = 0.25f; // loop low-pass coefficient, higher = darker
        float amount       = 1.0f;  // excitation scale (hammer-ons use a little)
        bool  keepRinging  = false; // legato: don't choke the existing vibration
    };

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        int size = 1;
        while (size < (int) (sampleRate / 20.0) + 8) size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        excitation.assign ((size_t) size, 0.0f);
        mask = size - 1;
        glideCoeff = 1.0f - std::exp (-1.0f / (0.0025f * sr));
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0; lp = 0; dcIn = dcOut = 0; level = 0;
        excPos = excLen = 0;
    }

    void pluck (const Pluck& p, juce::Random& rng)
    {
        const float period = sr / juce::jmax (20.0f, p.frequency);
        const int len = juce::jlimit (8, (int) buffer.size() / 2, (int) period);

        if (! p.keepRinging)
            for (auto& s : buffer) s *= 0.2f;   // the pick stops the old vibration

        // 1. coloured noise: brighter for harder / brighter picking
        const float b = juce::jlimit (0.02f, 1.0f, p.brightness * (0.45f + 0.55f * p.velocity));
        const float coeff = juce::jlimit (0.0f, 0.97f, 1.0f - b);
        float state = 0.0f, peak = 1.0e-6f;
        for (int i = 0; i < len; ++i)
        {
            float n = rng.nextFloat() * 2.0f - 1.0f;
            state = n + coeff * (state - n);
            excitation[(size_t) i] = state;
        }
        // 2. pick-position comb: plucking near the bridge sounds thinner
        const int pickDelay = juce::jlimit (1, len - 1, (int) (p.pickPosition * (float) len));
        for (int i = len - 1; i >= pickDelay; --i)
            excitation[(size_t) i] -= 0.9f * excitation[(size_t) (i - pickDelay)];
        // 3. short fades so the burst has no clicks
        for (int i = 0; i < len; ++i)
        {
            float w = 1.0f;
            if (i < 6) w = (float) i / 6.0f;
            if (i > len * 8 / 10) w = (float) (len - i) / (float) (len - len * 8 / 10);
            excitation[(size_t) i] *= w;
            peak = juce::jmax (peak, std::abs (excitation[(size_t) i]));
        }
        const float gain = 0.55f * p.amount * (0.25f + 0.75f * p.velocity) / peak;
        for (int i = 0; i < len; ++i) excitation[(size_t) i] *= gain;

        excLen = len; excPos = 0;
        targetFreq = p.frequency;
        if (! p.keepRinging) currentFreq = p.frequency;
        t60 = targetT60 = p.t60;
        damp = targetDamp = p.damping;
        updateCoefficients();
    }

    void setFrequency (float hz) noexcept          { targetFreq = juce::jlimit (20.0f, sr * 0.2f, hz); }
    void setDecay (float t60Seconds, float dampCoeff) noexcept { targetT60 = t60Seconds; targetDamp = dampCoeff; }
    void setPickup (float position, float depth) noexcept      { pickupPos = position; pickupDepth = depth; }
    float getLevel() const noexcept { return level; }

    float process() noexcept
    {
        if (--coeffCountdown <= 0)
        {
            coeffCountdown = 16;
            t60  += (targetT60 - t60) * 0.25f;
            damp += (targetDamp - damp) * 0.25f;
            updateCoefficients();
        }

        currentFreq += (targetFreq - currentFreq) * glideCoeff;
        const float period = sr / currentFreq;
        const float d = juce::jlimit (3.0f, (float) (mask - 4), period - filterDelay);

        const float y = read (d);
        lp = y + damp * (lp - y);
        float w = lp * loopGain;
        if (excPos < excLen) w += excitation[(size_t) excPos++];
        if (std::abs (w) < 1.0e-15f) w = 0.0f;

        buffer[(size_t) writePos] = w;
        writePos = (writePos + 1) & mask;

        // the pickup "hears" the string at one spot, which notches some harmonics
        const float out = w - pickupDepth * read (juce::jmax (2.0f, period * pickupPos));

        dcOut = out - dcIn + 0.995f * dcOut;
        dcIn = out;
        level += (std::abs (dcOut) - level) * 0.0015f;
        return dcOut;
    }

private:
    float read (float delay) const noexcept
    {
        const float pos = (float) writePos - delay;
        const float fl = std::floor (pos);
        const float t = pos - fl;
        const int i = (int) fl;
        const float xm1 = buffer[(size_t) ((i - 1) & mask)];
        const float x0  = buffer[(size_t) (i & mask)];
        const float x1  = buffer[(size_t) ((i + 1) & mask)];
        const float x2  = buffer[(size_t) ((i + 2) & mask)];
        // 4-point Hermite interpolation: smooth when the pitch is moving
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    void updateCoefficients() noexcept
    {
        const float f = juce::jmax (20.0f, targetFreq);
        const float w = juce::MathConstants<float>::twoPi * f / sr;
        const float a = damp;
        // phase delay of the loop filter, subtracted so the string stays in tune
        filterDelay = std::atan2 (a * std::sin (w), 1.0f - a * std::cos (w)) / w;
        const float mag = (1.0f - a) / std::sqrt (1.0f - 2.0f * a * std::cos (w) + a * a);
        const float g = std::pow (10.0f, -3.0f / (juce::jmax (0.01f, t60) * f));
        loopGain = juce::jmin (0.99995f, g / juce::jmax (0.05f, mag));
    }

    std::vector<float> buffer, excitation;
    int mask = 0, writePos = 0, excPos = 0, excLen = 0, coeffCountdown = 0;
    float sr = 44100.0f, glideCoeff = 0.01f;
    float currentFreq = 110.0f, targetFreq = 110.0f;
    float t60 = 4.0f, targetT60 = 4.0f, damp = 0.25f, targetDamp = 0.25f;
    float loopGain = 0.99f, filterDelay = 0.3f, lp = 0.0f;
    float pickupPos = 0.1f, pickupDepth = 0.8f;
    float dcIn = 0.0f, dcOut = 0.0f, level = 0.0f;
};
} // namespace fp
