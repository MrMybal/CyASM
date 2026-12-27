"""The analysis from end to end, on notes whose making is known (no recording, no network).

    python python/tests/test_analysis.py [sources] [strings] [others] [bells] [commands] [refine]

Each made note is analysed; its model must play close to it (third-octave band error), keep its
pitch and inharmonicity, survive a file, and blend two zones by weight. The checks are those of
CyDaw's test_companion.py that listen to a sound; the limits have not moved.
"""
from __future__ import annotations

import json
import os
import sys
import tempfile
from pathlib import Path

import numpy as np

from checks import check, finish, run
from cyasm.align import align_partials
from cyasm.analysis import AnalysisOptions, analyse
from cyasm.audio_io import from_onset, read_wav, write_wav
from cyasm.loss import band_error_db
from cyasm.model import SoundModel
from cyasm.segment import choose_notes, detect_notes
from cyasm.synth import choose_zones, render, render_model
import made_notes as notes

RATE = 48000


def played_as(zone, report, source: np.ndarray) -> np.ndarray:
    held = zone.release * zone.frame_seconds if zone.release is not None else None
    return render(zone, zone.root_note + report["cents"] / 100.0, zone.velocity, RATE, len(source) / RATE, held)


def saved(folder: Path, zone):
    path = folder / "one.cyasm"
    SoundModel("one", [zone]).save(path)
    return SoundModel.load(path).zones[0]


def close_to_their_source(folder: Path) -> list:
    made = {
        "pluck": (notes.pluck(220.0, 1.5), 3.0, None),
        "brass": (notes.brass(261.63, 1.8, 1.4), 2.0, None),
        "piano": (notes.piano(261.63, 2.5), 1.0, 0.0004),
        "flute": (notes.flute(392.0, 2.0, 1.6), 3.0, None),
    }
    zones = []
    for name, (signal, limit, inharmonicity) in made.items():
        path = folder / f"{name}.wav"
        write_wav(path, signal, RATE)
        zone, report = analyse(*read_wav(path), AnalysisOptions())
        source = signal[np.nonzero(np.abs(signal) > np.max(np.abs(signal)) * 10 ** (-50 / 20))[0][0]:]
        error = band_error_db(source, played_as(zone, report, source))
        check(error < limit, f"{name}: plays within {limit} dB of its source (band error {error:.2f} dB)")
        if inharmonicity is not None:
            check(abs(zone.inharmonicity - inharmonicity) < inharmonicity * 0.2,
                  f"{name}: inharmonicity {zone.inharmonicity:.5f} (made with {inharmonicity})")
        check(not zone.harmonics[-1].any() and not zone.noise[-1].any(), f"{name}: ends on silence")
        zones.append(zone)
    check(abs(zones[2].f0 - 261.63 * np.sqrt(1 + 0.0004)) < 0.5, f"piano: fundamental {zones[2].f0:.2f} Hz")
    check(zones[1].loop is not None and zones[0].loop is None, "brass holds a loop, the pluck decays freely")
    return zones


def files(folder: Path, zones: list) -> None:
    # Every frame (a tenth of a dB keeps 0.6 %; under -120 dB is silence), then the key frames
    # alone, which play nearly the same.
    model = SoundModel("test", zones)
    whole_size = model.save(folder / "whole.cyasm", compact=False)
    again = SoundModel.load(folder / "whole.cyasm")
    check(all(np.allclose(a.harmonics, b.harmonics, rtol=0.02, atol=2e-6) and a.loop == b.loop and a.release == b.release
              for a, b in zip(model.zones, again.zones)), "a model survives a save and a reload")
    size = model.save(folder / "compact.cyasm")
    for a, b in zip(model.zones, SoundModel.load(folder / "compact.cyasm").zones):
        error = band_error_db(render(a, a.root_note, a.velocity, RATE, a.frames * a.frame_seconds),
                              render(b, b.root_note, b.velocity, RATE, b.frames * b.frame_seconds))
        check(b.frames == a.frames and a.loop == b.loop and error < 1.0,
              f"a compact zone plays as the whole one ({b.frames} frames, band error {error:.2f} dB)")
        check(not b.harmonics[-1].any() and not b.noise[-1].any(), "a compact zone ends on silence too")
    check(size < whole_size, f"compact is smaller ({whole_size // 1000} kB -> {size // 1000} kB)")


def blend(_: Path) -> None:
    low, _ = analyse(notes.pluck(220.0, 1.2)[:, None], RATE)
    high, _ = analyse(notes.pluck(440.0, 1.2)[:, None], RATE)
    pair = SoundModel("pair", [low, high])
    choice = choose_zones(pair, 63.0, low.velocity)
    check(len(choice) == 2, f"a note between two zones blends them ({choice})")
    check(np.max(np.abs(render_model(pair, 63.0, low.velocity, RATE, 1.0))) > 0.01, "the blend plays")


def string(folder: Path) -> None:
    plucked = notes.pluck(220.0, 1.5)
    plain, _ = analyse(plucked[:, None], RATE)
    check(plain.string is None, "no string is fitted unless asked")
    strung, _ = analyse(plucked[:, None], RATE, AnalysisOptions(string=True))
    check(strung.string is not None, "a pluck asked as a string gets one")
    onset = np.nonzero(np.abs(plucked) > np.max(np.abs(plucked)) * 10 ** (-50 / 20))[0][0]
    played = render(strung, strung.root_note, strung.velocity, RATE, 1.2)
    error = band_error_db(plucked[onset:onset + len(played)], played)
    check(error < 6.0, f"the string plays within 6 dB of the pluck (band error {error:.2f} dB)")
    back = saved(folder, strung)
    check(back.string is not None
          and band_error_db(played, render(back, back.root_note, back.velocity, RATE, 1.2)) < 0.5,
          "its string survives a save and a reload")


def bell(folder: Path) -> None:
    prime = 440.0
    struck = notes.bell(prime, 3.0)
    zone, report = analyse(struck[:, None], RATE, AnalysisOptions(note_hint=69.0))
    check(report["partials"] == "inharmonic" and zone.ratios is not None,
          f"a bell keeps free ratios (harmonic share {report['harmonicShare']})")
    found = [min(abs(r * zone.f0 / prime - made) / made for r in zone.ratios) for made in notes.BELL_RATIOS]
    check(max(found) < 0.005, f"each of its partials found within 0.5 % (worst {max(found) * 100:.2f} %)")
    source = struck[np.nonzero(np.abs(struck) > np.max(np.abs(struck)) * 10 ** (-50 / 20))[0][0]:]
    error = band_error_db(source, played_as(zone, report, source))
    check(error < 2.5, f"the bell plays within 2.5 dB of its source (band error {error:.2f} dB)")
    back = saved(folder, zone)
    check(back.ratios is not None and np.allclose(back.ratios, zone.ratios, rtol=1e-5),
          "its ratios survive a save and a reload")


def bells_together(folder: Path) -> None:
    # The low bell has two partials that the high one lacks: what follows them is numbered apart.
    modes = np.array(notes.BELL_RATIOS)
    zones, alone = [], []
    for note, ratios in ((60, tuple(modes[[0, 1]]) + (0.31, 0.72) + tuple(modes[2:])), (67, tuple(modes))):
        zone, _ = analyse(notes.bell(440.0 * 2.0 ** ((note - 69) / 12.0), 2.0, ratios)[:, None], RATE,
                          AnalysisOptions(note_hint=note, velocity=0.8))
        zones.append(zone)
        alone.append(render(zone, note, 0.8, RATE, 1.0))

    def astray(model) -> float:
        """How much of a note between the two sounds away from the modes, in decibels."""
        heard = render_model(model, 64.0, 0.8, RATE, 1.0)
        power = np.abs(np.fft.rfft(heard * np.hanning(len(heard)))) ** 2
        ratio = np.fft.rfftfreq(len(heard), 1.0 / RATE) / (440.0 * 2.0 ** (-5.0 / 12.0))
        near = np.min(np.abs(ratio[:, None] / np.append(modes, (0.31, 0.72)) - 1.0), axis=1) < 0.015
        return float(10.0 * np.log10(np.sum(power[~near]) / np.sum(power)))

    before = astray(SoundModel("bells", zones))
    check(align_partials(zones), "bells have their partials aligned")
    after = astray(SoundModel("bells", zones))
    check(after < -25.0 < before + 15.0, f"a note between two bells has their modes alone ({before:.1f} -> {after:.1f} dB astray)")
    check(all(np.allclose(render(zone, zone.root_note, 0.8, RATE, 1.0), own, atol=1e-9)
              for zone, own in zip(zones, alone)), "each bell still plays as it did")
    path = folder / "bells.cyasm"
    SoundModel("bells", zones).save(path)
    check(abs(astray(SoundModel.load(path)) - after) < 0.5, "aligned bells survive a save and a reload")


def more_modes_than_numbers(_: Path) -> None:
    rng = np.random.default_rng(5)
    zones = []
    for note in (60, 64, 67, 72):
        zone, _ = analyse(notes.bell(440.0, 0.4)[:, None], RATE, AnalysisOptions(note_hint=69.0, stereo=False))
        zone.root_note = note
        zone.ratios = np.sort(rng.uniform(0.5, 30.0, 64))
        zone.harmonics = np.tile(rng.uniform(1e-4, 1.0, 64) ** 3, (zone.frames, 1))
        zone.head_phase = None
        zone.attack = None
        zones.append(zone)
    before = [sorted(zip(zone.ratios, zone.harmonics[0])) for zone in zones]
    align_partials(zones)
    kept = [sorted((r, a) for r, a in zip(zone.ratios, zone.harmonics[0]) if a > 0) for zone in zones]
    check(all(np.allclose(a, b) for a, b in zip(before, kept)) and all(zone.harmonics.shape[1] <= 96 for zone in zones),
          "no partial is lost when there are more modes than numbers")


def a_bell_without_its_note(_: Path) -> None:
    ratios = tuple(ratio for ratio in notes.BELL_RATIOS if ratio != 1.0)
    zone, report = analyse(notes.bell(440.0, 2.0, ratios)[:, None], RATE, AnalysisOptions(note_hint=69.0))
    check(report["partials"] == "inharmonic" and abs(1200.0 * np.log2(zone.f0 / 440.0)) < 1.0,
          f"a bell with no partial at its note keeps the note asked for ({zone.f0:.1f} Hz)")


def a_noise_in_peaks(_: Path) -> None:
    # A cymbal: hundreds of close modes, no partial to follow.
    rng = np.random.default_rng(7)
    t = np.arange(int(1.5 * RATE)) / RATE
    crash = np.zeros_like(t)
    for frequency in np.exp(rng.uniform(np.log(300.0), np.log(12000.0), 1500)):
        crash += np.sin(2.0 * np.pi * frequency * t + rng.uniform(0.0, 2.0 * np.pi)) * np.exp(-t * rng.uniform(1.0, 4.0))
    crash *= 0.3 / np.max(np.abs(crash))
    zone, report = analyse(crash[:, None], RATE, AnalysisOptions(partials="harmonic"))
    played = played_as(zone, report, crash)
    level = 10.0 * np.log10(np.mean(played[RATE // 4:RATE] ** 2) / np.mean(crash[RATE // 4:RATE] ** 2))
    check(report["partials"] == "none" and abs(level) < 1.0, f"a noise made of peaks keeps its level ({level:+.2f} dB)")


def notes_of_a_phrase(_: Path) -> None:
    # Where the attack is: a note with 30 ms of breath before it.
    breath = notes.one_pole_lowpass(np.random.default_rng(3).normal(0, 1, 1440), 2000.0) * 0.02
    late, _ = analyse(np.concatenate([breath, notes.pluck(220.0, 1.0)])[:, None], RATE)
    check(0.02 < late.onset < 0.045, f"the attack is found after the breath ({late.onset * 1000:.1f} ms)")
    # Three notes one after another, found and given their pitches.
    gap = np.zeros(int(0.1 * RATE))
    phrase = np.concatenate([notes.pluck(220.0, 1.0), gap, notes.pluck(330.0, 1.0) * 0.5, gap, notes.pluck(440.0, 1.0)])
    found = detect_notes(phrase, RATE)
    pitches = sorted(round(note.midi) for note in choose_notes(found, RATE))
    check(pitches == [57, 64, 69], f"a phrase's notes are found ({pitches})")
    layers = {round(note.midi): round(note.velocity, 2) for note in found if np.isfinite(note.midi)}
    check(layers.get(64, 1.0) < layers.get(69, 0.0), f"a softer note gets a softer velocity ({layers})")


def cut_short(_: Path) -> None:
    # A recording that stops at full level: its model ends without a jump.
    t = np.arange(RATE) / RATE
    zone, _ = analyse(0.3 * np.sin(2 * np.pi * 220.0 * t)[:, None], RATE, AnalysisOptions(loop=False))
    played = render(zone, zone.root_note, zone.velocity, RATE, (zone.frames - 1) * zone.frame_seconds)
    check(np.max(np.abs(played[-1000:-600])) > 0.2 and np.max(np.abs(played[-20:])) < 0.02,
          "a recording cut short goes down to silence")


def command_line(folder: Path) -> None:
    write_wav(folder / "brass.wav", notes.brass(261.63, 1.8, 1.4), RATE)
    out = folder / "é brass.cyasm"
    answer = run(sys.executable, "-m", "cyasm", "analyse", folder / "brass.wav", "--out", out, "--note", 60, "--licence",
                 "CC0 1.0", "--origin", "made for a test")
    last = json.loads(answer.stdout.splitlines()[-1]) if answer.stdout else {}
    check(answer.returncode == 0 and last.get("done") and last["bytes"] == out.stat().st_size, "the analyse command")
    model = SoundModel.load(out)
    check((model.name, model.origin, model.licence) == ("brass", "made for a test", "CC0 1.0"),
          "the file says its name, its origin and its licence")
    answer = run(sys.executable, "-m", "cyasm", "evaluate", out, folder / "brass.wav")
    error = json.loads(answer.stdout.splitlines()[-1])["results"][0]["bandErrorDb"]
    check(error < 2.0, f"the evaluate command ({error} dB)")
    answer = run(sys.executable, "-m", "cyasm", "render", out, "--out", folder / "played.wav", "--held", 1)
    audio, rate = read_wav(folder / "played.wav")
    check(answer.returncode == 0 and rate == RATE and audio.shape == (2 * RATE, 2) and np.max(np.abs(audio)) > 0.05,
          "the render command")
    answer = run(sys.executable, "-m", "cyasm", "evaluate", folder / "brass.wav", folder / "brass.wav")
    check(answer.returncode == 1 and "error" in json.loads(answer.stdout.splitlines()[-1]),
          "a command says what went wrong")
    # Several notes: side by side, or one after the other, the same model.
    files = []
    for note in (52, 57, 64):
        files.append(folder / f"pluck-{note}.wav")
        write_wav(files[-1], notes.pluck(440.0 * 2.0 ** ((note - 69) / 12.0), 1.0), RATE)
    made = []
    for jobs in (3, 1):
        out = folder / f"plucks-{jobs}.cyasm"
        answer = run(sys.executable, "-m", "cyasm", "analyse", *files, "--out", out, "--name", "plucks", "--jobs", jobs)
        made.append(out.read_bytes() if answer.returncode == 0 else answer.stderr)
    check(made[0] == made[1] and [zone.root_note for zone in SoundModel.load(out).zones] == [52, 57, 64],
          "notes analysed side by side give the same model, in the order of the files")


def refined(folder: Path) -> None:
    try:
        import torch  # noqa: PLC0415
    except ImportError:
        print("skip PyTorch is not there: nothing is refined")
        return
    torch.set_num_threads(4)
    from cyasm.pipeline import best_zone  # noqa: PLC0415
    brass = notes.brass(261.63, 1.2, 0.9)[:, None]
    zone, report = best_zone(brass, RATE, AnalysisOptions(), kind="partials", refine=True, device="cpu", steps=40)
    before, after = report["refine"]["bandErrorBefore"], report["refine"]["bandErrorAfter"]
    check(after <= before + 0.05 or not report["refine"]["kept"],
          f"the refinement brings a note closer, or leaves it ({before} -> {after} dB)")
    check(not zone.harmonics[-1].any(), "a refined note ends on silence too")


def sources(folder: Path) -> None:
    files(folder, close_to_their_source(folder)[:3])


# They run at the same time when each is a test of its own (CMakeLists.txt).
PARTS = {"sources": [sources], "strings": [string, blend], "others": [bell, a_noise_in_peaks, notes_of_a_phrase, cut_short],
         "bells": [bells_together, more_modes_than_numbers, a_bell_without_its_note],
         "commands": [command_line], "refine": [refined]}


def main(names: list[str]) -> int:
    os.environ["PYTHONPATH"] = str(Path(__file__).resolve().parents[1])
    with tempfile.TemporaryDirectory() as folder:
        for name in names or PARTS:
            for part in PARTS[name]:
                part(Path(folder))
    return finish()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
