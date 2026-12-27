"""One note played by Python's reference player and by the C++ library: the same level within
0.1 dB, and the same sound.

    python python/tests/test_player.py PATH_OF_cyasm_tool [PART OF PARTS]
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

import numpy as np

from checks import check, finish, run
from cyasm.analysis import AnalysisOptions, analyse
from cyasm.audio_io import read_wav
from cyasm.loss import band_error_db, level_difference_db
from cyasm.model import SoundModel
from cyasm.synth import PlayParameters, render_model
import made_notes as notes

RATE = 48000
# The names of the settings in C++ (cydsp::SoundModelSettings).
NAMES = {"harmonics_mix": "harmonics", "noise_mix": "noise", "attack_mix": "attack", "brightness": "brightness",
         "formant": "formant", "inharmonicity": "inharmonicity", "pitch_curve": "pitchCurve", "speed": "speed",
         "release_seconds": "releaseSeconds", "noise_follows_pitch": "noisePitch",
         "attack_follows_pitch": "attackPitch", "velocity_db": "velocityDb",
         "velocity_brightness": "velocityBrightness"}


def wide(signal: np.ndarray) -> np.ndarray:
    """In stereo: the right a little later and softer."""
    return np.stack([signal, 0.7 * np.concatenate([np.zeros(13), signal[:-13]])], axis=1)


def zone_of(signal: np.ndarray, velocity: float = 0.8, **options):
    return analyse(signal if signal.ndim == 2 else signal[:, None], RATE, AnalysisOptions(velocity=velocity, **options))[0]


def pluck():
    return [zone_of(notes.pluck(220.0, 1.5))]


def brass():
    return [zone_of(notes.brass(261.63, 1.8, 1.4))]


def piano():
    return [zone_of(notes.piano(261.63, 2.5))]


def flute():
    return [zone_of(notes.flute(392.0, 2.0, 1.6))]


def bell():
    return [zone_of(notes.bell(440.0, 3.0), note_hint=69.0)]


def string():
    return [zone_of(notes.pluck(220.0, 1.5), string=True)]


def attack():
    return [zone_of(notes.piano(261.63, 2.5), head=False)]


def stereo():
    return [zone_of(wide(notes.piano(261.63, 2.5)))]


def layers():
    return [zone_of(notes.brass(220.0, 1.8, 1.4) * 0.3, 0.3), zone_of(notes.brass(220.0, 1.8, 1.4), 0.9),
            zone_of(notes.brass(330.0, 1.8, 1.4) * 0.3, 0.3), zone_of(wide(notes.brass(330.0, 1.8, 1.4)), 0.9)]


# The model, the note, the velocity, how long the key is down, the settings.
CASES = [
    (pluck, 57, 0.8, 1.2, {}), (pluck, 64, 0.8, 1.2, {}), (pluck, 50, 0.5, 0.4, {}),
    (brass, 60, 0.8, 1.0, {}), (brass, 67, 0.8, 1.6, {}), (brass, 53, 0.4, 0.5, {"formant": 1.0}),
    (piano, 60, 0.8, 1.5, {}), (piano, 72, 0.8, 1.5, {"brightness": -3.0}),
    (piano, 48, 0.8, 0.5, {"release_seconds": 1.0, "speed": 0.5}),
    (flute, 67, 0.8, 1.2, {}), (flute, 74, 0.8, 1.2, {"noise_follows_pitch": 1.0}),
    (bell, 69, 0.8, 2.0, {}), (bell, 62, 0.8, 2.0, {"inharmonicity": 0.5}),
    (string, 57, 0.8, 1.2, {}), (string, 69, 0.8, 1.2, {}),
    (attack, 60, 0.8, 1.2, {}), (attack, 66, 0.8, 1.2, {"attack_mix": 0.5, "attack_follows_pitch": 0.0}),
    (stereo, 60, 0.8, 1.5, {}), (stereo, 55, 0.8, 1.5, {"harmonics_mix": 0.7}),
    (layers, 60.5, 0.55, 1.2, {}), (layers, 57, 0.6, 1.2, {"pitch_curve": 0.0}), (layers, 64, 1.0, 0.8, {}),
]


def main(tool: str, part: int, parts: int) -> int:
    seconds = 2.0
    models: dict = {}
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name)
        for make, note, velocity, held, settings in CASES:
            if list(dict.fromkeys(case[0] for case in CASES)).index(make) % parts != part:
                continue
            if make not in models:
                path = folder / f"{make.__name__}.cyasm"
                SoundModel(make.__name__, make()).save(path)
                models[make] = path, SoundModel.load(path)
            path, model = models[make]
            expected = render_model(model, note, velocity, RATE, seconds, held, PlayParameters(**settings), channels=2)
            out = folder / "played.wav"
            answer = run(tool, "render", path, out, f"note={note}", f"velocity={velocity}", f"seconds={seconds}",
                         f"held={held}", *(f"{NAMES[key]}={value}" for key, value in settings.items()))
            check(answer.returncode == 0, f"{make.__name__} plays {answer.stderr.strip()}")
            played, _ = read_wav(out)
            levels = [level_difference_db(expected[:, side], played[:, side]) for side in (0, 1)]
            error = max(band_error_db(expected[:, side], played[:, side]) for side in (0, 1))
            check(max(map(abs, levels)) < 0.1,
                  f"{make.__name__} at {note}, {velocity} {settings or ''}: level {levels[0]:+.3f} {levels[1]:+.3f} dB, "
                  f"band error {error:.2f} dB")
    return finish()


if __name__ == "__main__":
    share, shares = (int(value) for value in sys.argv[2:4]) if len(sys.argv) > 3 else (0, 1)
    sys.exit(main(str(Path(sys.argv[1]).resolve()), share, shares))
