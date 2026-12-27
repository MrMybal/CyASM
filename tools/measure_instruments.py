"""How well models of real instruments play notes that they have not heard.

    python tools/measure_instruments.py BANKS OUT --tool PATH_OF_cyasm_tool [--only NAME...]
    python tools/measure_instruments.py BANKS OUT --tool PATH_OF_cyasm_tool --costs

BANKS holds the folders `vsco` and `vcsl` (Versilian Studios, CC0 1.0), only read. For each
instrument, about one recorded pitch in three is left out, with all its layers; a model is made of
the others, and the C++ library plays the notes left out. Each is compared with its recording, and
so is what a sampler would do: the nearest recording kept, transposed. In OUT: the models, the notes
to listen to (recording, model, sampler), results.json and, for a reader, results.md. `--costs`
measures how long the models take to play, the best of three times: alone, when nothing else runs.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

for variable in ("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(variable, "1")  # The notes share the processor, not each one's matrices.
import numpy as np  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "python"))
from cyasm.align import align_partials  # noqa: E402
from cyasm.analysis import AnalysisOptions  # noqa: E402
from cyasm.audio_io import from_onset, mono, read_wav, resample, write_wav  # noqa: E402
from cyasm.loss import band_error_db, level_difference_db, timbre_error_db  # noqa: E402
from cyasm.model import SoundModel  # noqa: E402
from cyasm.pipeline import best_zone  # noqa: E402
from cyasm.pitch import hz_to_midi, midi_to_hz, yin  # noqa: E402

RATE = 48000
COMPARED_SECONDS = 5.0
VSCO = "Versilian Studios Chamber Orchestra 2, Community Edition"
VCSL = "Versilian Community Sample Library"
STRUCK = "vcsl/Idiophones/Struck Idiophones/"
ZITHERS = "vcsl/Chordophones/Zithers/"
# Family, folder, the layers from the softest to the loudest, the kind of the plucked ones.
INSTRUMENTS = {
    "trumpet": ("cuivre", "vsco/Brass/Trumpet/sus", ["v1", "v3"], "partials"),
    "horn": ("cuivre", "vsco/Brass/F Horn/sus", ["v1", "v2", "v3"], "partials"),
    "clarinet": ("bois", "vsco/Woodwinds/Clarinet/susLong", ["v1", "v2", "v3"], "partials"),
    "flute": ("bois", "vsco/Woodwinds/Flute/susNV", ["v1", "v3"], "partials"),
    "tenor-sax": ("bois", "vcsl/Aerophones/Reed Aerophones/Tenor Saxophone/Non-Vibrato", ["vl2", "vl3"], "partials"),
    "violin": ("archet", "vsco/Strings/Solo Violin/Arco Vib", ["p", "f"], "partials"),
    "cello-section": ("archet, ensemble", "vsco/Strings/Cello Section/susvib", ["v1", "v3"], "partials"),
    "harp": ("corde pincée", "vcsl/Chordophones/Composite Chordophones/Concert Harp", ["mf", "f"], "auto"),
    "harpsichord": ("corde pincée", ZITHERS + "Harpsichord, French/Sustains", ["rr1"], "auto"),
    "piano": ("piano", ZITHERS + "Grand Piano, Steinway B/Sus", ["vl2", "vl4"], "partials"),
    "marimba": ("marimba", STRUCK + "Marimba", ["soft", "med", "loud"], "partials"),
    "glockenspiel": ("cloche, lames", STRUCK + "Glockenspiel", ["soft", "medium", "loud"], "partials"),
    "tubular-bells": ("cloche", STRUCK + "Tubular Bells 1", ["p", "f"], "partials"),
    "pipe-organ": ("orgue", "vcsl/Aerophones/Edge-blown Aerophones/Pipe Organ/Loud", [""], "partials"),
}
VELOCITIES = {1: [0.8], 2: [0.4, 0.9], 3: [0.3, 0.6, 0.9]}
SEMITONES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
NOTE = re.compile(r"_([A-G])(#?)(\d)(?=[_.])")


def notes_of(folder: Path, layers: list[str]) -> list[dict]:
    """One recording for each pitch and layer: where its name says it is."""
    found = {}
    for path in sorted(folder.glob("*.wav")):
        name = NOTE.search(path.name)
        # A layer's name, then a take's number or nothing: "f", "ff" and "f2" are f.
        words = re.split(r"[_.]", path.name[name.end():]) + re.split(r"[_.]", path.name[:name.start()])
        for index, layer in enumerate(layers):
            if not layer or any(re.fullmatch(f"(?:{layer})+\\d*" if layer in "pf" else re.escape(layer) + r"\d*", word)
                                or word == layer for word in words):
                pitch = SEMITONES[name[1]] + bool(name[2]) + 12 * (int(name[3]) + 1)
                found.setdefault((pitch, index), path)
    return [{"named": pitch, "layer": index, "path": path} for (pitch, index), path in sorted(found.items())]


def recorded(path: Path) -> np.ndarray:
    audio, rate = read_wav(path)
    return from_onset(resample(mono(audio), rate, RATE), RATE)


def pitch_of(path: Path, longest: float = 2.0) -> float:
    """The pitch heard (MIDI), 0 when there is none."""
    signal = recorded(path)[:int(longest * RATE)]
    f0 = yin(signal, RATE, 480).median_f0()
    return float(hz_to_midi(f0)) if f0 > 0 else 0.0


def analysed(job: tuple) -> tuple:
    path, note, velocity, kind = job
    audio, rate = read_wav(path)
    started = time.time()
    zone, report = best_zone(audio, rate, AnalysisOptions(note_hint=note, velocity=velocity), kind=kind,
                             limit_seconds=COMPARED_SECONDS)
    # The name tells the key, whatever the octave the pitch was found at.
    zone.root_note = int(round(note))
    return zone, report, time.time() - started


def body_end(signal: np.ndarray) -> int:
    """Where a held note stops being held: its last moment within 12 dB of its usual level."""
    frame = RATE // 50
    count = len(signal) // frame
    level = np.sqrt(np.mean(signal[:count * frame].reshape(count, frame) ** 2, axis=1))
    usual = np.median(level[level > level.max() * 0.1])
    return int((np.nonzero(level > usual * 0.25)[0][-1] + 1) * frame)


def compared(job: tuple) -> dict:
    """A note of the model against its recording, played by the C++ library."""
    tool, model, out, note, velocity, path, held, nearest = job
    source = recorded(path)
    source = source[:min(body_end(source) if held else len(source), int(COMPARED_SECONDS * RATE))]
    seconds = len(source) / RATE
    name = f"{path.stem}{'' if nearest is None else '-left-out'}"
    played_path = out / f"{name}-model.wav"
    answer = subprocess.run([tool, "render", str(model), str(played_path), f"note={note}", f"velocity={velocity}",
                             f"seconds={seconds}", f"held={seconds + 1}"], capture_output=True, text=True)
    if answer.returncode:
        raise RuntimeError(answer.stderr)

    def against(candidate: np.ndarray) -> dict:
        candidate = np.concatenate([candidate, np.zeros(max(0, len(source) - len(candidate)))])[:len(source)]
        level = level_difference_db(source, candidate)
        even = candidate * 10.0 ** (-level / 20.0)
        return {"bandDb": band_error_db(source, even), "timbreDb": timbre_error_db(source, even), "levelDb": level}

    played = mono(read_wav(played_path)[0])
    result = {"file": path.name, "note": round(note, 2), "velocity": velocity, "model": against(played)}
    if nearest is None:
        played_path.unlink()  # Only the notes left out are worth a listen.
        return result
    from_path, from_note = nearest
    ratio = 2.0 ** ((note - from_note) / 12.0)
    shifted = resample(recorded(from_path), RATE, int(round(RATE / ratio)))
    result.update(sampler=against(shifted), semitones=round(abs(note - from_note), 1))
    fade = np.minimum(1.0, np.arange(len(source))[::-1] / 480.0)
    write_wav(out / f"{name}-recording.wav", source * fade, RATE)
    shifted = np.concatenate([shifted, np.zeros(len(source))])[:len(source)]
    write_wav(out / f"{name}-sampler.wav", shifted * fade, RATE)
    return result


def median_of(results: list[dict], who: str, what: str) -> float:
    return round(float(np.median([abs(result[who][what]) for result in results])), 2)


def keep(out: Path, results: dict) -> None:
    """Adds results to results.json, and writes the table again."""
    path = out / "results.json"
    kept = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}
    for name, result in results.items():
        kept[name] = {**kept.get(name, {}), **result}
    path.write_text(json.dumps(kept, indent=1, ensure_ascii=False), encoding="utf-8")

    def comma(value: float, digits: int = 1) -> str:
        return f"{value:.{digits}f}".replace(".", ",")

    lines = ["| Instrument | Famille | Zones | Notes écartées | Écart à la plus proche | Modèle | Échantillon transposé "
             "| Notes du modèle | Fichier | WAV | 1 voix | 16 voix |", "|---|---|" + "---:|" * 10]
    for name in INSTRUMENTS:
        if "zones" not in kept.get(name, {}):
            continue
        r = kept[name]
        costs = [f"{comma(r[f'cost{voices}']['medianPercent'], 2)} %" if f"cost{voices}" in r else "" for voices in (1, 16)]
        lines.append("| " + " | ".join([
            name, r["family"], str(r["zones"]), str(r["leftOut"]), f"{comma(r['semitones'])} demi-tons",
            *(f"{comma(r[who]['bandDb'])} / {comma(r[who]['timbreDb'])} dB" for who in ("leftOutModel", "leftOutSampler", "insideModel")),
            f"{comma(r['bytes'] / 1e6, 2)} Mo", f"{comma(r['wavBytes'] / 1e6)} Mo", *costs]) + " |")
    (out / "results.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("banks", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--only", nargs="+", dest="names", default=list(INSTRUMENTS), choices=list(INSTRUMENTS))
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=12)
    parser.add_argument("--costs", action="store_true")
    args = parser.parse_args()
    tool = str(args.tool.resolve())
    results = {}
    if args.costs:
        for name in args.names:
            for voices in (1, 16):
                command = [tool, "measure", str(args.out / name / f"{name}.cyasm"), f"voices={voices}", "seconds=6"]
                tries = [json.loads(subprocess.run(command, capture_output=True, text=True, check=True).stdout)
                         for _ in range(3)]
                results.setdefault(name, {})[f"cost{voices}"] = min(tries, key=lambda each: each["medianPercent"])
        keep(args.out, results)
        return 0
    with ProcessPoolExecutor(args.jobs) as pool:
        work = {}
        for name in args.names:
            _, folder, layers, kind = INSTRUMENTS[name]
            notes = notes_of(args.banks / folder, layers)
            heard = list(pool.map(pitch_of, [note["path"] for note in notes]))
            # Banks do not agree on the number of an octave: what most notes say.
            octave = int(np.median([round((pitch - note["named"]) / 12) for pitch, note in zip(heard, notes) if pitch]))
            for note, pitch in zip(notes, heard):
                key = note["named"] + 12 * octave
                off = (pitch - key + 6) % 12 - 6 if pitch else 0
                note["key"] = key
                note["pitch"] = key + off if abs(off) < 0.6 else float(key)
                note["velocity"] = VELOCITIES[len(layers)][note["layer"]]
            pitches = sorted({note["key"] for note in notes})
            left_out = set(pitches[1:-1][1::3])
            kept = [note for note in notes if note["key"] not in left_out]
            work[name] = notes, left_out, kept, octave, [
                pool.submit(analysed, (note["path"], note["key"], note["velocity"], kind)) for note in kept]
        for name, (notes, left_out, kept, octave, waiting) in work.items():
            family, folder, layers, kind = INSTRUMENTS[name]
            made = [each.result() for each in waiting]
            out = args.out / name
            out.mkdir(parents=True, exist_ok=True)
            for old in out.glob("*.wav"):
                old.unlink()
            model = out / f"{name}.cyasm"
            origin = f"{VSCO if folder.startswith('vsco') else VCSL}, Versilian Studios LLC: {folder}"
            free = sum(zone.ratios is not None for zone, _, _ in made)
            align_partials([zone for zone, _, _ in made])
            size = SoundModel(name, [zone for zone, _, _ in made], origin, "CC0 1.0").save(model)
            held = sum(zone.loop is not None for zone, _, _ in made) > len(made) / 2
            jobs = []
            for note in notes:
                nearest = None
                if note["key"] in left_out:
                    near = min((other for other in kept if other["layer"] == note["layer"]),
                               key=lambda other: abs(other["pitch"] - note["pitch"]))
                    nearest = near["path"], near["pitch"]
                # A zone plays in tune: a recording a little out of tune is played as it is. A bell's
                # pitch is what its name says: what is measured is one of its partials.
                pitch = float(note["key"]) if free > len(made) / 2 else note["pitch"]
                jobs.append((tool, model, out, pitch, note["velocity"], note["path"], held, nearest))
            notes_played = list(pool.map(compared, jobs))
            outside = [result for result in notes_played if "sampler" in result]
            inside = [result for result in notes_played if "sampler" not in result]
            results[name] = {
                "family": family, "octave": octave, "zones": len(kept), "leftOut": len(outside),
                "semitones": round(float(np.median([result["semitones"] for result in outside])), 1),
                "held": held, "strings": sum(zone.string is not None for zone, _, _ in made),
                "freeRatios": free,
                "bytes": size, "wavBytes": sum(note["path"].stat().st_size for note in kept),
                "analysisSeconds": round(sum(seconds for _, _, seconds in made), 1),
                "leftOutModel": {what: median_of(outside, "model", what) for what in ("bandDb", "timbreDb", "levelDb")},
                "leftOutSampler": {what: median_of(outside, "sampler", what) for what in ("bandDb", "timbreDb", "levelDb")},
                "insideModel": {what: median_of(inside, "model", what) for what in ("bandDb", "timbreDb", "levelDb")},
                "notes": notes_played}
            print(name, {key: value for key, value in results[name].items() if key != "notes"}, flush=True)
            keep(args.out, {name: results[name]})
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    raise SystemExit(main())
