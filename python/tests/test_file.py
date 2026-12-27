"""The .cyasm file in Python and in C++: the same values read, the same bytes written, the same
files refused. Also the conversion of CyDaw's .cysound models.

    python python/tests/test_file.py PATH_OF_cyasm_tool
"""
from __future__ import annotations

import base64
import copy
import json
import struct
import sys
import tempfile
import zlib
from pathlib import Path

import numpy as np

from checks import check, finish, run
from cyasm.cysound import read_cysound
from cyasm.model import Zone, SoundModel
from cyasm.model_file import (HEADER_BYTES, ModelFileError, StoredModel, digest, model_bytes, model_of_bytes, pack,
                              read_model, write_model, _Reader)
from cyasm.string_model import StringModel

rng = np.random.default_rng(11)


def made_zone(frames: int, partials: int, bands: int, stereo: bool, **more) -> Zone:
    fall = np.exp(-np.arange(frames) / 60.0)[:, None]
    zone = Zone(root_note=60, f0=261.7, velocity=0.7, frame_seconds=0.01,
                harmonics=fall * rng.uniform(0, 0.2, (1, partials)) * rng.uniform(0.9, 1.1, (frames, partials)),
                noise_edges=np.geomspace(40, 20000, bands + 1) if bands else np.zeros(0),
                noise=fall * rng.uniform(0, 1e-7, (frames, bands)), pitch_cents=rng.normal(0, 4, frames),
                inharmonicity=0.0003, onset=0.012)
    if stereo:
        zone.balance = rng.normal(0, 5, (frames, partials))
        zone.phase = rng.uniform(-3, 3, partials)
        zone.noise_balance = rng.normal(0, 3, (frames, bands))
        zone.noise_coherence = rng.uniform(0, 1, bands)
    for name, value in more.items():
        setattr(zone, name, value)
    return zone


def made_model() -> SoundModel:
    head = rng.normal(0, 0.1, (4000, 2))
    zones = [
        made_zone(200, 24, 8, True, head=head, head_fade=960, head_phase=rng.uniform(-3, 3, 24)),
        made_zone(150, 12, 6, False, loop=(40, 90), release=100, attack=rng.normal(0, 0.02, 700)),
        made_zone(45, 5, 0, True, ratios=np.array([1, 2.76, 5.4, 8.93, 13.3])),
        made_zone(33, 0, 10, True),
        made_zone(120, 30, 4, False, string=StringModel(
            gain=0.997, pole=0.3, zero=0.1, order=2, dispersion=-0.4, stages=2, start=5,
            excitation_db=-20 - 20 * np.log10(np.arange(1, 31)), body_edges=np.array([80.0, 300, 900, 12000]),
            body_db=np.array([2.0, -1, 0]), dips=[(420.0, 2.0, -1.0), (1900.0, 3.0, -0.5)])),
        made_zone(1, 3, 2, False), made_zone(2, 3, 2, True),
    ]
    for index, zone in enumerate(zones):
        zone.velocity = 0.3 + 0.1 * index
    return SoundModel("Été – 音", zones, "made for a test\nsecond line", "CC0 1.0")


def same_as_cpp(tool: str, folder: Path, model: StoredModel, name: str, message: str) -> None:
    path, again = folder / f"{name}.cyasm", folder / f"{name}-again.cyasm"
    write_model(path, model)
    expected = [f"{digest(zone):08x}" for zone in model.zones]
    read = run(tool, "digest", path)
    check(read.stdout.split() == expected, f"{message}: C++ reads the same values {read.stderr.strip()}")
    back = read_model(path)
    check([f"{digest(zone):08x}" for zone in back.zones] == expected
          and (back.name, back.origin, back.licence) == (model.name, model.origin, model.licence),
          f"{message}: Python reads back what it wrote")
    written = run(tool, "rewrite", path, again)
    check(written.returncode == 0 and again.read_bytes() == path.read_bytes(), f"{message}: C++ writes the same bytes")


def numbers() -> None:
    sizes = []
    for rows, columns in [(1, 1), (8, 3), (9, 3), (100, 7), (3, 40)]:
        for spread in (0, 3, 1000, 1 << 24):
            cells = np.cumsum(rng.integers(-spread, spread + 1, (rows, columns)), axis=0) if spread else np.zeros((rows, columns))
            cells = np.clip(cells, -(1 << 24), 1 << 24).astype(np.int64)
            data = pack(cells)
            reader = _Reader(data)
            sizes.append(np.array_equal(reader.packed(rows, columns), cells) and reader.at == len(data))
    check(all(sizes), f"{len(sizes)} tables of whole numbers packed and read back")


def refused(tool: str, folder: Path, model: StoredModel) -> None:
    data = model_bytes(StoredModel(model.name, model.origin, model.licence, model.zones[1:4]))
    accepted = 0
    for _ in range(400):
        damaged = bytearray(data)
        for _ in range(rng.integers(1, 4)):
            damaged[rng.integers(len(data))] ^= int(rng.integers(1, 256))
        try:
            model_of_bytes(bytes(damaged))
            accepted += bytes(damaged) != data
        except ModelFileError:
            pass
    for length in list(range(0, 40)) + [len(data) // 2, len(data) - 1]:
        try:
            model_of_bytes(data[:length])
            accepted += 1
        except ModelFileError:
            pass
    check(accepted == 0, f"damaged and cut files are refused in Python ({accepted} accepted)")

    def signed(body: bytes, version: int = 1) -> bytes:
        head = data[:8] + struct.pack("<IQ", version, HEADER_BYTES + len(body))
        return head + struct.pack("<I", zlib.crc32(body, zlib.crc32(head))) + body

    cases = {"another version": signed(data[HEADER_BYTES:], 2), "cut short": data[:-7], "longer": data + b"\0",
             "not a model": b"RIFF" + data[4:], "empty": b"",
             "a byte changed": data[:300] + bytes([data[300] ^ 1]) + data[301:]}
    for name, wrong in cases.items():
        path = folder / "wrong.cyasm"
        path.write_bytes(wrong)
        answer = run(tool, "check", path)
        said = ""
        try:
            read_model(path)
        except ModelFileError as error:
            said = str(error).split(": ", 1)[1] if ": " in str(error) else str(error)
        check(answer.returncode == 1 and "refused" in answer.stdout and said,
              f"{name}: refused by C++ ({answer.stdout.strip()}) and by Python ({said})")


def cysound(tool: str, folder: Path) -> None:
    """One file with every way CyDaw writes its rows."""
    frames, count = 40, 3
    levels = np.clip(rng.integers(-1300, -100, (frames, count)), -1200, 0)
    powers = rng.integers(-1100, -700, (frames, 2))

    def base64_rows(rows):
        return base64.b64encode(np.asarray(rows, dtype="<i2").tobytes()).decode()

    def packed_rows(rows):
        rows = np.asarray(rows, dtype=np.int64)
        deltas = np.concatenate([rows[:1], np.diff(rows, axis=0)]) & 0xFFFF
        return "z:" + base64.b64encode(zlib.compress(deltas.astype("<u2").tobytes())).decode()

    zone = {"rootNote": 57, "f0": 220.3, "velocity": 0.8, "gain": 1.0, "frameSeconds": 0.01, "frames": frames,
            "inharmonicity": 0.0002, "pitchCents": [round(float(c), 2) for c in rng.normal(0, 5, frames)],
            "harmonics": {"count": count, "db10": levels.tolist()},
            "noise": {"edges": [40.0, 1000.0, 20000.0], "db10": base64_rows(powers)}, "attack": None,
            "loop": {"start": 10, "end": 20}, "release": 25}
    other = copy.deepcopy(zone)
    kept = list(range(0, frames, 3))
    other.update(rootNote=69, f0=440.0, frameTimes=kept, loop=None, release=None, ratios=[1.0, 2.7, 5.2],
                 pitchCents=[0.25] * len(kept))
    other["harmonics"]["db10"] = packed_rows(levels[kept])
    other["noise"]["db10"] = packed_rows(powers[kept])
    other["stereo"] = {"step": 25, "balance": packed_rows(rng.integers(-400, 400, (3, count))), "phase": [0.1, -2.0, 3.0],
                       "noiseBalance": packed_rows(rng.integers(-100, 100, (3, 2))), "noiseCoherence": [0.5, 1.0]}
    head = rng.integers(-32767, 32767, (3000, 2))
    other["head"] = {"rate": 48000, "channels": 2, "length": 3000, "fade": 960, "gain": 1e-5, "int16": base64_rows(head),
                     "phase": [0.0, 1.0, 2.0]}
    path = folder / "made.cysound"
    path.write_text(json.dumps({"format": "cydaw-sound-model", "version": 1, "name": "Made",
                                "source": ["C:\\someone\\a.wav", "/home/b.wav"], "zones": [zone, other]}))
    model = read_cysound(path, "CC0 1.0")
    check(model.origin == "a.wav\nb.wav", "the names of its recordings, without their folders")
    expected = np.where(levels <= -1200, 0.0, 10.0 ** (levels / 200.0)).astype(np.float32)
    check(np.array_equal(model.zones[0].harmonics, expected)
          and np.array_equal(model.zones[1].harmonics, expected[kept])
          and np.array_equal(model.zones[1].noise, (10.0 ** (powers[kept] / 100.0)).astype(np.float32)),
          "levels are tenths of a decibel")
    left, right = model.zones[1].partial_left, model.zones[1].partial_right
    check(np.allclose((left.astype(float) ** 2 + right.astype(float) ** 2) / 2, 1.0, atol=1e-6), "both sides keep the level")
    same_as_cpp(tool, folder, model, "cysound", "a .cysound model converted")
    answer = run(sys.executable, "-m", "cyasm", "convert", path, "--out", folder / "converted.cyasm", "--licence", "CC0 1.0")
    check(answer.returncode == 0 and (folder / "converted.cyasm").read_bytes() == model_bytes(model), "the convert command")


def main(tool: str) -> int:
    import os  # noqa: PLC0415
    os.environ["PYTHONPATH"] = str(Path(__file__).resolve().parents[1])
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name)
        numbers()
        model = made_model()
        same_as_cpp(tool, folder, model.stored(), "compact", "a compact model")
        same_as_cpp(tool, folder, model.stored(compact=False), "whole", "a model with every frame")
        # Values that are not whole tenths of a decibel stay as they are.
        raw = model.stored()
        for zone in raw.zones:
            zone.harmonics = (zone.harmonics * np.float32(1.0001)).astype(np.float32)
            zone.head_left = (zone.head_left + np.float32(1e-4) * rng.normal(0, 1, len(zone.head_left)).astype(np.float32))
        same_as_cpp(tool, folder, raw, "raw", "a model of any values")
        refused(tool, folder, model.stored())
        cysound(tool, folder)
    return finish()


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(str(Path(sys.argv[1]).resolve())))
