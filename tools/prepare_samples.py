#!/usr/bin/env python3
"""
Turns the FreePats "Electric Guitar FSBS (direct)" recordings (CC0, public domain)
into the compact sample set that ships inside FretPainter.

    python3 tools/prepare_samples.py /path/to/electric-guitar-fsbs-direct

For every recording it:
  * finds where the pick hits and trims the silence before it,
  * measures the real pitch (so playback can correct tuning to the cent),
  * cuts the tail once it has died away (at most MAX_SECONDS), with a fade,
  * evens out loudness between notes (soft takes stay softer than normal ones),
  * encodes it as Ogg Vorbis, and writes Source/dsp/SampleManifest.h.
Needs numpy and ffmpeg.
"""
import sys, os, re, glob, wave, subprocess, tempfile
import numpy as np

MAX_SECONDS = 7.0
FADE_SECONDS = 0.4
PRE_ROLL = 0.003
OPEN_STRINGS = [40, 45, 50, 55, 59, 64]           # standard tuning, low E first
NAMES = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9, 'A#': 10, 'B': 11}

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
outDir = os.path.join(root, 'Resources', 'samples')
manifest = os.path.join(root, 'Source', 'dsp', 'SampleManifest.h')


def load(path):
    w = wave.open(path)
    sr, ch, width, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
    raw = np.frombuffer(w.readframes(n), dtype=np.uint8)
    if width == 3:
        a = raw.reshape(-1, 3).astype(np.int32)
        x = a[:, 0] | (a[:, 1] << 8) | (a[:, 2] << 16)
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    elif width == 2:
        x = raw.view(np.int16) / 32768.0
    else:
        raise SystemExit('unsupported sample width in ' + path)
    return x.reshape(-1, ch).mean(axis=1), sr


def measure_cents(x, sr, midi):
    """Pitch of the settled note, in cents from the named note."""
    f0 = 440.0 * 2 ** ((midi - 69) / 12)
    seg = x[int(0.35 * sr): int(1.6 * sr)]
    if len(seg) < sr // 4:
        seg = x[int(0.05 * sr):]
    N = 1 << 20
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N))
    fr = np.fft.rfftfreq(N, 1 / sr)
    est = []
    for h in (1, 2, 3):   # average the first partials (each divided by its number)
        band = (fr > h * f0 * 0.95) & (fr < h * f0 * 1.05)
        k = int(np.argmax(np.where(band, S, 0)))
        if 0 < k < len(S) - 1:   # parabolic interpolation of the peak
            a, b, c = np.log(S[k - 1] + 1e-12), np.log(S[k] + 1e-12), np.log(S[k + 1] + 1e-12)
            k = k + 0.5 * (a - c) / (a - 2 * b + c)
        est.append(k * (fr[1] - fr[0]) / h)
    return float(1200 * np.log2(np.median(est) / f0))


def main(src):
    files = sorted(glob.glob(os.path.join(src, 'samples', '*', '*.wav')))
    if not files:
        raise SystemExit('no .wav files found under ' + src)
    os.makedirs(outDir, exist_ok=True)
    for old in glob.glob(os.path.join(outDir, '*.ogg')):
        os.remove(old)

    takes = []
    for f in files:
        m = re.match(r'([A-G]#?)(\d)_s(\d)(_soft)?_(\d+)\.wav', os.path.basename(f))
        if not m:
            continue
        midi = NAMES[m.group(1)] + 12 * (int(m.group(2)) + 1)
        x, sr = load(f)
        peak = np.max(np.abs(x))
        noise = np.sqrt(np.mean(x[: int(0.02 * sr)] ** 2)) + 1e-6
        onset = int(np.argmax(np.abs(x) > max(0.02 * peak, 8 * noise)))
        x = x[max(0, onset - int(PRE_ROLL * sr)):]
        # cut once the note has fallen 60 dB below its peak (50 ms RMS envelope)
        hop = int(0.05 * sr)
        env = np.array([np.sqrt(np.mean(x[i:i + hop] ** 2)) for i in range(0, len(x) - hop, hop)])
        quiet = np.nonzero(env < peak * 10 ** (-60 / 20))[0]
        end = min(len(x), int(MAX_SECONDS * sr), (quiet[0] + 1) * hop if len(quiet) else len(x))
        x = x[:end].copy()
        fade = min(int(FADE_SECONDS * sr), len(x) // 3)
        x[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
        takes.append(dict(midi=midi, string=int(m.group(3)) - 1, soft=bool(m.group(4)),
                          rr=int(m.group(5)), x=x, sr=sr, cents=measure_cents(x, sr, midi),
                          rms=float(np.sqrt(np.mean(x[: int(0.5 * sr)] ** 2)))))

    # loudness: bring each note's normal takes to a common level, but only part of the way
    # (a real guitar is not perfectly even); soft takes keep their distance below normal
    target = np.median([t['rms'] for t in takes if not t['soft']])
    groups = {}
    for t in takes:
        groups.setdefault((t['midi'], t['string']), []).append(t)
    for g in groups.values():
        normal = [t['rms'] for t in g if not t['soft']] or [t['rms'] for t in g]
        gain = (target / np.mean(normal)) ** 0.7
        for t in g:
            t['x'] = t['x'] * gain
    peak = max(np.max(np.abs(t['x'])) for t in takes)
    lines = []
    for t in sorted(takes, key=lambda t: (t['midi'], t['string'], t['soft'], t['rr'])):
        x = t['x'] * (0.89 / peak)
        name = 'gtr_m%d_s%d_%s_%d' % (t['midi'], t['string'], 'soft' if t['soft'] else 'hard', t['rr'])
        with tempfile.NamedTemporaryFile(suffix='.wav', delete=False) as tmp:
            pcm = (np.clip(x, -1, 1) * 32767).astype('<i2')
            w = wave.open(tmp.name, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(t['sr'])
            w.writeframes(pcm.tobytes()); w.close()
            subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', tmp.name, '-c:a', 'libvorbis', '-q:a', '6',
                            os.path.join(outDir, name + '.ogg')], check=True)
            os.remove(tmp.name)
        lines.append('    { "%s_ogg", %d, %d, %d, %d, %.2ff },' % (name, t['midi'], t['string'], 0 if t['soft'] else 1,
                                                                    t['rr'], t['cents']))
        print('%-24s %5.1f s  %+5.1f cents' % (name, len(x) / t['sr'], t['cents']))

    with open(manifest, 'w') as f:
        f.write('''#pragma once
// Generated by tools/prepare_samples.py -- do not edit by hand.
// Source recordings: FreePats "Electric Guitar FSBS (direct)", CC0 1.0 (public domain),
// a Squier HSS Stratocaster-style guitar, bridge humbucker, recorded direct (no amp).

namespace fp::samples
{
struct SampleInfo
{
    const char* resource;   // name inside BinaryData
    int   midi;             // the note that was played
    int   string;           // 0 = low E ... 5 = high E
    int   layer;            // 0 = soft, 1 = normal
    int   roundRobin;       // which take (1..4)
    float cents;            // measured tuning error of the recording
};

inline constexpr SampleInfo kSamples[] = {
''' + '\n'.join(lines) + '''
};
} // namespace fp::samples
''')
    total = sum(os.path.getsize(p) for p in glob.glob(os.path.join(outDir, '*.ogg')))
    print('%d samples, %.1f MB' % (len(lines), total / 1e6))


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])
