---
id: first-note
title: Make your first model
description: Create an A at 440 Hz, transpose it by three semitones and compare two players.
section: Getting started
order: 2
parent: overview
revision: 1
---

This walkthrough runs in PowerShell from the CyASM source directory. Use an empty working location for the example files or choose fresh filenames. You can use your own isolated A4 in place of `reed.wav`.

## Prepare Python {#python}

Use Python 3.10 or later. Installation in this environment includes NumPy. The last command lists `analyse`, `render`, `evaluate` and `convert`.

```powershell
python -m venv .venv
.venv\Scripts\python -m pip install -e python
.venv\Scripts\python -m cyasm --help
```

## Create the recording {#recording}

If you have no recording, [build the example](doc:integration#build) first. Its 24 partials and a little breath noise produce a 1.6 second stereo note. Skip the first command if you have your own WAV.

```powershell
build\validation\Release\cyasm_play_note.exe reed.wav
.venv\Scripts\python -m cyasm analyse reed.wav --note 69 --name Reed --out reed.cyasm
```

The final JSON line should contain `"done": true` and one entry in `zones`. Check that `note` is 69 and `f0` is near 440 Hz. The model now lives in `reed.cyasm`.

## Transpose and listen {#listen}

```powershell
.venv\Scripts\python -m cyasm render reed.cyasm --note 72 --held 1 --seconds 2 --out c5.wav
.venv\Scripts\python -m cyasm evaluate reed.cyasm reed.wav
```

Open `c5.wav`. You should hear a higher note, released after one second, in a two-second file. The second command [compares the original pitch](doc:compare#scores) with the input recording. It does not evaluate the transposed WAV.

## Check the C++ player {#native}

With the example tools built, read the very same model and produce another WAV.

```powershell
build\validation\Release\cyasm_tool.exe check reed.cyasm
build\validation\Release\cyasm_tool.exe render reed.cyasm live.wav note=72 held=1 seconds=2
```

Check that the tool reports one zone. Listen to `live.wav` alongside `c5.wav` at a comfortable level. Both should play MIDI 72. The two players can differ in noise and level.
