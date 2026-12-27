"""The .cyasm file: a sound model as the C++ player reads it (docs/Format.fr.md).

`StoredZone` has the fields of cydsp::SoundModelZone, with the same float32 values. `write_model`
gives the same bytes as cyasm::writeModel (src/ModelFile.cpp) for the same model; both keep a table
as whole numbers only when that loses nothing.
"""
from __future__ import annotations

import struct
import zlib
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

SIGNATURE = b"\x89CyASM\r\n"
VERSION = 1
HEADER_BYTES = 24
BLOCK_ROWS = 8
HIGHEST_ORDER = 3

RAW, AMPLITUDE, POWER, HUNDREDTH, TENTH, SIDES, SCALED = range(7)
SILENT_AMPLITUDE = -1200
SILENT_POWER = -2000
_RANGES = {AMPLITUDE: (SILENT_AMPLITUDE, 1200), POWER: (SILENT_POWER, 600), SIDES: (-1200, 1200),
           HUNDREDTH: (-(1 << 24), 1 << 24), TENTH: (-(1 << 24), 1 << 24), SCALED: (-(1 << 24), 1 << 24)}


class ModelFileError(ValueError):
    """Why a file is not a model that can be read."""


def _empty() -> np.ndarray:
    return np.zeros(0, dtype=np.float32)


def _no_frames() -> np.ndarray:
    return np.zeros(0, dtype=np.int32)


@dataclass
class StoredString:
    gain: float
    pole: float
    zero: float
    dispersion: float
    order: int
    stages: int
    start: int
    dips: list[tuple[float, float, float]]
    excitation_db: np.ndarray
    body_edges: np.ndarray
    body_db: np.ndarray


@dataclass
class StoredZone:
    root_note: int
    f0: float
    velocity: float
    frames: int
    harmonics: np.ndarray                                    # (rows, partials) amplitudes
    noise: np.ndarray                                        # (rows, bands) powers per Hz
    noise_edges: np.ndarray
    gain: float = 1.0
    frame_seconds: float = 0.01
    inharmonicity: float = 0.0
    onset: float = 0.0
    loop_start: int = -1
    loop_end: int = -1
    release: int = -1
    key_frames: np.ndarray = field(default_factory=_no_frames)
    ratios: np.ndarray = field(default_factory=_empty)
    pitch_cents: np.ndarray = field(default_factory=_empty)
    stereo_frames: np.ndarray = field(default_factory=_no_frames)
    partial_left: np.ndarray | None = None                   # (stereo rows, partials)
    partial_right: np.ndarray | None = None
    phase_cos: np.ndarray = field(default_factory=_empty)
    phase_sin: np.ndarray = field(default_factory=_empty)
    noise_left: np.ndarray | None = None                     # (stereo rows, bands)
    noise_right: np.ndarray | None = None
    noise_coherence: np.ndarray = field(default_factory=_empty)
    head_left: np.ndarray = field(default_factory=_empty)
    head_right: np.ndarray = field(default_factory=_empty)
    head_rate: float = 48000.0
    head_fade: int = 0
    head_phase: np.ndarray = field(default_factory=_empty)
    attack: np.ndarray = field(default_factory=_empty)
    attack_rate: float = 48000.0
    attack_gain: float = 1.0
    string: StoredString | None = None

    @property
    def rows(self) -> int:
        return len(self.key_frames) or self.frames


@dataclass
class StoredModel:
    name: str
    origin: str
    licence: str
    zones: list[StoredZone]


# ---- Whole numbers and what they stand for

def _table_of(unit: int) -> np.ndarray:
    low, high = _RANGES[unit]
    numbers = np.arange(low, high + 1, dtype=np.float64)
    values = (10.0 ** (numbers / (200.0 if unit == AMPLITUDE else 100.0))).astype(np.float32)
    values[0] = 0.0
    return values


_TABLES = {AMPLITUDE: _table_of(AMPLITUDE), POWER: _table_of(POWER)}


def values_of(unit: int, numbers: np.ndarray) -> np.ndarray:
    """The float32 values of whole numbers; those under the silence of amplitudes and powers are it."""
    numbers = np.asarray(numbers, dtype=np.int64)
    if unit in _TABLES:
        low, high = _RANGES[unit]
        if numbers.size and numbers.max() > high:
            raise ModelFileError("a level is too high")
        return _TABLES[unit][np.maximum(numbers, low) - low]
    return (numbers / (100.0 if unit == HUNDREDTH else 10.0)).astype(np.float32)


def numbers_of(unit: int, values: np.ndarray) -> np.ndarray:
    values = np.asarray(values, dtype=np.float64)
    low, high = _RANGES[unit]
    if unit in _TABLES:
        scale = 200.0 if unit == AMPLITUDE else 100.0
        numbers = np.where(values > 0, scale * np.log10(np.where(values > 0, values, 1.0)), low)
    else:
        numbers = values * (100.0 if unit == HUNDREDTH else 10.0)
    return np.rint(np.clip(numbers, low, high)).astype(np.int64)


def sides_of(numbers: np.ndarray, powers: bool) -> tuple[np.ndarray, np.ndarray]:
    """The gains of both sides, from tenths of a decibel of the right one over the left one."""
    ratio = 10.0 ** (np.asarray(numbers, dtype=np.float64) / (100.0 if powers else 200.0))
    left = 2.0 / (1.0 + ratio) if powers else np.sqrt(2.0 / (1.0 + ratio * ratio))
    return left.astype(np.float32), (left * ratio).astype(np.float32)


# ---- Bits: the least significant first

def _put_bits(values: np.ndarray, widths: np.ndarray) -> bytes:
    offsets = np.concatenate([[0], np.cumsum(widths)])
    bits = np.zeros(int(offsets[-1]), dtype=np.uint8)
    for bit in range(int(widths.max()) if len(widths) else 0):
        inside = widths > bit
        bits[offsets[:-1][inside] + bit] = (values[inside] >> np.uint32(bit)) & np.uint32(1)
    return np.packbits(bits, bitorder="little").tobytes()


def _get_bits(data: bytes, widths: np.ndarray) -> np.ndarray:
    offsets = np.concatenate([[0], np.cumsum(widths)])
    bits = np.unpackbits(np.frombuffer(data, dtype=np.uint8), bitorder="little").astype(np.uint32)
    values = np.zeros(len(widths), dtype=np.uint32)
    for bit in range(int(widths.max()) if len(widths) else 0):
        inside = widths > bit
        values[inside] |= bits[offsets[:-1][inside] + bit] << np.uint32(bit)
    return values


def _in_blocks(cells: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Cells in the order of the file (block, column, row), and which are in the table."""
    rows, columns = cells.shape
    blocks = -(-rows // BLOCK_ROWS)
    whole = np.zeros((blocks * BLOCK_ROWS, columns), dtype=np.uint32)
    whole[:rows] = cells
    inside = np.zeros_like(whole, dtype=bool)
    inside[:rows] = True
    shape = (blocks, BLOCK_ROWS, columns)
    return whole.reshape(shape).transpose(0, 2, 1), inside.reshape(shape).transpose(0, 2, 1)


def pack(cells: np.ndarray) -> bytes:
    """Whole numbers (rows, columns), each column predicted from its former rows."""
    if not cells.size:
        return b""
    left = np.asarray(cells, dtype=np.int64).astype(np.uint32)
    best = None
    for order in range(HIGHEST_ORDER + 1):
        if order:
            left = np.concatenate([left[:1], left[1:] - left[:-1]])
        folded = (left << np.uint32(1)) ^ (np.uint32(0) - (left >> np.uint32(31)))
        values, inside = _in_blocks(folded)
        widths = np.frexp(values.max(axis=2).astype(np.float64))[1].astype(np.int64)
        written = np.minimum(widths, 31)
        widths = np.where(written == 31, 32, written)
        bits = int((widths * inside.sum(axis=2)).sum())
        if best is None or bits < best[0]:
            each = np.repeat(widths.ravel(), BLOCK_ROWS)[inside.ravel()]
            best = (bits, order, written.ravel(), values.ravel()[inside.ravel()], each)
    _, order, written, values, each = best
    return bytes([order]) + _put_bits(written.astype(np.uint32), np.full(len(written), 5)) + _put_bits(values, each)


class _Reader:
    def __init__(self, data: bytes):
        self.data = data
        self.at = 0

    def take(self, count: int) -> bytes:
        if count > len(self.data) - self.at:
            raise ModelFileError("a table is longer than the file")
        self.at += count
        return self.data[self.at - count:self.at]

    def numbers(self, layout: str) -> tuple:
        return struct.unpack("<" + layout, self.take(struct.calcsize("<" + layout)))

    def count(self, most: int = 1 << 26) -> int:
        count = self.numbers("I")[0]
        if count > most:
            raise ModelFileError("a count is too large")
        return count

    def flag(self) -> bool:
        value = self.numbers("B")[0]
        if value > 1:
            raise ModelFileError("a flag is neither 0 nor 1")
        return bool(value)

    def text(self) -> str:
        return self.take(self.numbers("I")[0]).decode("utf-8")

    def floats(self, count: int) -> np.ndarray:
        return np.frombuffer(self.take(4 * count), dtype="<f4").astype(np.float32)

    def list(self) -> np.ndarray:
        return self.floats(self.numbers("I")[0])

    def packed(self, rows: int, columns: int) -> np.ndarray:
        if not rows or not columns:
            return np.zeros((rows, columns), dtype=np.int64)
        order = self.numbers("B")[0]
        if order > HIGHEST_ORDER:
            raise ModelFileError("an unknown prediction")
        blocks = -(-rows // BLOCK_ROWS)
        fields = blocks * columns
        written = _get_bits(self.take((fields * 5 + 7) // 8), np.full(fields, 5))
        widths = np.where(written == 31, 32, written).astype(np.int64)
        _, inside = _in_blocks(np.zeros((rows, columns), dtype=np.uint32))
        each = np.repeat(widths, BLOCK_ROWS)[inside.ravel()]
        folded = _get_bits(self.take((int(each.sum()) + 7) // 8), each)
        whole = np.zeros(inside.size, dtype=np.uint32)
        whole[inside.ravel()] = (folded >> np.uint32(1)) ^ (np.uint32(0) - (folded & np.uint32(1)))
        cells = whole.reshape(blocks, columns, BLOCK_ROWS).transpose(0, 2, 1).reshape(-1, columns)[:rows]
        for _ in range(order):
            cells = np.cumsum(cells, axis=0, dtype=np.uint32)
        return cells.astype(np.int32).astype(np.int64)

    def frames(self) -> np.ndarray:
        return self.packed(self.count(), 1)[:, 0].astype(np.int32)

    def raw(self, other: int) -> bool:
        unit = self.numbers("B")[0]
        if unit not in (RAW, other):
            raise ModelFileError("an unknown unit")
        return unit == RAW

    def within(self, cells: np.ndarray, unit: int) -> np.ndarray:
        low, high = _RANGES[unit]
        if cells.size and (cells.min() < low or cells.max() > high):
            raise ModelFileError("a number is out of its range")
        return cells

    def table(self, rows: int, columns: int, unit: int) -> np.ndarray:
        if self.raw(unit):
            return self.floats(rows * columns).reshape(rows, columns)
        return values_of(unit, self.within(self.packed(rows, columns), unit))

    def sides(self, rows: int, columns: int, powers: bool) -> tuple[np.ndarray, np.ndarray]:
        if self.raw(SIDES):
            return self.floats(rows * columns).reshape(rows, columns), self.floats(rows * columns).reshape(rows, columns)
        return sides_of(self.within(self.packed(rows, columns), SIDES), powers)

    def sound(self, frames: int, channels: int) -> list[np.ndarray]:
        if self.raw(SCALED):
            return [self.floats(frames) for _ in range(channels)]
        factor = np.float32(self.numbers("f")[0])
        cells = self.within(self.packed(frames, channels), SCALED).astype(np.float32) * factor
        return [cells[:, channel].copy() for channel in range(channels)]


class _Writer:
    def __init__(self, rounded: bool):
        self.parts: list[bytes] = []
        self.rounded = rounded

    def numbers(self, layout: str, *values) -> None:
        self.parts.append(struct.pack("<" + layout, *values))

    def text(self, value: str) -> None:
        data = value.encode("utf-8")
        self.numbers("I", len(data))
        self.parts.append(data)

    def floats(self, values) -> None:
        self.parts.append(np.asarray(values, dtype="<f4").tobytes())

    def list(self, values) -> None:
        self.numbers("I", len(values))
        self.floats(values)

    def packed(self, cells: np.ndarray) -> None:
        self.parts.append(pack(cells))

    def frames(self, values) -> None:
        self.numbers("I", len(values))
        self.packed(np.asarray(values, dtype=np.int64).reshape(-1, 1))

    def table(self, values: np.ndarray, unit: int) -> None:
        values = np.asarray(values, dtype=np.float32)
        cells = numbers_of(unit, values)
        if self.rounded or np.array_equal(values_of(unit, cells), values):
            self.numbers("B", unit)
            self.packed(cells.reshape(len(values), -1))
        else:
            self.numbers("B", RAW)
            self.floats(values)

    def sides(self, left: np.ndarray, right: np.ndarray, powers: bool) -> None:
        ratio = np.log10(np.maximum(right.astype(np.float64), 1e-30) / np.maximum(left.astype(np.float64), 1e-30))
        cells = np.rint(np.clip(ratio * (100.0 if powers else 200.0), *_RANGES[SIDES])).astype(np.int64)
        gains = sides_of(cells, powers)
        apart = 0.02 if self.rounded else 0.0
        if np.all(np.abs(gains[0] - left) <= apart) and np.all(np.abs(gains[1] - right) <= apart):
            self.numbers("B", SIDES)
            self.packed(cells)
        else:
            self.numbers("B", RAW)
            self.floats(left)
            self.floats(right)

    def sound(self, channels: list[np.ndarray]) -> None:
        samples = np.stack(channels, axis=1).astype(np.float32)
        guess = np.max(np.abs(samples)) / np.float32(32767)
        if guess >= np.finfo(np.float32).tiny:
            for factor in (guess, np.nextafter(guess, np.float32(0)), np.nextafter(guess, np.float32(np.inf))):
                cells = np.rint(samples.astype(np.float64) / float(factor)).astype(np.int64)
                if self.rounded or np.array_equal(cells.astype(np.float32) * factor, samples):
                    self.numbers("Bf", SCALED, float(factor))
                    self.packed(cells)
                    return
        self.numbers("B", RAW)
        for channel in channels:
            self.floats(channel)


def _write_zone(w: _Writer, z: StoredZone) -> None:
    partials = z.harmonics.shape[1]
    bands = z.noise.shape[1]
    w.numbers("i6f", z.root_note, z.f0, z.velocity, z.gain, z.frame_seconds, z.inharmonicity, z.onset)
    w.numbers("6i", z.frames, z.loop_start, z.loop_end, z.release, partials, bands)
    w.frames(z.key_frames)
    w.list(z.ratios)
    w.list(z.noise_edges)
    w.table(z.harmonics, AMPLITUDE)
    w.table(z.noise, POWER)
    w.numbers("I", len(z.pitch_cents))
    w.table(z.pitch_cents, HUNDREDTH)
    w.frames(z.stereo_frames)
    for left, right, powers, others in ((z.partial_left, z.partial_right, False, (z.phase_cos, z.phase_sin)),
                                        (z.noise_left, z.noise_right, True, (z.noise_coherence,))):
        given = left is not None and left.size > 0
        w.numbers("B", int(given))
        if given:
            w.sides(left, right, powers)
            for values in others:
                w.floats(values)
    w.numbers("I", len(z.head_left))
    if len(z.head_left):
        channels = [z.head_left] + ([z.head_right] if len(z.head_right) else [])
        w.numbers("Bfi", len(channels), z.head_rate, z.head_fade)
        w.list(z.head_phase)
        w.sound(channels)
    w.numbers("I", len(z.attack))
    if len(z.attack):
        w.numbers("2f", z.attack_rate, z.attack_gain)
        w.sound([z.attack])
    s = z.string
    w.numbers("I", len(s.excitation_db) if s else 0)
    if s:
        w.numbers("4f3i", s.gain, s.pole, s.zero, s.dispersion, s.order, s.stages, s.start)
        w.numbers("I", len(s.dips))
        for dip in s.dips:
            w.numbers("3f", *dip)
        w.table(s.excitation_db, TENTH)
        w.list(s.body_edges)
        w.numbers("I", len(s.body_db))
        w.table(s.body_db, TENTH)


def _read_zone(r: _Reader) -> StoredZone:
    root, f0, velocity, gain, frame_seconds, inharmonicity, onset = r.numbers("i6f")
    frames = r.count()
    loop_start, loop_end, release = r.numbers("3i")
    partials = r.count(1024)
    bands = r.count(4096)
    key_frames = r.frames()
    rows = len(key_frames) or frames
    z = StoredZone(root_note=root, f0=f0, velocity=velocity, gain=gain, frame_seconds=frame_seconds,
                   inharmonicity=inharmonicity, onset=onset, frames=frames, loop_start=loop_start, loop_end=loop_end,
                   release=release, key_frames=key_frames, ratios=r.list(), noise_edges=r.list(),
                   harmonics=r.table(rows, partials, AMPLITUDE), noise=r.table(rows, bands, POWER))
    z.pitch_cents = r.table(r.count(), 1, HUNDREDTH)[:, 0]
    z.stereo_frames = r.frames()
    if r.flag():
        z.partial_left, z.partial_right = r.sides(len(z.stereo_frames), partials, False)
        z.phase_cos = r.floats(partials)
        z.phase_sin = r.floats(partials)
    if r.flag():
        z.noise_left, z.noise_right = r.sides(len(z.stereo_frames), bands, True)
        z.noise_coherence = r.floats(bands)
    length = r.count()
    if length:
        channels, z.head_rate, z.head_fade = r.numbers("Bfi")
        if channels not in (1, 2):
            raise ModelFileError("a head has one or two channels")
        z.head_phase = r.list()
        sound = r.sound(length, channels)
        z.head_left = sound[0]
        if channels == 2:
            z.head_right = sound[1]
    length = r.count()
    if length:
        z.attack_rate, z.attack_gain = r.numbers("2f")
        z.attack = r.sound(length, 1)[0]
    excited = r.count(1024)
    if excited:
        gain, pole, zero, dispersion, order, stages, start = r.numbers("4f3i")
        dips = [r.numbers("3f") for _ in range(r.count(1024))]
        z.string = StoredString(gain, pole, zero, dispersion, order, stages, start, dips,
                                r.table(excited, 1, TENTH)[:, 0], r.list(), _empty())
        z.string.body_db = r.table(r.count(4096), 1, TENTH)[:, 0]
    return z


def _check(data: bytes) -> int:
    return zlib.crc32(data[HEADER_BYTES:], zlib.crc32(data[:20]))


def model_bytes(model: StoredModel, rounded: bool = False) -> bytes:
    """The bytes of a .cyasm file. `rounded`: as cyasm::ModelWriteOptions::rounded."""
    if not model.zones:
        raise ModelFileError("a model has one zone at least")
    w = _Writer(rounded)
    for text in (model.name, model.origin, model.licence):
        w.text(text)
    w.numbers("I", len(model.zones))
    for zone in model.zones:
        _write_zone(w, zone)
    body = b"".join(w.parts)
    head = SIGNATURE + struct.pack("<IQ", VERSION, HEADER_BYTES + len(body))
    return head + struct.pack("<I", zlib.crc32(body, zlib.crc32(head))) + body


def model_of_bytes(data: bytes) -> StoredModel:
    if not data or data[:8] != SIGNATURE[:len(data)]:
        raise ModelFileError("this is not a .cyasm sound model")
    if len(data) < 12:
        raise ModelFileError("this sound model is cut short")
    if struct.unpack_from("<I", data, 8)[0] != VERSION:
        raise ModelFileError("this sound model has a version that this CyASM does not know")
    if len(data) < HEADER_BYTES or len(data) < struct.unpack_from("<Q", data, 12)[0]:
        raise ModelFileError("this sound model is cut short")
    if len(data) != struct.unpack_from("<Q", data, 12)[0] or struct.unpack_from("<I", data, 20)[0] != _check(data):
        raise ModelFileError("this sound model is damaged")
    r = _Reader(data[HEADER_BYTES:])
    name, origin, licence = r.text(), r.text(), r.text()
    zones = [_read_zone(r) for _ in range(r.count())]
    if r.at != len(r.data) or not zones:
        raise ModelFileError("this sound model holds values that cannot be played")
    return StoredModel(name, origin, licence, zones)


def write_model(path: str | Path, model: StoredModel, rounded: bool = False) -> int:
    data = model_bytes(model, rounded)
    Path(path).write_bytes(data)
    return len(data)


def read_model(path: str | Path) -> StoredModel:
    try:
        return model_of_bytes(Path(path).read_bytes())
    except ModelFileError as error:
        raise ModelFileError(f"{path}: {error}") from None


def digest(zone: StoredZone) -> int:
    """The CRC-32 of every value of a zone, as `cyasm_tool digest` gives it from the C++ side."""
    z = zone
    parts = [struct.pack("<8i", z.root_note, z.frames, z.harmonics.shape[1], z.noise.shape[1], z.loop_start,
                         z.loop_end, z.release, z.head_fade),
             struct.pack("<9f", z.f0, z.velocity, z.gain, z.frame_seconds, z.inharmonicity, z.onset, z.head_rate,
                         z.attack_rate, z.attack_gain)]

    def add(values, kind="<f4"):
        values = np.zeros(0) if values is None else np.asarray(values)
        parts.append(struct.pack("<I", values.size))
        parts.append(values.astype(kind).tobytes())

    add(z.key_frames, "<i4")
    add(z.stereo_frames, "<i4")
    for values in (z.ratios, z.harmonics, z.noise_edges, z.noise, z.pitch_cents, z.partial_left, z.partial_right,
                   z.phase_cos, z.phase_sin, z.noise_left, z.noise_right, z.noise_coherence, z.head_left, z.head_right,
                   z.head_phase, z.attack):
        add(values)
    s = z.string
    add(s.excitation_db if s else None)
    if s:
        parts.append(struct.pack("<4f3i", s.gain, s.pole, s.zero, s.dispersion, s.order, s.stages, s.start))
        for dip in s.dips:
            parts.append(struct.pack("<3f", *dip))
        add(s.body_edges)
        add(s.body_db)
    return zlib.crc32(b"".join(parts))
