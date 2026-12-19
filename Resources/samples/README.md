# Recorded guitar samples

These are the recordings FretPainter plays in **Sampled** mode.

* **Source:** FreePats "Electric Guitar FSBS (direct)", version 2022-09-11 (https://github.com/freepats/electric-guitar-FSBS-direct, http://freepats.zenvoid.org/).
* **Licence:** Creative Commons CC0 1.0, a public-domain dedication. They may be used, changed and sold freely, with no credit required. We credit FreePats anyway, with thanks.
* **What was recorded:** a Squier HSS Stratocaster-style guitar, bridge humbucker, plugged straight into an audio interface (no amp). Each note was recorded on one string, at 2 dynamics (soft and normal), with up to 4 takes.

`tools/prepare_samples.py` turned the original 24-bit WAV files into these files:
* trimmed the silence and the long tails,
* measured each note's tuning,
* evened out the loudness,
* encoded them as Ogg Vorbis.

It also writes `Source/dsp/SampleManifest.h`.
