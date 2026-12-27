"""One recorded note into the zone that plays it best.

1. the analysis (harmonics + noise + head; free ratios already when the partials are far from
   harmonic, a plucked string fitted when asked);
2. harmonics or free ratios: unless the partials are plainly harmonic, both are tried and the closer
   kept. The spectrum alone does not tell a vibrato, which smears its peaks, from a bell;
3. a plucked string kept when asked ("string"), or ("auto") when it plays within 0.5 dB of the
   partials (it transposes as a string does);
4. the refinement (PyTorch), when asked, on the partials (a string is played, not its partials).

Each step is judged by `fit`: the model rendered at the note and compared with the recording, over
its first seconds.
"""
from __future__ import annotations

from typing import Callable

import numpy as np

FIT_SECONDS = 10.0


def fit(zone, report: dict, audio: np.ndarray, rate: int, limit_seconds: float | None = None) -> dict:
    """How close the model plays to the note it came from: the spectral loss, the level and the
    third-octave band error of its rendering against the recording (its first `limit_seconds`)."""
    from .audio_io import from_onset, mono, resample  # noqa: PLC0415
    from .loss import band_error_db, level_difference_db, spectral_loss  # noqa: PLC0415
    from .synth import render  # noqa: PLC0415

    source = from_onset(resample(mono(audio), rate, 48000), 48000)
    held = zone.release * zone.frame_seconds if zone.release is not None else None
    seconds = report["seconds"] if limit_seconds is None else min(report["seconds"], limit_seconds)
    played = render(zone, zone.root_note + report["cents"] / 100.0, zone.velocity, 48000, seconds, held)
    return {"spectralLoss": round(spectral_loss(source[:len(played)], played), 4),
            "levelDb": round(level_difference_db(source[:len(played)], played), 2),
            "bandErrorDb": round(band_error_db(source[:len(played)], played), 2)}


def best_zone(audio: np.ndarray, rate: int, options, kind: str = "auto", refine: bool = False, device: str = "auto",
              steps: int | None = None, progress: Callable[[float, str], None] | None = None,
              limit_seconds: float | None = FIT_SECONDS, refine_seconds: float | None = None):
    """The zone for one recorded note and its report (with `kind`: "partials", "string" or "auto")."""
    from .analysis import analyse  # noqa: PLC0415

    options.string = kind != "partials"
    zone, report = analyse(audio, rate, options)
    # The partials first (the string, if any, set aside and tried after).
    string = zone.string
    zone.string = None
    report.update(fit(zone, report, audio, rate, limit_seconds))
    share = report.get("harmonicShare")
    if options.partials == "auto" and report["partials"] != "none" and share is not None and share < 0.99:
        options.partials = "inharmonic" if report["partials"] == "harmonic" else "harmonic"
        other, other_report = analyse(audio, rate, options)
        options.partials = "auto"
        other_string, other.string = other.string, None
        other_report.update(fit(other, other_report, audio, rate, limit_seconds))
        tried = {each["partials"]: each["bandErrorDb"] for each in (report, other_report)}
        if other_report["bandErrorDb"] < report["bandErrorDb"]:
            zone, report, string = other, other_report, other_string
        report["tried"] = tried
    if string is not None and kind != "partials":
        partial_fit = dict(report)
        zone.string = string
        string_fit = fit(zone, report, audio, rate, limit_seconds)
        if kind == "string" or string_fit["bandErrorDb"] <= partial_fit["bandErrorDb"] + 0.5:
            report.update(string_fit)
            report["kind"] = "string"
            report["partialsBandErrorDb"] = partial_fit["bandErrorDb"]
        else:
            zone.string = None
            report["stringBandErrorDb"] = string_fit["bandErrorDb"]
    report.setdefault("kind", "partials")
    if refine and zone.string is not None:
        report["refine"] = {"skipped": "a string is played, not its partials"}
    elif refine:
        from .refine import refine as refine_zone  # noqa: PLC0415
        report["refine"] = refine_zone(zone, audio, rate, device=device, steps=steps or 300,
                                       progress=progress or (lambda fraction, message: None), max_seconds=refine_seconds)
        report.update(fit(zone, report, audio, rate, limit_seconds))
    return zone, report


def zone_of(take: dict, options: dict, choices: dict, progress=None) -> tuple:
    """The zone and the report of one note of the `analyse` command. Here and not in __main__, that
    the processes working side by side do not have."""
    from .analysis import AnalysisOptions  # noqa: PLC0415
    zone, report = best_zone(take["audio"], take["rate"],
                             AnalysisOptions(note_hint=take["note"], velocity=take["velocity"], **options),
                             progress=progress, **choices)
    report["file"] = str(take["file"])
    if "at" in take:
        report["atSeconds"] = take["at"]
    return zone, report
