# CyASM 0.1.0

[Français](VERSION.fr.md) · [README](README.md) · [Issues](https://github.com/MrMybal/CyASM/issues)

**In development · Windows x64 · File format 1**

## What this version includes

- Analyze separate takes or successive notes, choose harmonic or inharmonic partials,
  model plucked strings and retain stereo information.
- Render a WAV and compare the model with a recording in Python. Convert CyDaw
  `.cysound` models without a CyDaw installation.
- Read and write the same [binary format](docs/Format.fr.md) in Python and C++.
  The C++ interface takes memory buffers and leaves the destination intact on failure.
- Play several notes with sample offsets, per-note pitch, sustain and live controls.
  Replace a model for new notes or update compatible held notes.

## Requirements and limits

The analysis tools require Python 3.10+ and NumPy 1.26+. The C++ library requires
CyDSP 0.7.x. Older versions such as 0.4.7 lack `SoundModel.h`.
Windows x64 is the tested platform. Linux, macOS and ARM64 remain unverified.

- Large changes in harmonics, noise or attack can produce audible steps.
- Bells, tuned bars and notes in the highest register may need additional takes.
  Vibrato from nearby recordings can overlap between pitches.
- The [measurements](docs/Mesures.fr.md) compare signal levels and spectra.
  They do not include a listening panel or a GPU refinement benchmark.

See [implementation and provenance](docs/Etapes.fr.md) for the scope of the tests
and [CyDSP requests](CyDSPForCyASM.fr.md) for outstanding playback improvements.
