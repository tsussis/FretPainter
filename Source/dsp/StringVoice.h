#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

namespace fp
{
/**
    One physically-modelled guitar string (an extended Karplus-Strong / digital
    waveguide model).

    A short burst of shaped noise (the "pick") is fed into a delay line whose
    length sets the pitch. Each time the wave travels around the loop it passes
    through:
      - a gentle low-pass filter (strings lose their highs first),
      - a chain of all-pass filters that make high overtones run slightly sharp,
        like a real steel string's stiffness does (inharmonicity),
      - a gain that sets how long the note rings.

    Real strings vibrate in two directions (towards the pickup and sideways) at
    very slightly different pitches and decay rates, which gives a note its
    "alive" shimmer and its fast-then-slow decay, so we run two loops.

    A hard pick also stretches the string for a moment, so notes start a touch
    sharp and settle ("tension modulation").

    The pickup doesn't hear the whole string: it senses it at the spot where each
    coil sits. Hearing the string at a point cancels the overtones that have a
    node there, which is most of the difference between a neck and bridge sound.
    That is modelled from each coil's distance to the bridge and the length of
    string that is currently vibrating (which changes as you fret).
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
        float glideCents   = 0.0f;  // starts this much sharp, settling over ~150 ms
        bool  keepRinging  = false; // legato: don't choke the existing vibration
    };

    /** Where the pickup coils sit, as a fraction of the full scale length measured from the bridge. */
    struct PickupTaps
    {
        static constexpr int maxTaps = 6;
        std::array<float, maxTaps> position {};   // d / scale
        std::array<float, maxTaps> weight {};
        int count = 0;
    };

    /** Properties of the string itself (set per guitar model and string). */
    struct Material
    {
        float inharmonicity = 0.0f;    // stiffness coefficient B (f_n = n f0 sqrt(1 + B n^2))
        float detune        = 0.0002f; // second polarization pitch offset (fraction, ~0.35 cent)
        float secondDecay   = 0.6f;    // second polarization t60 relative to the first
        float secondLevel   = 0.3f;    // how much of the second polarization the pickup hears
    };

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        int size = 1;
        while (size < (int) (sampleRate / 20.0) + 8) size <<= 1;
        for (auto& p : pol) p.buffer.assign ((size_t) size, 0.0f);
        excitation.assign ((size_t) size, 0.0f);
        mask = size - 1;
        glideCoeff = 1.0f - std::exp (-1.0f / (0.0025f * sr));
        tensionCoeff = std::exp (-1.0f / (0.15f * sr));
        reset();
    }

    void reset()
    {
        for (auto& p : pol) p.clear();
        writePos = 0; dcIn = dcOut = 0; level = 0;
        excPos = excLen = 0;
        noiseEnv = noiseLevel = 0; scrapeLevel = scrapeTarget = 0;
        bp1 = bp2 = sc1 = sc2 = 0;
        tensionCents = 0;
    }

    void setMaterial (const Material& m) noexcept { material = m; }

    void pluck (const Pluck& p, juce::Random& rng)
    {
        const float period = sr / juce::jmax (20.0f, p.frequency);
        const int len = juce::jlimit (8, (int) excitation.size() / 2, (int) period);

        if (! p.keepRinging)
            for (auto& pl : pol)
                for (auto& s : pl.buffer) s *= 0.2f;   // the pick stops the old vibration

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
        tensionCents = p.glideCents;
        t60 = targetT60 = p.t60;
        damp = targetDamp = p.damping;
        designDispersion (p.frequency);
        updateCoefficients();
    }

    /** A short burst of filtered noise added to the output (pick scrape, finger release, string slap). */
    void addNoise (float amount, float centreHz, float decaySeconds) noexcept
    {
        noiseLevel = juce::jmax (noiseLevel * noiseEnv, amount);
        noiseEnv = 1.0f;
        noiseDecay = std::exp (-1.0f / (juce::jmax (0.0005f, decaySeconds) * sr));
        setBandpass (centreHz, 1.2f, nb0, na1, na2);
    }

    /** Continuous scraping noise while a finger slides along a wound string. */
    void setScrape (float amount, float centreHz) noexcept
    {
        scrapeTarget = amount;
        if (amount > 0.0f) setBandpass (juce::jlimit (300.0f, 9000.0f, centreHz), 2.5f, sb0, sa1, sa2);
    }

    void setFrequency (float hz) noexcept          { targetFreq = juce::jlimit (20.0f, sr * 0.2f, hz); }
    void setDecay (float t60Seconds, float dampCoeff) noexcept { targetT60 = t60Seconds; targetDamp = dampCoeff; }
    void setPickup (const PickupTaps& t) noexcept  { taps = t; }
    /** Vibrating length / full scale length (1 = open string, 0.5 = 12th fret). */
    void setFrettedRatio (float r) noexcept        { frettedRatio = juce::jlimit (0.2f, 1.0f, r); }
    float getLevel() const noexcept { return level; }

    float process (juce::Random& rng) noexcept
    {
        if (--coeffCountdown <= 0)
        {
            coeffCountdown = 16;
            t60  += (targetT60 - t60) * 0.25f;
            damp += (targetDamp - damp) * 0.25f;
            updateCoefficients();
        }

        currentFreq += (targetFreq - currentFreq) * glideCoeff;
        tensionCents *= tensionCoeff;
        const float period = sr / (currentFreq * (1.0f + 0.000578f * tensionCents));

        const float exc = excPos < excLen ? excitation[(size_t) excPos++] : 0.0f;

        // --- the two polarizations
        float pickupOut = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            auto& p = pol[(size_t) k];
            const float per = k == 0 ? period : period * (1.0f + material.detune);
            const float d = juce::jlimit (3.0f, (float) (mask - 4), per - p.filterDelay);

            const float y = read (p.buffer, d);
            p.lp = y + damp * (p.lp - y);
            float v = p.lp;
            for (int s = 0; s < numAllpass; ++s)
            {
                // first-order all-pass: out = a*in + x1 - a*y1
                const float o = apCoeff * v + p.apX[(size_t) s] - apCoeff * p.apY[(size_t) s];
                p.apX[(size_t) s] = v;
                p.apY[(size_t) s] = o;
                v = o;
            }
            float w = v * p.loopGain + exc * (k == 0 ? 1.0f : 0.5f);
            if (std::abs (w) < 1.0e-15f) w = 0.0f;
            p.buffer[(size_t) writePos] = w;

            // --- the pickup: each coil hears the string at its own spot
            float sensed = 0.0f;
            for (int t = 0; t < taps.count; ++t)
            {
                const float beta = juce::jlimit (0.005f, 0.49f, taps.position[(size_t) t] / frettedRatio);
                // the two travelling waves meet at the coil d/L of a period apart
                sensed += taps.weight[(size_t) t] * (w - read (p.buffer, juce::jmax (1.0f, beta * per)));
            }
            pickupOut += (k == 0 ? 1.0f : material.secondLevel) * sensed;
        }
        writePos = (writePos + 1) & mask;

        // --- transients: pick scrape / release noise and slide scrape
        float noise = 0.0f;
        if (noiseLevel * noiseEnv > 1.0e-5f)
        {
            const float n = (rng.nextFloat() * 2.0f - 1.0f) * noiseLevel * noiseEnv;
            const float o = nb0 * (n - nx2) - na1 * bp1 - na2 * bp2;   // band-pass, numerator b0 (1 - z^-2)
            nx2 = nx1; nx1 = n;
            bp2 = bp1; bp1 = o;
            noise += o;
            noiseEnv *= noiseDecay;
        }
        scrapeLevel += (scrapeTarget - scrapeLevel) * 0.002f;
        if (scrapeLevel > 1.0e-5f)
        {
            const float n = (rng.nextFloat() * 2.0f - 1.0f) * scrapeLevel;
            const float o = sb0 * (n - sx2) - sa1 * sc1 - sa2 * sc2;
            sx2 = sx1; sx1 = n;
            sc2 = sc1; sc1 = o;
            noise += o;
        }

        const float out = pickupOut + noise;
        dcOut = out - dcIn + 0.995f * dcOut;
        dcIn = out;
        level += (std::abs (dcOut) - level) * 0.0015f;
        return dcOut;
    }

private:
    static constexpr int numAllpass = 4;

    struct Polarization
    {
        std::vector<float> buffer;
        std::array<float, numAllpass> apX {}, apY {};
        float lp = 0.0f, loopGain = 0.99f, filterDelay = 0.3f;
        void clear()
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            apX.fill (0.0f); apY.fill (0.0f);
            lp = 0.0f;
        }
    };

    float read (const std::vector<float>& buf, float delay) const noexcept
    {
        const float pos = (float) writePos - delay;
        const float fl = std::floor (pos);
        const float t = pos - fl;
        const int i = (int) fl;
        const float xm1 = buf[(size_t) ((i - 1) & mask)];
        const float x0  = buf[(size_t) (i & mask)];
        const float x1  = buf[(size_t) ((i + 1) & mask)];
        const float x2  = buf[(size_t) ((i + 2) & mask)];
        // 4-point Hermite interpolation: smooth when the pitch is moving
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

public:
    /** Phase delay (in samples) of one first-order all-pass with coefficient a at w rad/sample. */
    static float allpassDelay (float a, float w) noexcept
    {
        const float phase = -std::atan2 (std::sin (w), a + std::cos (w)) + std::atan2 (a * std::sin (w), 1.0f + a * std::cos (w));
        return -phase / w;
    }

    static float lowpassDelay (float a, float w) noexcept
    {
        return std::atan2 (a * std::sin (w), 1.0f - a * std::cos (w)) / w;
    }

    /**
        Pick the all-pass coefficient so the overtones are stretched like a real
        string with stiffness B. We match one upper partial (the 8th, or the
        highest one below ~8 kHz) by solving the loop's phase condition
        numerically. Returns 0 for no stiffness.
    */
    static float dispersionCoefficient (float B, float f0, float sampleRate, float lowpassCoeff) noexcept
    {
        if (B <= 0.0f) return 0.0f;
        const float w0 = juce::MathConstants<float>::twoPi * f0 / sampleRate;
        const float P0 = sampleRate / f0;
        const int n = juce::jlimit (2, 8, (int) (8000.0f / f0));
        const float targetRatio = std::sqrt (1.0f + B * (float) (n * n));   // f_n / (n f0)

        auto partialRatio = [&] (float a)
        {
            const float fixed = P0 - numAllpass * allpassDelay (a, w0) - lowpassDelay (lowpassCoeff, w0);
            // solve w * D(w) = 2 pi n by fixed-point iteration
            float w = (float) n * w0;
            for (int it = 0; it < 16; ++it)
            {
                const float D = fixed + numAllpass * allpassDelay (a, w) + lowpassDelay (lowpassCoeff, w);
                w = juce::MathConstants<float>::twoPi * (float) n / juce::jmax (2.0f, D);
            }
            return w / ((float) n * w0);
        };

        float lo = -0.85f, hi = 0.0f;   // more negative = more stretch
        if (partialRatio (lo) < targetRatio) return lo;
        for (int it = 0; it < 18; ++it)
        {
            const float mid = 0.5f * (lo + hi);
            if (partialRatio (mid) > targetRatio) lo = mid; else hi = mid;
        }
        float a = 0.5f * (lo + hi);
        // keep enough plain delay for the highest notes
        while (a < -0.01f && P0 - numAllpass * allpassDelay (a, w0) < 4.0f) a *= 0.7f;
        return a;
    }

private:
    void designDispersion (float f0)
    {
        apCoeff = dispersionCoefficient (material.inharmonicity, f0, sr, damp);
    }

    void updateCoefficients() noexcept
    {
        const float f = juce::jmax (20.0f, targetFreq);
        const float w = juce::MathConstants<float>::twoPi * f / sr;
        const float a = damp;
        const float mag = (1.0f - a) / std::sqrt (1.0f - 2.0f * a * std::cos (w) + a * a);
        const float delay = lowpassDelay (a, w) + numAllpass * allpassDelay (apCoeff, w);
        for (int k = 0; k < 2; ++k)
        {
            auto& p = pol[(size_t) k];
            // delay of the loop filters, subtracted so the string stays in tune
            p.filterDelay = delay;
            const float t = juce::jmax (0.01f, t60) * (k == 0 ? 1.0f : material.secondDecay);
            const float g = std::pow (10.0f, -3.0f / (t * f));
            p.loopGain = juce::jmin (0.99995f, g / juce::jmax (0.05f, mag));
        }
    }

    void setBandpass (float hz, float q, float& b0, float& a1, float& a2) const noexcept
    {
        // RBJ band-pass (0 dB peak); numerator is b0 * (1 - z^-2)
        const float w = juce::MathConstants<float>::twoPi * juce::jlimit (50.0f, sr * 0.45f, hz) / sr;
        const float alpha = std::sin (w) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0 = alpha / a0;
        a1 = -2.0f * std::cos (w) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    std::array<Polarization, 2> pol;
    std::vector<float> excitation;
    Material material;
    PickupTaps taps;
    int mask = 0, writePos = 0, excPos = 0, excLen = 0, coeffCountdown = 0;
    float sr = 44100.0f, glideCoeff = 0.01f, tensionCoeff = 0.999f, tensionCents = 0.0f;
    float currentFreq = 110.0f, targetFreq = 110.0f;
    float t60 = 4.0f, targetT60 = 4.0f, damp = 0.25f, targetDamp = 0.25f;
    float apCoeff = 0.0f, frettedRatio = 1.0f;
    float dcIn = 0.0f, dcOut = 0.0f, level = 0.0f;
    // transient noise
    float noiseEnv = 0.0f, noiseLevel = 0.0f, noiseDecay = 0.99f, nb0 = 0, na1 = 0, na2 = 0;
    float bp1 = 0, bp2 = 0, nx1 = 0, nx2 = 0;
    float scrapeLevel = 0.0f, scrapeTarget = 0.0f, sb0 = 0, sa1 = 0, sa2 = 0;
    float sc1 = 0, sc2 = 0, sx1 = 0, sx2 = 0;
};
} // namespace fp
