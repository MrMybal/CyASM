"""CyASM's command line. Every line it prints is one JSON object:

    {"progress": 0.4, "message": "..."}     while it works
    {"done": true, ...}                     the result
    {"error": "..."}                        what went wrong (exit code 1)

Commands:
    analyse FILE... --out M.cyasm           recorded notes -> a sound model: one zone each; a
                                            longer recording of several notes gives a zone per note
                                            found, up to three velocity layers per pitch
        [--name N] [--origin TEXT] [--licence TEXT]
        [--note MIDI] [--velocity 0..1] [--loop on|off] [--no-attack]
        [--partials auto|harmonic|inharmonic] [--split auto|on|off]
        [--kind auto|partials|string]       a plucked note as a physical string (auto: when it
                                            plays within 0.5 dB of its partials)
        [--refine] [--device auto|cpu|cuda] [--steps N]   closer, with PyTorch
        [--jobs N]                          notes analysed at once (6 at most unless asked)
    render M.cyasm --out F.wav              the model played (by the reference player)
        [--note MIDI] [--velocity 0..1] [--seconds S] [--held S] [--zone I] [--mono]
    evaluate M.cyasm FILE...                each zone against its recording, in the same order; with
        [--note MIDI] [--velocity 0..1]     a note, the whole model against each recording
    convert M.cysound... --out M.cyasm      models of CyDaw to CyASM's; several: --out is a folder
        [--origin TEXT] [--licence TEXT]
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from concurrent.futures import ProcessPoolExecutor, as_completed
from pathlib import Path

import numpy as np

from .audio_io import from_onset, mono, read_audio, resample, write_wav
from .model import SoundModel


MOST_JOBS = 6  # A long note's spectra take a gigabyte.


def emit(**value) -> None:
    print(json.dumps(value, ensure_ascii=False), flush=True)


def progress(fraction: float, message: str) -> None:
    emit(progress=round(float(fraction), 3), message=message)


def takes_of(arguments: argparse.Namespace, files: list[Path]) -> tuple[list[dict], list[dict]]:
    """The notes to analyse: each file one note, or the notes found in a longer recording."""
    from .segment import choose_notes, detect_notes  # noqa: PLC0415
    takes, splits = [], []
    for index, file in enumerate(files):
        audio, rate = read_audio(file)
        found = []
        if arguments.split == "on" or (arguments.split == "auto" and len(audio) / rate > 4.0):
            progress(index / len(files) * 0.1, f"look for the notes in {file.name}")
            notes = detect_notes(mono(audio), rate)
            if arguments.split == "on" or len(notes) >= 2:
                found = choose_notes(notes, rate)
                splits.append({"file": str(file), "notesFound": len(notes), "zones": len(found)})
        if not found:
            takes.append({"file": file, "audio": audio, "rate": rate, "note": arguments.note,
                          "velocity": arguments.velocity})
        for note in found:
            takes.append({"file": file, "audio": audio[note.start:note.end], "rate": rate,
                          "note": arguments.note if arguments.note is not None else float(round(note.midi)),
                          "velocity": arguments.velocity if arguments.velocity is not None else note.velocity,
                          "at": round(note.start / rate, 3)})
    return takes, splits


def analyse(arguments: argparse.Namespace) -> None:
    from .align import align_partials  # noqa: PLC0415
    from .pipeline import zone_of  # noqa: PLC0415
    started = time.time()
    files = [Path(file) for file in arguments.files]
    takes, splits = takes_of(arguments, files)
    options = {"keep_attack": not arguments.no_attack, "partials": arguments.partials,
               "loop": None if arguments.loop is None else arguments.loop == "on"}
    choices = {"kind": arguments.kind, "refine": arguments.refine, "device": arguments.device, "steps": arguments.steps}

    def step(done, message):
        progress(0.1 + done / len(takes) * 0.85, message)

    def name_of(take):
        return take["file"].name + (f" @ {take['at']} s" if "at" in take else "")

    # Several notes at once. The refinement takes every core for one.
    jobs = arguments.jobs or max(1, min(MOST_JOBS, (os.cpu_count() or 2) // 2))
    jobs = 1 if arguments.refine else min(jobs, len(takes))
    step(0, f"analyse {len(takes)} notes, {jobs} at a time")
    made = [None] * len(takes)
    if jobs == 1:
        for index, take in enumerate(takes):
            step(index, f"analyse {name_of(take)}")
            made[index] = zone_of(take, options, choices, lambda fraction, message, index=index: step(
                index + 0.5 + 0.5 * fraction, message))
    else:
        with ProcessPoolExecutor(jobs) as pool:
            waiting = {pool.submit(zone_of, take, options, choices): index for index, take in enumerate(takes)}
            for done, each in enumerate(as_completed(waiting), 1):
                index = waiting[each]
                made[index] = each.result()
                step(done, f"{name_of(takes[index])} is analysed")
    zones, reports = [zone for zone, _ in made], [report for _, report in made]
    aligned = align_partials(zones)
    name = arguments.name or (files[0].stem if len(files) == 1 else files[0].resolve().parent.name)
    origin = arguments.origin if arguments.origin is not None else "\n".join(file.name for file in files)
    size = SoundModel(name, zones, origin, arguments.licence).save(arguments.out)
    emit(done=True, model=str(arguments.out), name=name, licence=arguments.licence or "unknown", bytes=size,
         seconds=round(time.time() - started, 2), zones=reports, splits=splits,
         aligned=aligned)


def render(arguments: argparse.Namespace) -> None:
    from .synth import render as render_zone, render_model  # noqa: PLC0415
    model = SoundModel.load(arguments.model)
    zone = model.zones[arguments.zone or 0]
    note = arguments.note if arguments.note is not None else zone.root_note
    velocity = arguments.velocity if arguments.velocity is not None else zone.velocity
    play, what = (render_model, model) if arguments.zone is None else (render_zone, zone)
    audio = play(what, note, velocity, 48000, arguments.seconds, arguments.held, channels=1 if arguments.mono else 2)
    write_wav(arguments.out, audio, 48000, float32=True)
    peak = np.max(np.abs(audio), initial=0.0)
    emit(done=True, out=str(arguments.out), peakDb=round(float(20 * np.log10(max(peak, 1e-12))), 2))


def evaluate(arguments: argparse.Namespace) -> None:
    from .loss import band_error_db, level_difference_db, spectral_loss  # noqa: PLC0415
    from .synth import render as render_zone, render_model  # noqa: PLC0415
    model = SoundModel.load(arguments.model)
    if arguments.note is None and len(arguments.files) != len(model.zones):
        raise ValueError(f"{len(model.zones)} zones, {len(arguments.files)} recordings: give --note to compare others")
    results = []
    for index, file in enumerate(arguments.files):
        audio, rate = read_audio(file)
        source = from_onset(resample(mono(audio), rate, 48000), 48000)
        seconds = len(source) / 48000
        if arguments.note is not None:
            played = render_model(model, arguments.note, 0.8 if arguments.velocity is None else arguments.velocity, 48000,
                                  seconds)
        else:
            zone = model.zones[index]
            held = zone.release * zone.frame_seconds if zone.release is not None else None
            played = render_zone(zone, zone.root_note, zone.velocity, 48000, seconds, held)
        results.append({"file": str(file), "spectralLoss": round(spectral_loss(source, played), 4),
                        "levelDb": round(level_difference_db(source, played), 2),
                        "bandErrorDb": round(band_error_db(source, played), 2)})
    emit(done=True, results=results)


def convert(arguments: argparse.Namespace) -> None:
    from .cysound import read_cysound  # noqa: PLC0415
    from .model_file import write_model  # noqa: PLC0415
    files = [Path(file) for file in arguments.files]
    out = Path(arguments.out)
    folder = len(files) > 1 or out.is_dir()
    if folder:
        out.mkdir(parents=True, exist_ok=True)
    written = []
    for index, file in enumerate(files):
        progress(index / len(files), f"convert {file.name}")
        target = out / (file.stem + ".cyasm") if folder else out
        size = write_model(target, read_cysound(file, arguments.licence, arguments.origin))
        written.append({"model": str(target), "bytes": size})
    emit(done=True, licence=arguments.licence or "unknown", models=written)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="cyasm", description="Recorded notes into light sound models")
    commands = parser.add_subparsers(dest="command", required=True)

    def command(run, *positional):
        sub = commands.add_parser(run.__name__)
        sub.set_defaults(run=run)
        for name, count in positional:
            sub.add_argument(name, nargs=count)
        return sub

    sub = command(analyse, ("files", "+"))
    sub.add_argument("--out", required=True)
    sub.add_argument("--name")
    sub.add_argument("--origin")
    sub.add_argument("--licence", default="")
    sub.add_argument("--note", type=float)
    sub.add_argument("--velocity", type=float)
    sub.add_argument("--loop", choices=["on", "off"])
    sub.add_argument("--no-attack", action="store_true")
    sub.add_argument("--partials", default="auto", choices=["auto", "harmonic", "inharmonic"])
    sub.add_argument("--split", default="auto", choices=["auto", "on", "off"])
    sub.add_argument("--kind", default="auto", choices=["auto", "partials", "string"])
    sub.add_argument("--refine", action="store_true")
    sub.add_argument("--device", default="auto", choices=["auto", "cpu", "cuda"])
    sub.add_argument("--steps", type=int, default=300)
    sub.add_argument("--jobs", type=int, default=0)
    sub = command(render, ("model", None))
    sub.add_argument("--out", required=True)
    sub.add_argument("--note", type=float)
    sub.add_argument("--velocity", type=float)
    sub.add_argument("--seconds", type=float, default=2.0)
    sub.add_argument("--held", type=float)
    sub.add_argument("--zone", type=int)
    sub.add_argument("--mono", action="store_true")
    sub = command(evaluate, ("model", None), ("files", "+"))
    sub.add_argument("--note", type=float)
    sub.add_argument("--velocity", type=float)
    sub = command(convert, ("files", "+"))
    sub.add_argument("--out", required=True)
    sub.add_argument("--origin")
    sub.add_argument("--licence", default="")
    arguments = parser.parse_args(argv)
    try:
        arguments.run(arguments)
    except Exception as error:  # noqa: BLE001 - said to the program that reads these lines
        emit(error=f"{type(error).__name__}: {error}")
        return 1
    return 0


if __name__ == "__main__":
    # Any alphabet, whatever the console's.
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
