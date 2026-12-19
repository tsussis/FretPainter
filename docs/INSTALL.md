# Installing FretPainter

Unzip the download for your computer, then copy the plugin into your system's plugin folder. Restart your DAW (or make it rescan plugins) and look for **FretPainter** under instruments.

## Windows
* Copy **FretPainter.vst3** to `C:\Program Files\Common Files\VST3\`
* **FretPainter.exe** is the standalone app; run it from anywhere.

## macOS
* Copy **FretPainter.vst3** to `~/Library/Audio/Plug-Ins/VST3/`
* Copy **FretPainter.component** (for Logic / GarageBand) to `~/Library/Audio/Plug-Ins/Components/`
* **FretPainter.app** is the standalone app.

These test builds aren't signed by Apple yet, so macOS may say the plugin "is damaged" or "can't be opened". To allow it, open **Terminal** and run each of these once:
```bash
xattr -cr ~/Library/Audio/Plug-Ins/VST3/FretPainter.vst3
```
```bash
xattr -cr ~/Library/Audio/Plug-Ins/Components/FretPainter.component
```
(`~` means your home folder. To see the Library folder in Finder, press Cmd+Shift+G and type `~/Library`.)

## Linux
* Copy **FretPainter.vst3** to `~/.vst3/`
* `FretPainter` is the standalone app (you may need to run `chmod +x FretPainter` first).

## First steps
1. Load FretPainter on an instrument track. Press play in your DAW and you'll hear the demo pattern.
2. Click **SOLO**, click on the tab to put the cursor somewhere empty, then click frets on the fretboard to draw notes.
3. Drag across a string to bend, along it to slide, and wiggle for vibrato.
4. Click **STRUM** to build chords and add strums.
