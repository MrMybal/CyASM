"""Converts every .cysound model of a folder to .cyasm, then checks that the C++ library reads the
same values as Python and writes the same bytes back.

    python tools/check_cydaw_models.py FOLDER OUT --tool build/validation/Release/cyasm_tool.exe
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "python"))
from cyasm.cysound import read_cysound                       # noqa: E402
from cyasm.model_file import digest, model_bytes, read_model  # noqa: E402


def check(job: tuple[Path, Path, str, str]) -> tuple[str, int, int, int, list[str]]:
    source, target, tool, licence = job
    problems = []
    model = read_cysound(source, licence)
    data = model_bytes(model)
    target.write_bytes(data)
    expected = [f"{digest(zone):08x}" for zone in model.zones]
    if [f"{digest(zone):08x}" for zone in read_model(target).zones] != expected:
        problems.append("Python reads other values than it wrote")
    read = subprocess.run([tool, "digest", str(target)], capture_output=True, text=True)
    if read.returncode or read.stdout.split() != expected:
        problems.append(f"C++ reads other values than Python: {read.stderr.strip()}")
    again = target.with_suffix(".again")
    written = subprocess.run([tool, "rewrite", str(target), str(again)], capture_output=True, text=True)
    if written.returncode or again.read_bytes() != data:
        problems.append(f"C++ writes other bytes than Python: {written.stderr.strip()}")
    again.unlink(missing_ok=True)
    return source.stem, len(model.zones), source.stat().st_size, len(data), problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--licence", default="")
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--table", action="store_true", help="one line a model")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    jobs = [(path, args.out / (path.stem + ".cyasm"), str(args.tool.resolve()), args.licence)
            for path in sorted(args.folder.glob("*.cysound"))]
    with ProcessPoolExecutor(args.jobs) as pool:
        results = list(pool.map(check, jobs))
    wrong = 0
    for name, zones, before, after, problems in results:
        if args.table or problems:
            print(f"{name}: {zones} zones, {before} -> {after} bytes {'; '.join(problems)}")
        wrong += bool(problems)
    print(f"{len(results)} models, {sum(r[1] for r in results)} zones, {wrong} wrong, "
          f"{sum(r[2] for r in results) / 1e6:.1f} MB -> {sum(r[3] for r in results) / 1e6:.1f} MB")
    return 1 if wrong or not results else 0


if __name__ == "__main__":
    raise SystemExit(main())
