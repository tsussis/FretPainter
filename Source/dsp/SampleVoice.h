#pragma once

#include "SampleLibrary.h"
#include "StringVoice.h"
#include <cmath>

namespace fp
{
/**
    Plays recorded notes on one string.

    Pitch follows the engine continuously (bends, vibrato, slides, hammer-ons) by changing
    the playback speed, so techniques glide instead of re-triggering.

    The recordings were made with one guitar's bridge humbucker, so each note is "re-voiced"
    for the guitar and pickup that is selected. A pickup hears the string as a comb filter set by
    its distance from the bridge: we undo the comb of the recording pickup and apply the comb of
    the chosen one, recalculated for the note's fretted length. (The pickups' electrical
    resonance is swapped the same way, once for all strings, in GuitarEngine.)
*/
class SampleString
{
public:
    // Where the coils of the recording guitar's bridge humbucker sit, mm from the bridge.
    static constexpr float kSourceScaleMm = 648.0f;
    static constexpr float kSourceCoilMm[2] = { 32.0f, 50.0f };

    struct Start
    {
        const SampleData* sample = nullptr;
        float gain = 1.0f;
        float decayT60 = 30.0f;      // extra fade on top of the recording's own decay (seconds)
        float lowpassHz = 20000.0f;  // softer picking / palm mute
        float lowpassHz2 = 20000.0f; // a second pole for palm mutes
    };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (auto& p : players) p = {};
        std::fill (hist.begin(), hist.end(), 0.0f);
        lp1 = lp2 = level = 0.0f;
    }

    void start (const Start& s) noexcept
    {
        if (s.sample == nullptr) return;
        // the note that was ringing fades out over a few ms instead of clicking
        auto& old = players[(size_t) current];
        if (old.on) old.fadeStep = 1.0f / (0.004f * (float) sr);
        current ^= 1;
        auto& p = players[(size_t) current];
        p = {};
        p.on = true;
        p.sample = s.sample;
        p.gain = s.gain;
        p.env = 1.0f;
        p.envMul = decayMultiplier (s.decayT60);
        p.speedScale = (float) (s.sample->sampleRate / sr) / s.sample->rootHz;
        // the recording's pickup comb, as a fraction of the period of the note it played
        const int recordedFret = juce::jmax (0, s.sample->midi - openStringMidi[(size_t) juce::jlimit (0, 5, s.sample->string)]);
        const float recordedLength = kSourceScaleMm * std::exp2 (-(float) recordedFret / 12.0f);
        for (int c = 0; c < 2; ++c)
            p.sourceBeta[(size_t) c] = juce::jlimit (0.005f, 0.49f, kSourceCoilMm[c] / recordedLength);
        lpCoeff1 = onePole (s.lowpassHz);
        lpCoeff2 = onePole (s.lowpassHz2);
    }

    /** The fretting finger lifts: the string is damped within a fraction of a second. */
    void release (float t60Seconds = 0.25f) noexcept
    {
        auto& p = players[(size_t) current];
        if (p.on) p.envMul = juce::jmin (p.envMul, decayMultiplier (t60Seconds));
    }

    /** Called every sample: the pitch to play, and the selected guitar's pickup for this string. */
    void setTarget (float hz, const StringVoice::PickupTaps& taps, float frettedRatio) noexcept
    {
        targetHz = juce::jmax (20.0f, hz);
        target = &taps;
        fretted = juce::jlimit (0.2f, 1.0f, frettedRatio);
    }

    bool isActive() const noexcept { return players[0].on || players[1].on; }
    float getLevel() const noexcept { return level; }

    float process() noexcept
    {
        if (! isActive() && level < 1.0e-6f) return 0.0f;

        float x = 0.0f;
        for (auto& p : players)
        {
            if (! p.on) continue;
            const auto& smp = *p.sample;
            const int i = (int) p.pos;
            if (i >= smp.length) { p.on = false; continue; }
            const float f = (float) (p.pos - (double) i);
            const int16_t* d = smp.pcm.data();
            const float xm1 = (float) d[juce::jmax (0, i - 1)], x0 = (float) d[i], x1 = (float) d[i + 1], x2 = (float) d[i + 2];
            // 4-point Hermite interpolation
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            x += (((c3 * f + c2) * f + c1) * f + x0) * (1.0f / 32767.0f) * p.gain * p.env * p.fade;

            p.pos += (double) (targetHz * p.speedScale);
            p.env *= p.envMul;
            if (p.fadeStep > 0.0f) { p.fade -= p.fadeStep; if (p.fade <= 0.0f) p.on = false; }
            if (p.env < 1.0e-4f) p.on = false;
        }

        lp1 += lpCoeff1 * (x - lp1);
        lp2 += lpCoeff2 * (lp1 - lp2);
        x = lp2;

        // --- re-voicing: undo the recording pickup's comb, apply the chosen pickup's comb
        const auto& p = players[(size_t) current];
        const float period = (float) sr / targetHz;
        float fb = 0.0f;
        for (int c = 0; c < 2; ++c)
            fb += 0.5f * read (p.sourceBeta[(size_t) c] * period);
        const float y = x + kRegularise * fb;
        hist[(size_t) writePos] = y;

        float out = 0.0f;
        if (target != nullptr && target->count > 0)
        {
            for (int t = 0; t < target->count; ++t)
            {
                const float beta = juce::jlimit (0.005f, 0.49f, target->position[(size_t) t] / fretted);
                out += target->weight[(size_t) t] * (y - read (beta * period));
            }
        }
        else
        {
            out = y;
        }
        writePos = (writePos + 1) & kMask;

        level += (std::abs (out) - level) * 0.0015f;
        return out;
    }

private:
    static constexpr int kSize = 4096, kMask = kSize - 1;
    static constexpr float kRegularise = 0.85f;   // < 1 keeps the inverse comb stable
    static constexpr std::array<int, 6> openStringMidi { 40, 45, 50, 55, 59, 64 };

    struct Player
    {
        const SampleData* sample = nullptr;
        double pos = 0.0;
        float  gain = 1.0f, env = 1.0f, envMul = 1.0f, fade = 1.0f, fadeStep = 0.0f, speedScale = 0.0f;
        std::array<float, 2> sourceBeta { 0.05f, 0.08f };
        bool   on = false;
    };

    float read (float delay) const noexcept
    {
        delay = juce::jlimit (1.0f, (float) (kSize - 4), delay);
        const float rp = (float) writePos - delay;
        const int i0 = (int) std::floor (rp);
        const float f = rp - (float) i0;
        const float a = hist[(size_t) (i0 & kMask)], b = hist[(size_t) ((i0 + 1) & kMask)];
        return a + f * (b - a);
    }

    float decayMultiplier (float t60) const noexcept
    {
        return t60 > 1000.0f ? 1.0f : std::exp (-6.9078f / (juce::jmax (0.005f, t60) * (float) sr));
    }

    float onePole (float hz) const noexcept
    {
        if (hz >= 0.45f * (float) sr) return 1.0f;
        return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / (float) sr);
    }

    double sr = 44100.0;
    std::array<Player, 2> players {};
    int current = 0;
    std::array<float, kSize> hist {};
    int writePos = 0;
    float targetHz = 110.0f, fretted = 1.0f;
    const StringVoice::PickupTaps* target = nullptr;
    float lp1 = 0.0f, lp2 = 0.0f, lpCoeff1 = 1.0f, lpCoeff2 = 1.0f, level = 0.0f;
};
} // namespace fp
