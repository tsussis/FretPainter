# FretPainter

**Draw guitar parts on a virtual fretboard and hear them played back with bends, slides, vibrato, hammer-ons and strums.**

FretPainter is a guitar instrument plugin (VST3 / AU / Standalone). Instead of programming guitar note by note in a piano roll, you *draw* the part on a fretboard the way a guitarist thinks about it, and the plugin plays it in time with your DAW.

![Solo mode](docs/images/solo-mode.png)

🎧 [Listen to the built-in demo pattern](docs/demo.mp3)

---

## What it does

### Solo mode: draw a lead line
| Do this on the fretboard | You get |
|---|---|
| **Click** a fret | a note at the cursor (you hear it straight away), and the cursor moves on |
| **Drag across** the string (up/down) | a **bend**. Drag further for bigger bends (1/4, 1/2, full, 1 1/2). Drag out and back for **bend + release** |
| **Drag along** the string | a **slide** to that fret |
| **Wiggle** the mouse | **vibrato** (more wiggles = wider) |
| **Shift + click** | add a note *without* moving the cursor (double-stops) |
| **Right-click** a note | every technique: bends, pre-bends, vibrato, slides, hammer-on / pull-off, palm mute, harmonics, dead notes |

The buttons under the fretboard apply techniques to the selected note too. Turn on **Scale** to see the notes of a key on the neck (red dots are the root), like a scale chart.

### Strum mode: chords and rhythm
![Strum mode](docs/images/strum-mode.png)

* Pick a chord from the list, or **click frets** to build any shape (click left of the nut to toggle open / muted strings, drag down one fret to make a barre). The chord name is detected for you.
* Add **Down**, **Up** or **Chuck** (muted) strums at the cursor, or choose a **strum pattern** and click **Fill bar**.
* **Speed** sets how fast the pick crosses the strings; **P.M.** palm-mutes.

### The tab timeline
The top half shows everything as guitar tab, with bend arrows, vibrato squiggles, slides and hammer-on arcs drawn in.
* Click empty space to move the **cursor** (where the next note goes); the arrow keys move it too.
* Drag notes to move them, or drag their right edge to change length. Double-click to add.
* Mouse wheel scrolls, Ctrl/Cmd + wheel zooms.
* Select a note and **type a number** to change its fret; **up/down** moves it to another string.
* **Delete** removes, **Ctrl/Cmd+Z** undoes, **Space** plays or stops the preview.

### Playback
* Inside a DAW the pattern follows the DAW's transport and tempo, and loops every 1–16 bars.
* You can also **play it live from a MIDI keyboard**: notes go to the string a guitarist would use, the pitch wheel bends, and the mod wheel adds vibrato.
* Amp section: Gain, Bass, Mids, Treble, Echo (tempo-synced), Reverb, Master, plus pick tone, sustain and **Humanize** (tiny timing and velocity variations so it doesn't sound robotic). All knobs can be automated from the DAW.
* **Sound** menu: real recorded notes (Sampled) or the pure physical model (Modelled).
* **Guitar** and **Pickup** menus: choose one of four modelled electric guitars and its pickup-selector position (see below).

![Playing](docs/images/playing.png)

---

## DAW support

| DAW | Format | Status |
|---|---|---|
| Ableton Live, FL Studio, Cubase, Studio One, Reaper, Bitwig, Cakewalk | VST3 | ✅ built automatically |
| Logic Pro, GarageBand | AU | ✅ built automatically (macOS) |
| Pro Tools | AAX | ⏳ needs an Avid developer account and signing (see roadmap) |
| No DAW | Standalone app | ✅ |

**Download:** open the [Actions tab](../../actions), click the newest green run, and download the zip for your system from **Artifacts**. Install steps are in [docs/INSTALL.md](docs/INSTALL.md).

---

## How the sound works

FretPainter has two sound engines; pick one in the **Sound** menu.

**Sampled (default): real recordings.** Every note you hear is a real electric guitar note, recorded straight from the guitar (no amp). The set covers each string at two dynamics, with up to four takes of every note, so repeated notes never sound copy-pasted. FretPainter picks the take that a guitarist would actually play:
* it uses the same string where possible,
* soft or normal picking follows the velocity,
* it never plays the same take twice in a row.

Bends, vibrato, slides and hammer-ons change the playback speed while the note keeps ringing, so they glide like a real string instead of re-triggering. Palm mutes, the Pick and Sustain knobs, release thumps and slide scrapes are all applied on top. Dead notes and harmonics use the physical model, which does those well.

The recordings come from one guitar's bridge humbucker, so FretPainter **re-voices** them for the guitar and pickup you pick:
* It undoes the recording pickup's position filter and applies the selected pickup's, recalculated for every note and fret.
* It also swaps the recording pickup's electrical resonance for the selected one's.

That is how one set of recordings becomes a neck single-coil, a Tele bridge or a humbucker. The samples are public domain (CC0) from the [FreePats](https://github.com/freepats/electric-guitar-FSBS-direct) project; see [Resources/samples](Resources/samples/README.md).

**Modelled: a pure physical model.** There are no samples here. Each of the six strings is a **physical model** (an extended Karplus-Strong string). A short "pick" burst travels around a tuned delay line, losing high frequencies each pass the way a real string does. Bends, slides and vibrato change the string's length while it vibrates, so they glide naturally instead of re-triggering, and hammer-ons keep the string ringing. The signal then goes through a modelled pickup, a tube-style drive stage (oversampled), a 3-band tone stack, a speaker-cabinet filter, echo and reverb.

### The guitars

Each guitar is built from the measurements of a classic instrument: scale length, where each pickup coil sits under each string, and pickup electronics (coil inductance, resistance and capacitance, volume and tone pots, cable). Hover over the Guitar menu to see a description.

| Guitar | Modelled on | Pickup switch | Character |
|---|---|---|---|
| **S-Style '62** | early-'60s three-single-coil solid body, 25.5" scale | 5-way: Bridge, Bridge+Mid, Middle, Mid+Neck, Neck | glassy, bright; positions 2 and 4 give the hollow "quack" |
| **Single-Cut '59** | late-'50s carved-top dual-humbucker solid body, 24.75" scale | Bridge, Both, Neck | thick, warm, long sustain |
| **T-Style '52** | early-'50s slab body with a slanted bridge pickup on a steel plate, 25.5" scale | Bridge, Both, Neck | twangy, cutting bridge; dark, round neck |
| **Semi-Hollow '63** | early-'60s thinline semi-hollow with humbuckers, 24.75" scale | Bridge, Both, Neck | warm and airy, with body resonance |

The generic names are deliberate: guitar shapes and model names are trademarks, so FretPainter describes the style instead of using brand names.

What is modelled for each guitar:
* **Pickup position and coil layout.** A pickup hears the string as a "comb filter" set by its distance from the bridge, so the neck pickup is round and the bridge pickup is thin and bright. Humbuckers use two coils about 18 mm apart, and slanted pickups sit at a different spot under each string. All of this is recalculated as you move up the neck.
* **Pickup electronics.** Inductance, resistance and capacitance, plus the pots, cable and amp input, set the resonant peak that gives each pickup its voice.
* **Strings.** Real strings are slightly stiff, so their overtones are a little sharp; the stiffness grows as you fret higher. Each string vibrates in two directions at slightly different pitches, which gives the slow shimmer of a real note. A hard pick starts a note a few cents sharp, and it settles.
* **Neck and body.** Sustain and tone differ per guitar, and each neck has a "dead spot" where notes die faster. The semi-hollow adds body resonances.
* **Noises.** Pick attack, fret-hand release thumps, and the scrape of a finger sliding on a wound string.

> Honest note: the sampled engine is far more realistic than the model, but it is one recorded guitar re-voiced, not four separately recorded instruments. Commercial libraries also record every technique (real slides, hammer-ons, palm mutes) and many more takes. Its samples use about 70 MB of memory, shared between all FretPainter instances in a project.

---

## Building it yourself (optional)

You don't need to: GitHub builds it for you on every push. If you want to build locally:

1. Install **CMake** (3.22+) and a C++ compiler: **Visual Studio 2022** (Windows), **Xcode** (macOS), or `build-essential` plus the packages listed in `.github/workflows/build.yml` (Linux).
2. In a terminal, in this folder:
   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   ```
   ```bash
   cmake --build build --config Release
   ```
3. The plugins appear in `build/FretPainter_artefacts/Release/`.

JUCE (the plugin framework) is downloaded automatically the first time.

### Project layout
```
Source/
  PluginProcessor.*   the part the DAW talks to: audio, MIDI, saving/loading
  PluginEditor.*      the window that holds all the panels
  model/              the song data (notes, strums, techniques) + music theory (chords, scales)
  dsp/                the sound: StringVoice (modelled string), SampleLibrary + SampleVoice (recorded notes),
                      GuitarModels (the 4 guitars), GuitarEngine (6 strings + timing), AmpSim
  ui/                 FretboardView, TabView, ToolPanel, HeaderBar, AmpPanel, theme
Resources/samples/    the recorded guitar notes (CC0), compiled into the plugin
tools/RenderTool.cpp  developer tool: renders audio / screenshots without a DAW
tools/prepare_samples.py  turns the original recordings into Resources/samples
docs/                 install guide, git guide, screenshots, demo audio
```

---

## Roadmap ideas
- [ ] Drag the pattern out as a MIDI file / multiple patterns per song (song mode)
- [x] Sampled string layer (clean electric DI, re-voiced per guitar and pickup)
- [ ] More sample sets: recorded techniques (slides, palm mutes, hammer-ons), acoustic, nylon
- [ ] Acoustic guitar body model, 7-string and bass models
- [ ] Tapping, tremolo picking, whammy-bar dives, rakes, let-ring
- [ ] Import / export Guitar Pro and MusicXML tabs
- [ ] CLAP format, AAX (Pro Tools) once an Avid developer account is set up
- [ ] Code signing / notarization so macOS and Windows don't warn on install

## License note
FretPainter is built with [JUCE](https://juce.com). JUCE is free to use under the AGPLv3 (which means you'd share this source code too), or under a JUCE commercial licence (there's a free "Starter" tier for small revenue) if you want to sell FretPainter as closed-source. Check the current JUCE licence terms before releasing it commercially.

New to Git and GitHub? Read **[docs/GIT_GUIDE.md](docs/GIT_GUIDE.md)**.
