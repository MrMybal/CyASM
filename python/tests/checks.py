"""What every test of this folder needs: run as a program, it says each check and exits with 1 when
one fails."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

_failures: list[str] = []


def check(condition: bool, message: str) -> None:
    print(("ok   " if condition else "FAIL ") + message)
    if not condition:
        _failures.append(message)


def run(*arguments) -> subprocess.CompletedProcess:
    return subprocess.run([str(argument) for argument in arguments], capture_output=True, text=True, encoding="utf-8")


def finish() -> int:
    print("failures:", len(_failures))
    return 1 if _failures else 0
