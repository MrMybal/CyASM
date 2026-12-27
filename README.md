<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Local manual</a><br>
      <a href="https://github.com/MrMybal/CyASM">GitHub</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>CyASM</strong><br><sub>Python · C++20</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>License</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.1.0</strong></a><br><strong><sub>In develop&shy;ment</sub></strong></p>
      <sub>Windows x64</sub>
    </td>
  </tr>
</table>

<h1 align="center">CyASM</h1>

**CyASM (CyAudioSyntheticModel) turns recorded notes into a playable instrument.**
Use Python to analyze a few recordings. Embed the C++20 player in an audio application to
play the resulting `.cyasm` model in real time, without running Python.

> **0.1.0 · In development**
>
> The Python tools work on their own. The C++ player requires **CyDSP 0.7.x**.
> CyDSP 0.4.7 lacks the required sound model API.
> See the [version notes and limitations](VERSION.md).

## How it works

Each recorded note becomes a zone with a pitch, velocity, attack and a time series of
partials and noise bands. Play between zones, bend one note while holding another or
change brightness without speeding up the recording.

- **Make a model** from separate WAV files or split a take containing successive notes.
- **Listen and compare** with the Python reference player. Reserve a pitch to hear how
  the instrument interpolates between the recorded notes.
- **Perform in real time** with sample-accurate events, sustain, per-note pitch and
  adjustable voice and partial limits. The audio thread allocates and frees no memory.
- **Convert** existing CyDaw `.cysound` models with `python -m cyasm convert`.

In the [fourteen-instrument comparison](docs/Mesures.fr.md), 863 MB of recordings produced
13.4 MB of models. Bells and tuned bars often need more closely spaced recordings.

---

## Installation

Get the source and open PowerShell in the project directory. The examples below use Windows x64.

```sh
git clone https://github.com/MrMybal/CyASM.git
cd CyASM
```

### Make a model with Python

Use Python 3.10 or later. Installation in the virtual environment includes NumPy 1.26 or later.

```powershell
python -m venv .venv
.venv\Scripts\python -m pip install -e python
.venv\Scripts\python -m cyasm --help
```

Record a single A at 440 Hz in `a4.wav`. These commands create a model, play it three semitones
higher for two seconds and compare the model at its original pitch with the recording.

```powershell
.venv\Scripts\python -m cyasm analyse a4.wav --note 69 --out reed.cyasm --name Reed
.venv\Scripts\python -m cyasm render reed.cyasm --note 72 --held 1 --seconds 2 --out c5.wav
.venv\Scripts\python -m cyasm evaluate reed.cyasm a4.wav
```

Each output line is a JSON object. Use `analyse --help` for options such as
`--split`, `--partials inharmonic`, `--kind string` and `--jobs`.
Install `"python[audio]"` for additional input formats or `"python[refine]"` for optional
PyTorch refinement using the same editable installation command.

### Build the C++ player

Use CMake 3.24+, Visual Studio 2022 with C++ tools and **CyDSP 0.7.x**.
Check the version in [CyDSP](https://github.com/MrMybal/CyDSP)'s `CMakeLists.txt`
before building. Place compatible sources in `../CyDSP` or set `CYASM_CYDSP_SOURCE_DIR`.
An empty value selects an installed CyDSP package.

The validation preset uses the Python environment above and builds the example tools.

```powershell
cmake --preset validation
cmake --build --preset validation --parallel
ctest --preset validation -j 6
```

Run `build\validation\Release\cyasm_play_note.exe reed.wav` to synthesize a test note
without a sample library. The `windows-x64` preset builds only the library.
Use `validation-asan` for the C++ tests under AddressSanitizer.

## Link to an application

For a target named `my_app` in a parent project with CyASM and CyDSP side by side, use

```cmake
add_subdirectory(CyASM)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

With both packages installed, replace `add_subdirectory(CyASM)` with
`find_package(CyASM 0.1.0 CONFIG REQUIRED)`.

1. Read the file in the host and pass its bytes to `cyasm::readModel`. Check the returned status.
2. On the control thread, call `prepare` with audio stopped, then `setModel`.
3. On the audio thread, pass ordered events and a mono or stereo block to `process`.
   Use `collect` on the control thread to release unused models.

See [PlayNote.cpp](examples/PlayNote.cpp) and the [audio callback guide](Documentation/Documentation.html#/en/playback/events).

---

## License

CyASM uses the [MIT license](LICENSE). Recording rights are separate. Use `--origin`
and `--licence` to record the source and terms in each model.

| Library · source | License · terms | Use |
| --- | --- | --- |
| [CyDSP 0.7.x](https://github.com/MrMybal/CyDSP) | [MIT](https://github.com/MrMybal/CyDSP/blob/main/LICENSE) | Only C++ playback dependency. See its third-party notices for enabled components. |
| [NumPy ≥ 1.26](https://github.com/numpy/numpy) | [BSD-3-Clause + notices](https://github.com/numpy/numpy/blob/main/LICENSE.txt) | Analysis and reference player. Binary builds may bundle other libraries. |
| [PyTorch ≥ 2.2](https://github.com/pytorch/pytorch) | [BSD-3-Clause + notices](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Optional refinement. |
| [SoundFile ≥ 0.12](https://github.com/bastibe/python-soundfile) | [BSD-3-Clause](https://github.com/bastibe/python-soundfile/blob/master/LICENSE) | Optional input formats. |
| [libsndfile](https://github.com/libsndfile/libsndfile) | [LGPL-2.1-or-later](https://github.com/libsndfile/libsndfile/blob/master/COPYING) | Audio decoding with SoundFile. |
| [setuptools ≥ 68](https://github.com/pypa/setuptools) | [MIT](https://github.com/pypa/setuptools/blob/main/LICENSE) | Build the Python package. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](Documentation/DocData/assets/notices/CyDoc-MIT.txt) | Offline manual and its generator. |
| [marked](https://github.com/markedjs/marked) | [MIT + notices](https://github.com/markedjs/marked/blob/v17.0.1/LICENSE.md) | Markdown compilation. |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](https://github.com/PrismJS/prism/blob/v1.30.0/LICENSE) | Syntax highlighting during generation. |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](https://github.com/evanw/esbuild/blob/v0.25.12/LICENSE.md) | Bundle the reader. |

## References

Open [Documentation.html](Documentation/Documentation.html#/en/overview) from a local copy
with the entire `Documentation/` folder intact. GitHub displays the HTML source.

- [First model](Documentation/Documentation.html#/en/first-note) · [C++ API](include/cyasm/Instrument.h) · [Model I/O](include/cyasm/ModelFile.h)
- [File format](docs/Format.fr.md) · [Measurements](docs/Mesures.fr.md) · [Implementation and provenance](docs/Etapes.fr.md) · [CyDSP requests](CyDSPForCyASM.fr.md) (in French)
- [Repository](https://github.com/MrMybal/CyASM) · [Issues](https://github.com/MrMybal/CyASM/issues)
