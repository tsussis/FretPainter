#include "GuitarEngine.h"
#include <algorithm>

namespace fp
{
namespace
{
float smoothStep (float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return x * x * (3.0f - 2.0f * x);
}

float midiToHz (float midi) noexcept { return 440.0f * std::exp2 ((midi - 69.0f) / 12.0f); }

/** Natural harmonics only exist at certain frets; returns the frequency multiple of the open string. */
float naturalHarmonicMultiple (int fret) noexcept
{
    switch (fret)
    {
        case 12: case 24: return 2.0f;
        case 7:  case 19: return 3.0f;
        case 5:  case 17: return 4.0f;
        case 4:  case 9: case 16: return 5.0f;
        case 3:  return 6.0f;
        default: return 0.0f;
    }
}
} // namespace

void GuitarEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& s : strings)
    {
        s.voice.prepare (sampleRate);
        s.held = false;
    }
    pending.clear();
    pending.reserve (2048);
    clock = 0;
    wasPlaying = false;
    for (int i = 0; i < kNumStrings; ++i)
    {
        displayFret[(size_t) i] = -1;
        displayBend[(size_t) i] = 0.0f;
        displayLevel[(size_t) i] = 0.0f;
    }
}

void GuitarEngine::addEvent (const PlayEvent& e)
{
    auto it = std::upper_bound (pending.begin(), pending.end(), e.time,
                                [] (juce::int64 t, const PlayEvent& x) { return t < x.time; });
    pending.insert (it, e);
}

void GuitarEngine::releaseString (StringState& s)
{
    s.held = false;
    s.midiNote = -1;
    // finger lifts off: the string is damped quickly but not instantly
    s.voice.setDecay (0.08f, 0.55f);
}

void GuitarEngine::releaseAll (bool patternOnly)
{
    for (auto& s : strings)
        if (! patternOnly || s.source == Source::Pattern)
            releaseString (s);

    if (patternOnly)
        pending.erase (std::remove_if (pending.begin(), pending.end(),
                                       [] (auto& e) { return e.source == Source::Pattern; }), pending.end());
    else
        pending.clear();
}

void GuitarEngine::schedulePattern (const Song& song, const TransportState& t, const EngineParams& p, int numSamples)
{
    if (! t.playing)
    {
        if (wasPlaying) releaseAll (true);
        wasPlaying = false;
        transportRunning = false;
        return;
    }

    const double ppq0 = t.ppq;
    const double ppq1 = ppq0 + numSamples / samplesPerBeat;
    const double L = juce::jmax (1.0, song.lengthBeats);

    // The DAW jumped (loop, seek) or just started: stop what was ringing from the pattern.
    if (! wasPlaying || std::abs (ppq0 - lastPpqEnd) > 1.0e-3)
        if (wasPlaying) releaseAll (true);

    wasPlaying = true;
    transportRunning = true;
    lastPpqEnd = ppq1;
    playheadBeat = ppq0 - std::floor (ppq0 / L) * L;

    auto humanDelay = [&] { return (juce::int64) (rng.nextFloat() * p.humanize * 0.012 * sr); };
    auto humanVel   = [&] (float v) { return juce::jlimit (0.05f, 1.0f, v + (rng.nextFloat() - 0.5f) * 0.25f * p.humanize); };

    const auto k0 = (juce::int64) std::floor (ppq0 / L);
    const auto k1 = (juce::int64) std::floor (ppq1 / L);

    for (auto k = k0; k <= k1; ++k)
    {
        const double offset = (double) k * L;

        for (auto& n : song.notes)
        {
            const double at = offset + n.start;
            if (at < ppq0 || at >= ppq1 || n.start >= L) continue;

            PlayEvent e;
            e.time       = clock + (juce::int64) ((at - ppq0) * samplesPerBeat) + (n.legato ? 0 : humanDelay());
            e.string     = n.string;
            e.fret       = n.fret;
            e.velocity   = humanVel (n.velocity);
            e.durSamples = n.length * samplesPerBeat;
            e.bendType   = n.bendType;
            e.bendAmount = n.bendAmount;
            e.vibrato    = n.vibrato;
            e.slideTo    = n.slideTo;
            e.legato     = n.legato;
            e.palmMute   = n.palmMute;
            e.harmonic   = n.harmonic;
            e.dead       = n.dead;
            addEvent (e);
        }

        for (auto& s : song.strums)
        {
            const double at = offset + s.start;
            if (at < ppq0 || at >= ppq1 || s.start >= L) continue;

            const auto base = clock + (juce::int64) ((at - ppq0) * samplesPerBeat) + humanDelay();
            const double spread = s.spreadMs * 0.001 * sr * (1.0 + (rng.nextFloat() - 0.5) * 0.4 * p.humanize);
            int order = 0;
            for (int i = 0; i < kNumStrings; ++i)
            {
                const int str = s.down ? i : kNumStrings - 1 - i;
                if (s.frets[(size_t) str] < 0 && ! s.chuck) continue;

                PlayEvent e;
                e.time       = base + (juce::int64) (order * spread);
                e.string     = str;
                e.fret       = juce::jmax (0, s.frets[(size_t) str]);
                // strings hit later in the strum are a little softer; upstrums are lighter
                e.velocity   = humanVel (s.velocity * (1.0f - 0.06f * (float) order) * (s.down ? 1.0f : 0.82f));
                e.durSamples = s.length * samplesPerBeat - order * spread;
                e.palmMute   = s.palmMute;
                e.dead       = s.chuck;
                addEvent (e);
                ++order;
            }
        }
    }
}

void GuitarEngine::handleMidi (const juce::MidiBuffer& midi, const Song& song)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const auto time = clock + meta.samplePosition;

        if (m.isNoteOn())
        {
            // Pick the string a guitarist would most likely use: free, and close to the hand.
            const int note = m.getNoteNumber();
            int best = -1;
            float bestScore = 1.0e9f;
            for (int s = 0; s < kNumStrings; ++s)
            {
                const int fret = note - song.tuning[(size_t) s];
                if (fret < 0 || fret > kNumFrets) continue;
                float score = std::abs ((float) fret - handPosition);
                if (strings[(size_t) s].held && strings[(size_t) s].source == Source::Live) score += 50.0f;
                if (score < bestScore) { bestScore = score; best = s; }
            }
            if (best < 0) best = note < song.tuning[0] ? 0 : kNumStrings - 1;

            PlayEvent e;
            e.time       = time;
            e.string     = best;
            e.fret       = juce::jlimit (0, kNumFrets, note - song.tuning[(size_t) best]);
            e.velocity   = m.getFloatVelocity();
            e.durSamples = -1;
            e.source     = Source::Live;
            e.midiNote   = note;
            e.vibrato    = 0;
            if (e.fret > 0) handPosition = 0.7f * handPosition + 0.3f * (float) e.fret;
            addEvent (e);
        }
        else if (m.isNoteOff())
        {
            for (auto& s : strings)
                if (s.source == Source::Live && s.midiNote == m.getNoteNumber())
                    releaseString (s);
        }
        else if (m.isPitchWheel())
        {
            wheelBend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
        }
        else if (m.isController() && m.getControllerNumber() == 1)
        {
            modWheel = (float) m.getControllerValue() / 127.0f;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            releaseAll (false);
        }
    }
}

void GuitarEngine::handleAudition (AuditionQueue& q, const Song&)
{
    AuditionMessage m;
    while (q.pop (m))
    {
        if (m.type == AuditionMessage::Pluck)
        {
            PlayEvent e;
            e.time = clock;
            e.string = m.string;
            e.fret = m.fret;
            e.velocity = 0.75f;
            e.durSamples = 0.8 * sr;
            e.source = Source::Audition;
            addEvent (e);
        }
        else if (m.type == AuditionMessage::Chord)
        {
            int order = 0;
            for (int s = 0; s < kNumStrings; ++s)
            {
                if (m.frets[(size_t) s] < 0) continue;
                PlayEvent e;
                e.time = clock + (juce::int64) (order++ * 0.014 * sr);
                e.string = s;
                e.fret = m.frets[(size_t) s];
                e.velocity = 0.7f;
                e.durSamples = 1.4 * sr;
                e.source = Source::Audition;
                addEvent (e);
            }
        }
        else if (m.type == AuditionMessage::Bend)
        {
            strings[(size_t) juce::jlimit (0, kNumStrings - 1, m.string)].auditionBend = m.value;
        }
        else if (m.type == AuditionMessage::Release)
        {
            for (auto& s : strings)
                if (s.source == Source::Audition) releaseString (s);
        }
    }
}

void GuitarEngine::fire (const PlayEvent& e, const Song& song)
{
    auto& s = strings[(size_t) e.string];
    const auto& p = currentParams;

    const bool ringing = s.held || s.voice.getLevel() > 0.003f;
    const bool legato = e.legato && ringing;

    s.fret = e.fret;
    s.harmonicMult = 1.0f;
    s.baseMidi = (float) song.midiNoteFor (e.string, e.fret);
    if (e.harmonic)
    {
        const float mult = naturalHarmonicMultiple (e.fret);
        if (mult > 0) { s.baseMidi = (float) song.tuning[(size_t) e.string]; s.harmonicMult = mult; }
        else          { s.harmonicMult = 3.0f; }   // pinch harmonic on a fretted note
    }

    s.held = true;
    s.elapsed = 0;
    s.dur = e.durSamples;
    s.bendType = e.bendType;
    s.bendAmount = e.bendAmount;
    s.vibrato = e.vibrato;
    s.vibPhase = 0;
    s.slideTo = e.slideTo;
    s.source = e.source;
    s.midiNote = e.midiNote;
    s.auditionBend = 0;
    s.displayHold = (int) (0.12 * sr);

    // How long a string rings: low strings and low frets ring longest.
    const float fretFactor = 1.0f - 0.45f * (float) e.fret / (float) kNumFrets;
    const float stringFactor = 1.25f - 0.07f * (float) e.string;
    float t60 = (2.0f + 9.0f * p.sustain) * fretFactor * stringFactor;
    float damping = 0.08f + (1.0f - p.tone) * 0.4f;
    float brightness = p.tone;

    if (e.palmMute) { t60 = 0.28f; damping = 0.72f; brightness *= 0.55f; }
    if (e.harmonic) { brightness = 0.08f; damping = 0.05f; t60 *= 1.2f; }
    if (e.dead)     { t60 = 0.035f; damping = 0.85f; brightness = 0.5f; }

    static constexpr float pickupPositions[] { 0.25f, 0.17f, 0.085f };
    s.voice.setPickup (pickupPositions[juce::jlimit (0, 2, p.pickup)], 0.85f);

    StringVoice::Pluck pl;
    pl.frequency    = midiToHz (s.baseMidi + pitchOffset (s)) * s.harmonicMult;
    pl.velocity     = e.velocity;
    pl.brightness   = brightness;
    pl.pickPosition = 0.12f + rng.nextFloat() * 0.08f;
    pl.t60          = t60;
    pl.damping      = damping;
    pl.amount       = legato ? 0.18f : 1.0f;
    pl.keepRinging  = legato;
    s.voice.pluck (pl, rng);
}

float GuitarEngine::pitchOffset (StringState& s)
{
    const double dur = s.dur > 0 ? s.dur : 0.6 * sr;
    const float t = (float) s.elapsed;
    const float riseSamples = (float) juce::jlimit (0.05 * sr, 0.25 * sr, dur * 0.35);

    float bend = 0.0f;
    switch (s.bendType)
    {
        case BendType::None: break;
        case BendType::Bend:
            bend = s.bendAmount * smoothStep (t / riseSamples);
            break;
        case BendType::BendRelease:
        {
            const float releaseAt = (float) (dur * 0.55);
            bend = s.bendAmount * smoothStep (t / riseSamples);
            if (t > releaseAt) bend = s.bendAmount * (1.0f - smoothStep ((t - releaseAt) / riseSamples));
            break;
        }
        case BendType::PreBend:
            bend = s.bendAmount;
            break;
        case BendType::PreBendRelease:
            bend = s.bendAmount * (1.0f - smoothStep ((t - (float) (dur * 0.2)) / riseSamples));
            break;
    }

    float slide = 0.0f;
    if (s.slideTo >= 0 && s.dur > 0)
    {
        const float pos = smoothStep (((float) (t / dur) - 0.45f) / 0.45f);
        const float semis = (float) (s.slideTo - s.fret) * pos;
        // fingers bump over the frets, so a slide is part smooth, part stepped
        slide = juce::jmap (0.5f, semis, std::round (semis));
    }

    // Guitar vibrato mostly pushes pitch up from the note (or down from a bend).
    const float vibDepth = juce::jmax (s.vibrato, s.source == Source::Live ? modWheel : 0.0f);
    float vib = 0.0f;
    if (vibDepth > 0.0f)
    {
        const float rate = 5.0f + 1.5f * vibDepth;
        s.vibPhase += juce::MathConstants<float>::twoPi * rate / (float) sr;
        if (s.vibPhase > juce::MathConstants<float>::twoPi) s.vibPhase -= juce::MathConstants<float>::twoPi;
        const float fadeIn = smoothStep ((t - 0.06f * (float) sr) / (0.15f * (float) sr));
        const float amount = 0.75f * vibDepth * fadeIn * (0.5f - 0.5f * std::cos (s.vibPhase));
        vib = bend > 0.2f ? -amount : amount;
    }

    const float live = (s.source == Source::Live ? wheelBend : 0.0f) + s.auditionBend;
    s.currentBend = bend + vib + live;
    return bend + vib + slide + live;
}

void GuitarEngine::process (float* out, int numSamples, const Song& song, const TransportState& transport,
                            const EngineParams& params, const juce::MidiBuffer& midi, AuditionQueue& audition)
{
    currentParams = params;
    samplesPerBeat = sr * 60.0 / juce::jlimit (20.0, 400.0, transport.bpm);

    handleAudition (audition, song);
    handleMidi (midi, song);
    schedulePattern (song, transport, params, numSamples);

    size_t fired = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        while (fired < pending.size() && pending[fired].time <= clock)
            fire (pending[fired++], song);

        float sum = 0.0f;
        for (auto& s : strings)
        {
            if (s.held)
            {
                s.elapsed += 1.0;
                if (s.dur > 0 && s.elapsed >= s.dur) releaseString (s);
            }
            else if (s.elapsed < s.dur + 4.0 * sr)
            {
                s.elapsed += 1.0;   // keep bend/vibrato curves moving while the note rings out
            }
            if (s.displayHold > 0) --s.displayHold;

            s.voice.setFrequency (midiToHz (s.baseMidi + pitchOffset (s)) * s.harmonicMult);
            sum += s.voice.process();
        }
        out[i] = sum * 0.45f;
        ++clock;
    }
    pending.erase (pending.begin(), pending.begin() + (std::ptrdiff_t) fired);

    for (int i = 0; i < kNumStrings; ++i)
    {
        auto& s = strings[(size_t) i];
        const float lvl = s.voice.getLevel();
        const bool visible = s.held || s.displayHold > 0 || lvl > 0.004f;
        displayFret[(size_t) i]  = visible ? s.fret : -1;
        displayBend[(size_t) i]  = s.currentBend;
        displayLevel[(size_t) i] = s.held ? juce::jmax (0.35f, juce::jmin (1.0f, lvl * 12.0f)) : juce::jmin (1.0f, lvl * 12.0f);
    }
}
} // namespace fp
