"""How close a rendering is to its source: the multi-scale spectral loss.

For FFT sizes 2048 .. 64: mean |S - S'| / mean |S| (spectral convergence-like,
on linear magnitudes) plus the mean |log S - log S'|; averaged over the
scales. 0 is identical; a well matched note sits under ~1.
"""
from __future__ import annotations

import numpy as np

SCALES = (2048, 1024, 512, 256, 128, 64)


def _magnitudes(signal: np.ndarray, size: int) -> np.ndarray:
    hop = size // 4
    window = np.hanning(size + 1)[:-1]
    padded = np.concatenate([signal, np.zeros(size)])
    count = max(1, (len(signal)) // hop)
    frames = np.lib.stride_tricks.sliding_window_view(padded, size)[np.arange(count) * hop]
    return np.abs(np.fft.rfft(frames * window, axis=1))


def spectral_loss(reference: np.ndarray, candidate: np.ndarray) -> float:
    length = min(len(reference), len(candidate))
    reference = reference[:length]
    candidate = candidate[:length]
    total = 0.0
    for size in SCALES:
        a = _magnitudes(reference, size)
        b = _magnitudes(candidate, size)
        linear = np.mean(np.abs(a - b)) / max(np.mean(a), 1e-12)
        logarithmic = np.mean(np.abs(np.log(a + 1e-5) - np.log(b + 1e-5)))
        total += linear + logarithmic
    return float(total / len(SCALES))


def level_difference_db(reference: np.ndarray, candidate: np.ndarray) -> float:
    rms = lambda x: np.sqrt(np.mean(x ** 2)) if len(x) else 0.0
    return float(20.0 * np.log10(max(rms(candidate), 1e-12) / max(rms(reference), 1e-12)))


def _band_levels(signal: np.ndarray, rate: int) -> np.ndarray:
    """Third-octave band levels in dB, every 20 ms: (moments, bands)."""
    size = 2048
    hop = int(0.02 * rate)
    edges = 25.0 * 2.0 ** (np.arange(0, 31) / 3.0)
    edges = edges[edges < 0.45 * rate]
    band_of = np.searchsorted(edges, np.fft.rfftfreq(size, 1.0 / rate)) - 1
    padded = np.concatenate([signal, np.zeros(size)])
    count = max(1, len(signal) // hop)
    frames = np.lib.stride_tricks.sliding_window_view(padded, size)[np.arange(count) * hop]
    power = np.abs(np.fft.rfft(frames * np.hanning(size + 1)[:-1], axis=1)) ** 2
    bands = np.stack([power[:, band_of == band].sum(axis=1) for band in range(len(edges) - 1)], axis=1)
    return 10.0 * np.log10(bands + 1e-12)


def band_error_db(reference: np.ndarray, candidate: np.ndarray, rate: int = 48000) -> float:
    """The mean distance in dB between third-octave band levels, every 20 ms,
    where the reference is within 60 dB of its loudest: how far off it sounds."""
    length = min(len(reference), len(candidate))
    a = _band_levels(reference[:length], rate)
    b = _band_levels(candidate[:length], rate)
    audible = a > a.max() - 60.0
    return float(np.mean(np.abs(a - b)[audible])) if np.any(audible) else 0.0


def timbre_error_db(reference: np.ndarray, candidate: np.ndarray, rate: int = 48000) -> float:
    """As band_error_db, the levels taken over the whole note, within 40 dB of the loudest band: its
    timbre, without what differs from one moment to the next (vibrato, noise, beats)."""
    length = min(len(reference), len(candidate))
    a, b = (10.0 * np.log10(np.mean(10.0 ** (_band_levels(signal[:length], rate) / 10.0), axis=0))
            for signal in (reference, candidate))
    audible = a > a.max() - 40.0
    return float(np.mean(np.abs(a - b)[audible]))
