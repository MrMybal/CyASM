"""CyDaw's `.cysound` models (JSON, "cydaw-sound-model" version 1), read as they are stored: the rows
of their tables become those of a .cyasm file, without going through every frame, so no value moves.
"""
from __future__ import annotations

import base64
import json
import zlib
from pathlib import Path

import numpy as np

from .model_file import (AMPLITUDE, HUNDREDTH, POWER, TENTH, StoredModel, StoredString, StoredZone, sides_of,
                         values_of)

FORMAT = "cydaw-sound-model"
VERSION = 1


def _rows(value, rows: int, columns: int) -> np.ndarray:
    """Tenths of a decibel: a list of lists, base64 of int16 rows, or "z:" and base64 of the zlib
    stream of those rows, each as its difference from the one before (modulo 2^16)."""
    if not columns:
        return np.zeros((rows, 0), dtype=np.int64)
    if not isinstance(value, str):
        return np.rint(np.asarray(value, dtype=np.float64)).astype(np.int64).reshape(rows, columns)
    if value.startswith("z:"):
        data = np.frombuffer(zlib.decompress(base64.b64decode(value[2:])), dtype="<u2").reshape(rows, columns)
        return np.cumsum(data, axis=0, dtype=np.uint16).astype(np.int16).astype(np.int64)
    return np.frombuffer(base64.b64decode(value), dtype="<i2").astype(np.int64).reshape(rows, columns)


def _floats(value) -> np.ndarray:
    return np.asarray(value if value is not None else [], dtype=np.float64).astype(np.float32)


def _string(value: dict) -> StoredString:
    pole = min(max(float(value.get("pole", 0.0)), 0.0), 0.99)
    return StoredString(
        gain=min(float(value["gain"]), 0.999999), pole=pole, zero=min(max(float(value.get("zero", 0.0)), -0.99), pole),
        dispersion=min(max(float(value.get("dispersion", 0.0)), -0.95), 0.0),
        order=2 if int(value.get("order", 1)) >= 2 else 1, stages=int(value.get("stages", 0)),
        start=int(value.get("start", 0)),
        dips=[(float(d["hz"]), float(d["q"]), min(float(d["db"]), 0.0)) for d in value.get("dips", [])],
        excitation_db=values_of(TENTH, np.asarray(value["excitation"])), body_edges=_floats(value["bodyEdges"]),
        body_db=values_of(TENTH, np.asarray(value["body"])))


def _zone(value: dict) -> StoredZone:
    frames = int(value["frames"])
    times = value.get("frameTimes") or []
    rows = len(times) or frames
    edges = value["noise"]["edges"]
    partials = int(value["harmonics"]["count"])
    bands = max(0, len(edges) - 1)
    # An hundredth of a cent is all that these files hold.
    cents = np.rint(np.asarray(value.get("pitchCents") or [0.0] * rows, dtype=np.float64) * 100.0)
    loop = value.get("loop")
    release = value.get("release")
    zone = StoredZone(
        root_note=int(value["rootNote"]), f0=float(value["f0"]), velocity=float(value.get("velocity", 0.8)),
        gain=float(value.get("gain", 1.0)), frame_seconds=float(value["frameSeconds"]), frames=frames,
        inharmonicity=float(value.get("inharmonicity", 0.0)), onset=float(value.get("onset", 0.0)),
        key_frames=np.asarray(times, dtype=np.int32), ratios=_floats(value.get("ratios")), noise_edges=_floats(edges),
        harmonics=values_of(AMPLITUDE, _rows(value["harmonics"]["db10"], rows, partials)),
        noise=values_of(POWER, _rows(value["noise"]["db10"], rows, bands)),
        pitch_cents=values_of(HUNDREDTH, cents))
    if loop and int(loop["end"]) > int(loop["start"]):
        zone.loop_start, zone.loop_end = int(loop["start"]), int(loop["end"])
    if release is not None:
        zone.release = min(int(release), frames - 1)
    stereo = value.get("stereo")
    if stereo:
        step = int(stereo["step"])
        zone.stereo_frames = np.asarray(sorted(set(range(0, frames, step)) | {frames - 1}), dtype=np.int32)
        count = len(zone.stereo_frames)
        if partials:
            zone.partial_left, zone.partial_right = sides_of(_rows(stereo["balance"], count, partials), False)
            phase = _floats(stereo["phase"])
            zone.phase_cos, zone.phase_sin = np.cos(phase), np.sin(phase)
        if bands:
            zone.noise_left, zone.noise_right = sides_of(_rows(stereo["noiseBalance"], count, bands), True)
            zone.noise_coherence = np.clip(_floats(stereo["noiseCoherence"]), 0.0, 1.0)
    head = value.get("head")
    attack = value.get("attack")
    if head:
        samples = np.frombuffer(base64.b64decode(head["int16"]), dtype="<i2").reshape(-1, int(head["channels"]))
        samples = samples.astype(np.float32) * np.float32(head["gain"])
        zone.head_left = samples[:, 0].copy()
        if samples.shape[1] > 1:
            zone.head_right = samples[:, 1].copy()
        zone.head_rate = float(head["rate"])
        zone.head_fade = min(max(int(head["fade"]), 1), len(samples) // 2)
        zone.head_phase = _floats(head["phase"])
    if attack:
        zone.attack = np.frombuffer(base64.b64decode(attack["float32"]), dtype="<f4").astype(np.float32)
        zone.attack_rate = float(attack["rate"])
        zone.attack_gain = float(attack.get("gain", 1.0))
    if value.get("string"):
        zone.string = _string(value["string"])
    return zone


def read_cysound(path: str | Path, licence: str = "", origin: str | None = None) -> StoredModel:
    """A .cysound file does not say the licence of its sound: "" means unknown. Its origin, unless
    given, is the names of its recordings."""
    value = json.loads(Path(path).read_text(encoding="utf-8"))
    if value.get("format") != FORMAT:
        raise ValueError(f"{path}: not a {FORMAT} file")
    if int(value.get("version", 0)) != VERSION:
        raise ValueError(f"{path}: version {value.get('version')} is unknown")
    if origin is None:
        # Names, not the folders of the computer they were on.
        origin = "\n".join(str(source).replace("\\", "/").rsplit("/", 1)[-1] for source in value.get("source", []))
    return StoredModel(str(value.get("name", "")), origin, licence, [_zone(zone) for zone in value["zones"]])
