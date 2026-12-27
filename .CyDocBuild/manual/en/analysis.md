---
id: analysis
title: Build a model from recordings
description: Choose takes, split successive notes and resolve octave or timbre errors.
section: Python
order: 3
revision: 1
---

## Pick the takes {#takes}

Use one clearly pitched note at a time. Leave the attack and release intact. Start with a pitch every three or four semitones and reserve one recording between them for comparison. The following example uses three separate WAV files.

```powershell
.venv\Scripts\python -m cyasm analyse a3.wav c4.wav e4.wav --name Reed --out trio.cyasm --split off
.venv\Scripts\python -m cyasm evaluate trio.cyasm a3.wav c4.wav e4.wav
```

Keep the recordings in the same order for `evaluate`. Review the `zones` array before adding more takes. A note an octave too low often needs a pitch hint.

## Split one long take {#split}

- `--split auto` looks for separate notes in recordings longer than four seconds and splits when it finds at least two.
- `--split on` also examines shorter recordings. The selection can retain up to three velocity layers per pitch. Check `splits` for `notesFound` and the number of zones.
- `--split off` keeps one zone per file. Use it if a long decay is mistaken for another note.

`--note 69` supplies a MIDI pitch hint and `--velocity 0.8` sets the velocity. Each override applies to every take in the command. Reserve a fixed pitch for files of the same note.

## Shape the model {#options}

| Option | When to try it |
| --- | --- |
| `--partials inharmonic` | The modes of a bell or bar do not line up with whole multiples of its fundamental. |
| `--partials harmonic` | A sustained tone with vibrato has been classified as inharmonic. |
| `--kind string` | Try a physical string for a plucked note. Check the returned `kind`. |
| `--kind partials` | Keep partials for comparison with the string. |
| `--loop on` or `--loop off` | Listen to a long sustain or preserve a natural decay. |
| `--no-attack` | Compare the start without the separate attack component. |
| `--jobs 1` | Limit simultaneous analyses when long recordings use too much memory. |

## Optional packages {#extras}

WAV input supports 8, 16, 24 and 32-bit PCM and 32 or 64-bit floating point. For formats such as FLAC or AIFF, install the `audio` extra with `.venv\Scripts\python -m pip install -e "python[audio]"`.

The `refine` extra requires PyTorch, which can be a large download. Use `--refine --device cpu` to refine partials. Refinement processes one note at a time and skips physical strings. [Compare the result](doc:compare#scores) before replacing the previous model.
