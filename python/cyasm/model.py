"""The sound model while it is made: a note as partials and noise over time, with 64-bit floats and
every frame. `stored` makes of a zone what a .cyasm file holds (model_file.py).

A zone has a frame every `frame_seconds`:

* partials: partial k at k f0 sqrt(1 + B k^2), or at ratios[k - 1] f0 when they are no harmonics (a
  bar, a bell); an amplitude (sine peak; in stereo, the RMS of the two channels') per frame;
* noise: a power per Hz (one-sided; in stereo, the mean of the two channels') per band and frame;
* pitch_cents: the vibrato and the drift, against f0;
* head: the recording's first moments (its strike, breath or pluck), played as they are, the model
  coming in under them over the last `head_fade` samples, its partials set at `head_phase` there;
* or attack: what the partials miss at the start, played once, for a zone without a head;
* loop: held between these frames while the key is down (back and forth); release: where the
  recorded release begins;
* string: a plucked string played instead of the partials (string_model.py).

Stored, a zone that does not loop keeps every frame of its first 0.3 s, then one in 2 to 1 s, one
in 3 to 3 s and one in 5 after; a looped one keeps one in 2 after 0.3 s, its vibrato with it. Each
kept frame past 0.3 s holds the median of the frames it stands for: the analysis' frame-to-frame
jitter goes with it. The loop, release and last frames are kept as they are.
"""
from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from .model_file import (AMPLITUDE, HUNDREDTH, POWER, SIGNATURE, TENTH, StoredModel, StoredString, StoredZone,
                         numbers_of, read_model, sides_of, values_of, write_model)

COMPACT_FIRST_FRAMES = 30
COMPACT_STEPS = (2, 3, 5)
COMPACT_LIMITS = (100, 300)
COMPACT_SUSTAINED_STEP = 2
# A stereo row every this many frames: the image moves slowly.
STEREO_STEP = 25
BALANCE_LIMIT_DB = 40.0


def key_frames(frames: int, sustained: bool, forced: list[int]) -> np.ndarray:
    """The frames a compact zone keeps."""
    kept = {int(frame) for frame in forced if 0 <= frame < frames} | {frames - 1}
    frame = 0
    while frame < frames:
        kept.add(frame)
        if frame < COMPACT_FIRST_FRAMES:
            frame += 1
        elif sustained:
            frame += COMPACT_SUSTAINED_STEP
        elif frame < COMPACT_LIMITS[0]:
            frame += COMPACT_STEPS[0]
        elif frame < COMPACT_LIMITS[1]:
            frame += COMPACT_STEPS[1]
        else:
            frame += COMPACT_STEPS[2]
    return np.asarray(sorted(kept), dtype=np.int64)


def median_rows(table: np.ndarray, kept: np.ndarray) -> np.ndarray:
    """Each kept frame's row: past the first frames, the median of the frames it stands for; the
    last as it is, as a note ends there."""
    out = np.asarray(table, dtype=np.float64)[kept]
    for index, frame in enumerate(kept[:-1]):
        if frame >= COMPACT_FIRST_FRAMES:
            low = min(frame, (kept[index - 1] + frame) // 2 + 1)
            high = max(frame, (frame + kept[index + 1]) // 2)
            out[index] = np.median(table[low:high + 1], axis=0)
    return out


def expand_rows(rows: np.ndarray, times: np.ndarray, frames: int) -> np.ndarray:
    """Rows at key frames back to every frame, interpolated linearly per column."""
    grid = np.arange(frames, dtype=np.float64)
    rows = np.asarray(rows, dtype=np.float64)
    if rows.ndim == 1:
        return np.interp(grid, times, rows)
    out = np.empty((frames, rows.shape[1]))
    for column in range(rows.shape[1]):
        out[:, column] = np.interp(grid, times, rows[:, column])
    return out


def stereo_rows(frames: int, step: int) -> np.ndarray:
    """The frames a stereo row stands at: 0, step, 2 step... and the last."""
    return np.asarray(sorted(set(range(0, frames, step)) | {frames - 1}), dtype=np.int64)


def channel_gains(balance_db: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """A partial's left and right amplitude from its RMS, by its balance (dB of right / left)."""
    r = 10.0 ** (np.asarray(balance_db) / 20.0)
    left = np.sqrt(2.0 / (1.0 + r * r))
    return left, left * r


def noise_gains(balance_db: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """A band's left and right power from its mean, by its balance (dB of right / left power)."""
    q = 10.0 ** (np.asarray(balance_db) / 10.0)
    left = 2.0 / (1.0 + q)
    return left, left * q


def _floats(values) -> np.ndarray:
    return np.asarray(values, dtype=np.float64).astype(np.float32)


def _sixteen_bits(sound: np.ndarray) -> np.ndarray:
    """A sound rounded to 16 bits of its own peak, which a file packs without a loss."""
    sound = np.asarray(sound, dtype=np.float64)
    factor = np.float32(np.max(np.abs(sound), initial=0.0) / 32767.0)
    if factor < np.finfo(np.float32).tiny:
        return np.zeros(sound.shape, dtype=np.float32)
    return np.clip(np.round(sound / float(factor)), -32767, 32767).astype(np.float32) * factor


@dataclass
class Zone:
    root_note: int
    f0: float
    velocity: float
    frame_seconds: float
    harmonics: np.ndarray           # (frames, K) linear amplitude (RMS of the channels)
    noise_edges: np.ndarray         # (B + 1,) Hz
    noise: np.ndarray               # (frames, B) power per Hz (mean of the channels)
    pitch_cents: np.ndarray         # (frames,)
    inharmonicity: float = 0.0
    gain: float = 1.0
    attack: np.ndarray | None = None
    attack_rate: int = 48000
    attack_gain: float = 1.0
    loop: tuple[int, int] | None = None
    release: int | None = None
    # Stereo: balances per frame (dB, right / left), the right's phase per partial, the noise's
    # coherence per band. None: mono.
    balance: np.ndarray | None = None          # (frames, K) dB
    phase: np.ndarray | None = None            # (K,) radians
    noise_balance: np.ndarray | None = None    # (frames, B) dB
    noise_coherence: np.ndarray | None = None  # (B,)
    # The recording's first moments: (length, channels) at head_rate, the model coming in over
    # its last head_fade samples, its partials there at head_phase (sine, first channel).
    head: np.ndarray | None = None
    head_rate: int = 48000
    head_fade: int = 0
    head_phase: np.ndarray | None = None
    # Partials that are no harmonics: each one's frequency as a ratio to f0. None: harmonics.
    ratios: np.ndarray | None = None
    # Where its attack is (seconds from its start): zones played together meet there.
    onset: float = 0.0
    # A plucked string played instead of its partials (string_model.StringModel). None: partials.
    string: object | None = None

    @property
    def frames(self) -> int:
        return int(self.harmonics.shape[0])

    @property
    def stereo(self) -> bool:
        return self.balance is not None

    def stored(self, compact: bool = True) -> StoredZone:
        """Rounded to what a file holds: a tenth of a decibel, a hundredth of a cent, 16 bits."""
        levels = numbers_of(AMPLITUDE, self.harmonics)
        powers = numbers_of(POWER, self.noise)
        cents = np.asarray(self.pitch_cents, dtype=np.float64)
        times = np.zeros(0, dtype=np.int32)
        if compact and self.frames > COMPACT_FIRST_FRAMES * 2:
            forced = list(self.loop or ()) + ([] if self.release is None else [int(self.release)])
            kept = key_frames(self.frames, self.loop is not None, forced)
            levels = np.rint(median_rows(levels, kept)).astype(np.int64)
            powers = np.rint(median_rows(powers, kept)).astype(np.int64)
            cents = median_rows(cents.reshape(-1, 1), kept)[:, 0] if self.loop is None else cents[kept]
            times = kept.astype(np.int32)
        zone = StoredZone(
            root_note=int(self.root_note), f0=float(np.float32(self.f0)), velocity=float(np.float32(self.velocity)),
            gain=float(np.float32(self.gain)), frame_seconds=float(np.float32(self.frame_seconds)),
            inharmonicity=float(np.float32(self.inharmonicity)), onset=float(np.float32(self.onset)),
            frames=self.frames, key_frames=times, noise_edges=_floats(self.noise_edges),
            harmonics=values_of(AMPLITUDE, levels), noise=values_of(POWER, powers),
            pitch_cents=values_of(HUNDREDTH, np.rint(cents * 100.0)))
        if self.ratios is not None:
            zone.ratios = _floats(self.ratios)
        if self.loop is not None:
            zone.loop_start, zone.loop_end = int(self.loop[0]), int(self.loop[1])
        if self.release is not None:
            zone.release = int(self.release)
        if self.stereo:
            rows = stereo_rows(self.frames, STEREO_STEP)
            zone.stereo_frames = rows.astype(np.int32)

            def tenths(balance):
                return np.rint(np.clip(_block_means(balance, rows), -BALANCE_LIMIT_DB, BALANCE_LIMIT_DB) * 10.0)

            if self.harmonics.shape[1]:
                zone.partial_left, zone.partial_right = sides_of(tenths(self.balance), False)
                zone.phase_cos, zone.phase_sin = _floats(np.cos(self.phase)), _floats(np.sin(self.phase))
            if self.noise.shape[1]:
                zone.noise_left, zone.noise_right = sides_of(tenths(self.noise_balance), True)
                zone.noise_coherence = np.clip(_floats(self.noise_coherence), 0.0, 1.0)
        if self.head is not None and len(self.head):
            head = _sixteen_bits(self.head).reshape(len(self.head), -1)
            zone.head_left = head[:, 0].copy()
            if head.shape[1] > 1:
                zone.head_right = head[:, 1].copy()
            zone.head_rate = float(self.head_rate)
            zone.head_fade = int(self.head_fade)
            zone.head_phase = _floats(self.head_phase if self.head_phase is not None else [])
        elif self.attack is not None and len(self.attack):
            zone.attack = _sixteen_bits(self.attack)
            zone.attack_rate = float(self.attack_rate)
            zone.attack_gain = float(np.float32(self.attack_gain))
        if self.string is not None:
            s = self.string
            zone.string = StoredString(
                *(float(np.float32(value)) for value in (s.gain, s.pole, s.zero, s.dispersion)), order=int(s.order),
                stages=int(s.stages), start=int(s.start),
                dips=[tuple(float(np.float32(value)) for value in dip) for dip in (s.dips or [])],
                excitation_db=values_of(TENTH, np.rint(np.asarray(s.excitation_db) * 10.0)),
                body_edges=_floats(s.body_edges), body_db=values_of(TENTH, np.rint(np.asarray(s.body_db) * 10.0)))
        return zone

    @staticmethod
    def from_stored(z: StoredZone) -> "Zone":
        frames = z.frames
        times = np.asarray(z.key_frames, dtype=np.float64)

        def every(rows):
            rows = np.asarray(rows, dtype=np.float64)
            return expand_rows(rows, times, frames) if len(times) else rows

        partials, bands = z.harmonics.shape[1], z.noise.shape[1]
        zone = Zone(
            root_note=z.root_note, f0=z.f0, velocity=z.velocity, frame_seconds=z.frame_seconds,
            harmonics=every(z.harmonics), noise_edges=np.asarray(z.noise_edges, dtype=np.float64), noise=every(z.noise),
            pitch_cents=every(z.pitch_cents) if len(z.pitch_cents) else np.zeros(frames),
            inharmonicity=z.inharmonicity, gain=z.gain, onset=z.onset,
            loop=(z.loop_start, z.loop_end) if z.loop_end > z.loop_start >= 0 else None,
            release=z.release if z.release >= 0 else None)
        if len(z.ratios):
            zone.ratios = np.asarray(z.ratios, dtype=np.float64)
        if len(z.attack):
            zone.attack = np.asarray(z.attack, dtype=np.float64)
            zone.attack_rate, zone.attack_gain = int(z.attack_rate), z.attack_gain
        if len(z.stereo_frames):
            rows = z.stereo_frames.astype(np.float64)

            def balance(left, right, columns, scale):
                if left is None or not left.size:
                    return np.zeros((frames, columns))
                least = 1e-6
                return expand_rows(scale * np.log10(np.maximum(right, least) / np.maximum(left, least)), rows, frames)

            zone.balance = balance(z.partial_left, z.partial_right, partials, 20.0)
            zone.phase = np.arctan2(z.phase_sin, z.phase_cos) if len(z.phase_cos) else np.zeros(partials)
            zone.noise_balance = balance(z.noise_left, z.noise_right, bands, 10.0)
            zone.noise_coherence = (np.asarray(z.noise_coherence, dtype=np.float64) if len(z.noise_coherence)
                                    else np.ones(bands))
        if len(z.head_left):
            channels = [z.head_left] + ([z.head_right] if len(z.head_right) else [])
            zone.head = np.stack(channels, axis=1).astype(np.float64)
            zone.head_rate, zone.head_fade = int(z.head_rate), z.head_fade
            zone.head_phase = np.asarray(z.head_phase, dtype=np.float64)
        if z.string is not None:
            from .string_model import StringModel  # noqa: PLC0415
            s = z.string
            zone.string = StringModel(gain=s.gain, pole=s.pole, zero=s.zero, order=s.order, dispersion=s.dispersion,
                                      stages=s.stages, start=s.start, dips=list(s.dips),
                                      excitation_db=np.asarray(s.excitation_db, dtype=np.float64),
                                      body_edges=np.asarray(s.body_edges, dtype=np.float64),
                                      body_db=np.asarray(s.body_db, dtype=np.float64))
        return zone


def _block_means(table: np.ndarray, rows: np.ndarray) -> np.ndarray:
    """Each stereo row: the mean of the frames around it (half a step either side)."""
    out = np.empty((len(rows), table.shape[1]))
    for index, frame in enumerate(rows):
        low = 0 if index == 0 else (rows[index - 1] + frame) // 2 + 1
        high = table.shape[0] - 1 if index == len(rows) - 1 else (frame + rows[index + 1]) // 2
        out[index] = np.mean(table[low:high + 1], axis=0)
    return out


@dataclass
class SoundModel:
    name: str
    zones: list[Zone]
    origin: str = ""                # Where the sound comes from: its recordings, its author.
    licence: str = ""               # Of the sound. Empty: unknown.
    notes: dict = field(default_factory=dict)  # What the analysis found. Not in the file.

    def stored(self, compact: bool = True) -> StoredModel:
        return StoredModel(self.name, self.origin, self.licence, [zone.stored(compact) for zone in self.zones])

    def save(self, path: str | Path, compact: bool = True) -> int:
        """Writes a .cyasm file and gives its size."""
        return write_model(path, self.stored(compact))

    @staticmethod
    def load(path: str | Path) -> "SoundModel":
        """A .cyasm file, or a .cysound one of CyDaw."""
        with open(path, "rb") as file:
            start = file.read(len(SIGNATURE))
        if start.lstrip()[:1] == b"{":
            from .cysound import read_cysound  # noqa: PLC0415
            stored = read_cysound(path)
        else:
            stored = read_model(path)
        return SoundModel(stored.name, [Zone.from_stored(zone) for zone in stored.zones], stored.origin, stored.licence)
