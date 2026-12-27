---
id: compare
title: Listen, measure and convert
description: Compare a zone with its source or test a pitch held out of the model.
section: Python
order: 4
parent: analysis
revision: 1
---

## Render a note {#render}

Use `render` to write 48 kHz floating-point WAV audio. The default is two seconds in stereo. `--held` sets the time of the key release in seconds. Leave time after it with `--seconds`. Select a single zone by its zero-based index or omit `--zone` to play the whole instrument.

For the [three-note model](doc:analysis#takes), the first command isolates the second zone. The second command compares the whole model at D4 with an unused recording of D4.

```powershell
.venv\Scripts\python -m cyasm render trio.cyasm --zone 1 --mono --out zone.wav
.venv\Scripts\python -m cyasm evaluate trio.cyasm d4.wav --note 62 --velocity 0.8
```

## Read the comparison {#scores}

Without `--note`, supply one file per zone in the original order. With `--note`, every input is compared at that pitch. Match the velocity to the reference performance.

| JSON field | How to read it |
| --- | --- |
| `levelDb` | Difference in RMS level. Positive means the rendering is louder. Aim for zero. |
| `bandErrorDb` | Average level difference across audible third-octave bands over time. Smaller is closer. |
| `spectralLoss` | Spectral distance at several time scales. Zero means matching spectra in this measure. |
| `peakDb` | Peak of a rendered file. Leave headroom before converting it to integer audio. |

Listen to the onset, sustain and release separately. A short click or two vibratos beating against each other can be easy to hear even with a small average error.

## Convert CyDaw models {#convert}

```powershell
.venv\Scripts\python -m cyasm convert bell.cysound --out bell.cyasm
.venv\Scripts\python -m cyasm convert a.cysound b.cysound --out converted
```

A single input can name its output file directly. With multiple inputs, `--out` names a directory. Choose distinct input stems to avoid overwriting a result. Conversion reads existing zones without analyzing the original recordings. Supply the correct [origin and license](doc:files#metadata) when known.
