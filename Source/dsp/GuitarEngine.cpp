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

/** Bilinear transform of H(s) = (b2 s^2 + b1 s + b0) / (a2 s^2 + a1 s + a0), pre-warped at wWarp rad/s. */
Biquad analogToDigital (double b2, double b1, double b0, double a2, double a1, double a0, double wWarp, double sr)
{
    const double K = wWarp / std::tan (juce::jmin (3.0, wWarp / (2.0 * sr)));
    const double d = a2 * K * K + a1 * K + a0;
    Biquad q;
    q.b0 = (float) ((b2 * K * K + b1 * K + b0) / d);
    q.b1 = (float) (2.0 * (b0 - b2 * K * K) / d);
    q.b2 = (float) ((b2 * K * K - b1 * K + b0) / d);
    q.a1 = (float) (2.0 * (a0 - a2 * K * K) / d);
    q.a2 = (float) ((a2 * K * K - a1 * K + a0) / d);
    return q;
}

// How loud the recorded notes are next to the model, so switching between them keeps the level.
constexpr float kSampleGain = 0.22f;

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
        s.sampler.prepare (sampleRate);
        s.held = false;
    }
    pending.clear();
    pending.reserve (2048);
    configuredGuitar = configuredPickup = -1;
    pickupCircuit.reset();
    for (auto& b : bodyModes) b.reset();

    // The recordings already carry their own pickup's resonance (a bridge humbucker into an
    // audio interface: about 3.8 H, 8.2 kOhm, 400 pF with the cable, 111 kOhm load). This
    // filter flattens it, so the selected guitar's circuit can be applied instead. Above
    // 9 kHz it rolls off, so it never boosts hiss.
    {
        const double L = 3.8, R = 8200.0, C = 400.0e-12, Rl = 111.0e3;
        const double A2 = L * C, A1 = L / Rl + R * C, A0 = 1.0 + R / Rl;
        const double wr = juce::MathConstants<double>::twoPi * juce::jmin (9000.0, 0.4 * sr);
        sourceInverse = analogToDigital (A2 / A0, A1 / A0, 1.0, 1.0 / (wr * wr), std::sqrt (2.0) / wr, 1.0,
                                         std::sqrt (A0 / A2), sr);
    }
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

void GuitarEngine::releaseString (StringState& s, bool withNoise)
{
    // the fretting finger lifting off makes a faint thump / squeak
    if (withNoise && s.held && ! s.palmMuted && stringLevel (s) > 0.002f)
        s.voice.addNoise (0.004f + 0.004f * rng.nextFloat(), 600.0f + 700.0f * rng.nextFloat(), 0.03f);
    s.held = false;
    s.midiNote = -1;
    // finger lifts off: the string is damped quickly but not instantly
    s.voice.setDecay (0.08f, 0.55f);
    s.sampler.release (s.palmMuted ? 0.12f : 0.25f);
}

void GuitarEngine::releaseAll (bool patternOnly)
{
    for (auto& s : strings)
        if (! patternOnly || s.source == Source::Pattern)
            releaseString (s, false);

    if (patternOnly)
        pending.erase (std::remove_if (pending.begin(), pending.end(),
                                       [] (auto& e) { return e.source == Source::Pattern; }), pending.end());
    else
        pending.clear();
}

void GuitarEngine::configureGuitar (int guitarIndex, int pickupIndex)
{
    configuredGuitar = guitarIndex;
    configuredPickup = pickupIndex;
    const auto& m = models::get (guitarIndex);
    const auto& sw = m.switchPositions[(size_t) juce::jlimit (0, m.numSwitchPositions - 1, pickupIndex)];

    // --- which coils are on, and where they sit along each string
    int numActive = 0;
    for (int p = 0; p < 3; ++p) if (sw.on[(size_t) p] && m.pickups[(size_t) p].present) ++numActive;
    numActive = juce::jmax (1, numActive);

    float invL = 0, invR = 0, capPf = m.cablePf, invLoad = 1.0f / 1.0e6f, sumL = 0;   // amp input = 1 Mohm
    bool anyTone = false;
    for (int str = 0; str < kNumStrings; ++str)
    {
        auto& taps = stringTaps[(size_t) str];
        taps.count = 0;
        const float across = (float) str / (float) (kNumStrings - 1);   // 0 = low E, 1 = high E
        for (int p = 0; p < 3; ++p)
        {
            const auto& pu = m.pickups[(size_t) p];
            if (! sw.on[(size_t) p] || ! pu.present) continue;
            for (int c = 0; c < pu.numCoils && taps.count < StringVoice::PickupTaps::maxTaps; ++c)
            {
                const auto& coil = pu.coils[(size_t) c];
                const float d = coil.bassMm + (coil.trebleMm - coil.bassMm) * across;
                taps.position[(size_t) taps.count] = d / m.scaleMm;
                taps.weight[(size_t) taps.count]   = 1.0f / (float) (pu.numCoils * numActive);
                ++taps.count;
            }
        }

        // A pickup near the bridge hears less of the fundamental but more of the upper
        // partials, so with a bright pick burst it comes out louder overall. On a real
        // guitar the neck pickup sounds a touch fuller and louder, so we balance the
        // positions to within a couple of dB with a gentle tilt towards the neck.
        float re = 0, im = 0;
        for (int t = 0; t < taps.count; ++t)
        {
            const float ph = juce::MathConstants<float>::twoPi * taps.position[(size_t) t];
            re += taps.weight[(size_t) t] * (1.0f - std::cos (ph));
            im += taps.weight[(size_t) t] * std::sin (ph);
        }
        const float fundamental = std::sqrt (re * re + im * im);
        const float makeup = std::pow (juce::jmax (0.15f, fundamental), 0.12f);
        for (int t = 0; t < taps.count; ++t) taps.weight[(size_t) t] *= makeup;

        strings[(size_t) str].voice.setPickup (taps);
    }

    // --- the electrical circuit: active pickups in parallel, loaded by pots, cable and amp
    for (int p = 0; p < 3; ++p)
    {
        const auto& pu = m.pickups[(size_t) p];
        if (! sw.on[(size_t) p] || ! pu.present) continue;
        invL += 1.0f / pu.inductanceH;
        invR += 1.0f / pu.resistanceOhm;
        sumL += pu.inductanceH;
        capPf += pu.capacitancePf;
        if (pu.eddyOhm > 0) invLoad += 1.0f / pu.eddyOhm;
        if (m.controlsPerPickup)
        {
            invLoad += 1.0f / m.volumePotOhm;
            if (pu.hasTone) invLoad += 1.0f / m.tonePotOhm;
        }
        anyTone = anyTone || pu.hasTone;
    }
    if (! m.controlsPerPickup)
    {
        invLoad += 1.0f / m.volumePotOhm;
        if (anyTone) invLoad += 1.0f / m.tonePotOhm;
    }

    const double L = 1.0 / juce::jmax (1.0e-3f, invL);
    const double R = 1.0 / juce::jmax (1.0e-9f, invR);
    const double C = capPf * 1.0e-12;
    const double Rl = 1.0 / invLoad;
    // H(s) = 1 / (L C s^2 + (L/Rl + R C) s + 1 + R/Rl), normalised to unity gain at DC
    const double A2 = L * C, A1 = L / Rl + R * C, A0 = 1.0 + R / Rl;
    const double w0 = std::sqrt (A0 / A2);
    const double K = w0 / std::tan (juce::jmin (3.0, w0 / (2.0 * sr)));   // pre-warp at the resonance
    const double d0 = A2 * K * K + A1 * K + A0;
    pickupCircuit.b0 = (float) (A0 / d0);
    pickupCircuit.b1 = (float) (2.0 * A0 / d0);
    pickupCircuit.b2 = (float) (A0 / d0);
    pickupCircuit.a1 = (float) (2.0 * (A0 - A2 * K * K) / d0);
    pickupCircuit.a2 = (float) ((A2 * K * K - A1 * K + A0) / d0);

    // Higher-inductance pickups (humbuckers, Tele bridge) have more turns of wire and more output.
    outputGain = std::sqrt ((sumL / (float) numActive) / 2.4f);

    // --- semi-hollow body resonances
    bodyLevel = m.bodyLevel;
    for (size_t k = 0; k < bodyModes.size(); ++k)
    {
        auto& b = bodyModes[k];
        const float f = m.bodyModesHz[k];
        if (f <= 0) { b = {}; continue; }
        const float w = juce::MathConstants<float>::twoPi * f / (float) sr;
        const float alpha = std::sin (w) / (2.0f * 18.0f);
        const float a0 = 1.0f + alpha;
        b.b0 = alpha / a0; b.b1 = 0; b.b2 = -alpha / a0;
        b.a1 = -2.0f * std::cos (w) / a0; b.a2 = (1.0f - alpha) / a0;
        b.reset();
    }
}

float GuitarEngine::processOutput (float x) noexcept
{
    float y = pickupCircuit.process (x);
    if (bodyLevel > 0.0f)
    {
        float body = 0.0f;
        for (size_t k = 0; k < bodyModes.size(); ++k)
            body += bodyModes[k].process (x) * (1.0f - 0.18f * (float) k);
        y += bodyLevel * body;
    }
    return y * outputGain;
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

    const bool ringing = s.held || stringLevel (s) > 0.003f;
    const bool legato = e.legato && ringing;
    const auto& model = models::get (p.guitar);

    s.fret = e.fret;
    s.harmonicMult = 1.0f;
    s.naturalHarmonic = false;
    s.palmMuted = e.palmMute;
    s.baseMidi = (float) song.midiNoteFor (e.string, e.fret);
    if (e.harmonic)
    {
        const float mult = naturalHarmonicMultiple (e.fret);
        if (mult > 0) { s.baseMidi = (float) song.tuning[(size_t) e.string]; s.harmonicMult = mult; s.naturalHarmonic = true; }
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
    float t60 = (2.0f + 9.0f * p.sustain) * fretFactor * stringFactor * model.sustain;
    float damping = juce::jlimit (0.02f, 0.9f, 0.08f + (1.0f - p.tone) * 0.4f + model.darkness);
    float brightness = p.tone;

    // Neck "dead spots": notes whose pitch matches a neck resonance die early.
    const float noteHz = midiToHz (s.baseMidi);
    for (float dead : model.deadSpotHz)
        if (dead > 0 && std::abs (noteHz / dead - 1.0f) < 0.03f) t60 *= 0.55f;

    if (e.palmMute) { t60 = 0.28f; damping = 0.72f; brightness *= 0.55f; }
    if (e.harmonic) { brightness = 0.08f; damping = 0.05f; t60 *= 1.2f; }
    if (e.dead)     { t60 = 0.035f; damping = 0.85f; brightness = 0.5f; }

    // The string's stiffness rises as the fretted length gets shorter (B ~ 1 / length^2).
    StringVoice::Material mat;
    mat.inharmonicity = model.stiffness[(size_t) e.string] * std::exp2 ((float) e.fret / 6.0f);
    mat.detune = 0.0001f + 0.0003f * rng.nextFloat();
    s.voice.setMaterial (mat);
    s.currentSlide = s.lastSlide = 0.0f;
    s.frettedRatio = s.naturalHarmonic ? 1.0f : std::exp2 (-(float) e.fret / 12.0f);
    s.voice.setFrettedRatio (s.frettedRatio);

    // --- recorded notes: everything except dead notes and harmonics, which the model does well
    if (p.sampled && ! e.dead && ! e.harmonic && library->isReady())
    {
        if (legato && s.sampler.isActive())
        {
            // hammer-on, pull-off or slide: the string keeps ringing and only the pitch changes
            // (pitchOffset already follows the new fret); the finger landing makes a soft tap
            s.voice.addNoise (0.006f, 900.0f, 0.008f);
            return;
        }
        if (const auto* group = library->groupFor (e.string, (int) std::lround (s.baseMidi)))
        {
            const bool soft = e.velocity < 0.55f;
            SampleString::Start st;
            st.sample = library->choose (*group, soft, rng);
            st.gain = soft ? 0.55f + 0.45f * e.velocity / 0.55f
                           : 0.75f + 0.25f * (e.velocity - 0.55f) / 0.45f;
            if (legato) st.gain *= 0.35f;   // a hammer-on from silence is quiet
            // the recordings ring as long as the real guitar did; the Sustain knob and the
            // guitar's own sustain shorten that
            st.decayT60 = (3.0f + 40.0f * p.sustain * p.sustain) * juce::jmin (1.0f, model.sustain) * fretFactor;
            for (float dead : model.deadSpotHz)
                if (dead > 0 && std::abs (noteHz / dead - 1.0f) < 0.03f) st.decayT60 *= 0.4f;
            st.lowpassHz = 2500.0f * std::exp2 (3.5f * p.tone);
            if (e.palmMute)
            {
                st.decayT60 = 0.3f;
                st.lowpassHz = st.lowpassHz2 = 600.0f + 900.0f * e.velocity;
                st.gain *= 1.3f;
            }
            s.sampler.start (st);
            s.voice.setDecay (0.03f, 0.6f);   // silence a model note that was ringing on this string
            return;
        }
    }
    s.sampler.release (0.03f);

    StringVoice::Pluck pl;
    pl.frequency    = midiToHz (s.baseMidi + pitchOffset (s)) * s.harmonicMult;
    pl.velocity     = e.velocity;
    pl.brightness   = brightness;
    pl.pickPosition = 0.12f + rng.nextFloat() * 0.08f;
    pl.t60          = t60;
    pl.damping      = damping;
    pl.amount       = legato ? 0.18f : 1.0f;
    pl.keepRinging  = legato;
    // a hard pick stretches the string: it starts a little sharp and settles
    pl.glideCents   = (legato || e.dead) ? 0.0f
                    : model.tensionGlide * e.velocity * e.velocity * (1.0f - 0.1f * (float) e.string);
    s.voice.pluck (pl, rng);

    // the pick (or finger) scraping the string as it lets go
    if (e.dead)        s.voice.addNoise (0.05f * e.velocity, 1400.0f, 0.012f);
    else if (legato)   s.voice.addNoise (0.006f, 900.0f, 0.008f);
    else               s.voice.addNoise ((0.012f + 0.03f * brightness) * e.velocity,
                                         2200.0f + 3500.0f * brightness * rng.nextFloat(), 0.004f);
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
    s.currentSlide = slide;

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
    if (params.guitar != configuredGuitar || params.pickup != configuredPickup)
        configureGuitar (params.guitar, params.pickup);
    samplesPerBeat = sr * 60.0 / juce::jlimit (20.0, 400.0, transport.bpm);

    handleAudition (audition, song);
    handleMidi (midi, song);
    schedulePattern (song, transport, params, numSamples);

    size_t fired = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        while (fired < pending.size() && pending[fired].time <= clock)
            fire (pending[fired++], song);

        float sum = 0.0f, sampleSum = 0.0f;
        const bool updateScrape = --scrapeCountdown <= 0;
        if (updateScrape) scrapeCountdown = 32;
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

            const float hz = midiToHz (s.baseMidi + pitchOffset (s)) * s.harmonicMult;
            s.voice.setFrequency (hz);
            if (updateScrape)
            {
                // sliding along a wound string: a whistle whose pitch follows the slide speed
                const float speed = std::abs (s.currentSlide - s.lastSlide) * (float) sr / 32.0f;   // semitones / s
                s.lastSlide = s.currentSlide;
                const bool wound = (&s - strings.data()) <= 2;
                const float amount = s.held ? juce::jmin (0.02f, speed * 0.0012f) * (wound ? 1.0f : 0.25f) : 0.0f;
                s.voice.setScrape (amount, 300.0f + 100.0f * speed);
                if (! s.naturalHarmonic)
                {
                    s.frettedRatio = std::exp2 (-((float) s.fret + s.currentSlide) / 12.0f);
                    s.voice.setFrettedRatio (s.frettedRatio);
                }
            }
            sum += s.voice.process (rng);
            const auto str = (size_t) (&s - strings.data());
            s.sampler.setTarget (hz, stringTaps[str], s.frettedRatio);
            sampleSum += s.sampler.process();
        }
        out[i] = processOutput (sum * 0.45f + sourceInverse.process (sampleSum) * kSampleGain);
        ++clock;
    }
    pending.erase (pending.begin(), pending.begin() + (std::ptrdiff_t) fired);

    for (int i = 0; i < kNumStrings; ++i)
    {
        auto& s = strings[(size_t) i];
        const float lvl = stringLevel (s);
        const bool visible = s.held || s.displayHold > 0 || lvl > 0.004f;
        displayFret[(size_t) i]  = visible ? s.fret : -1;
        displayBend[(size_t) i]  = s.currentBend;
        displayLevel[(size_t) i] = s.held ? juce::jmax (0.35f, juce::jmin (1.0f, lvl * 12.0f)) : juce::jmin (1.0f, lvl * 12.0f);
    }
}
} // namespace fp
