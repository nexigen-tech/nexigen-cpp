#!/usr/bin/env python3
"""Enforce the mutation-score ratchet per critical module.

`quality/mutation.tsv` is written by the nightly Mull job:

```
# module	mutants	killed	score	last_run
core	1234	800	64.8	2026-12-08T03:00:00Z
```

Rules:
* every `mutation.score` module in `quality/ratchet.tsv` has a row;
* a declared floor above zero is met;
* the report is no older than seven days (a missing nightly run fails).

Usage:
  check_mutation.py [--root DIR] [--file PATH] [--now ISO] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import sys
from pathlib import Path

DEFAULT_FILE = "quality/mutation.tsv"
RATCHET = "quality/ratchet.tsv"
MAX_AGE = _dt.timedelta(days=7)
HEADER = ["# module", "mutants", "killed", "score", "last_run"]


def parse_time(text: str) -> _dt.datetime | None:
    try:
        value = _dt.datetime.fromisoformat(text.replace("Z", "+00:00"))
    except ValueError:
        return None
    if value.tzinfo is None:
        value = value.replace(tzinfo=_dt.timezone.utc)
    return value


def ratchet_floors(root: Path) -> dict[str, float]:
    floors: dict[str, float] = {}
    path = root / RATCHET
    if not path.is_file():
        return floors
    for raw in path.read_text(encoding="utf-8").splitlines():
        if raw.startswith("#") or not raw:
            continue
        cells = raw.split("\t")
        if len(cells) >= 5 and cells[0] == "mutation.score":
            floors[cells[1]] = float(cells[2])
    return floors


def scan(text: str) -> tuple[list[str], dict[str, tuple[int, int, float, str]]]:
    errors: list[str] = []
    rows: dict[str, tuple[int, int, float, str]] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [c.strip().lstrip("#").strip() for c in raw.split("\t")] == [
                    "module", "mutants", "killed", "score", "last_run"]
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(f"mutation:{number}: expected 5 tab-separated fields, got {len(cells)}")
            continue
        module, mutants_text, killed_text, score_text, last_run = cells
        try:
            mutants = int(mutants_text)
            killed = int(killed_text)
            score = float(score_text)
        except ValueError:
            errors.append(f"mutation:{number}: non-numeric count or score")
            continue
        if module in rows:
            errors.append(f"mutation:{number}: duplicate module {module}")
        rows[module] = (mutants, killed, score, last_run)
    if not header_seen:
        errors.append("mutation: missing the module/mutants/killed/score/last_run header")
    return errors, rows


def check(text: str, floors: dict[str, float], now: _dt.datetime) -> list[str]:
    errors, rows = scan(text)
    for module, floor in sorted(floors.items()):
        if module not in rows:
            errors.append(f"mutation: module {module} has no report row")
            continue
        _mutants, _killed, score, last_run_text = rows[module]
        if floor > 0.0 and score < floor:
            errors.append(
                f"mutation: {module} score {score:.1f}% is below the floor {floor:.1f}%")
        last_run = parse_time(last_run_text)
        if last_run is None:
            errors.append(f"mutation: {module} last_run '{last_run_text}' is not an ISO timestamp")
        elif now - last_run > MAX_AGE:
            errors.append(f"mutation: {module} report is older than seven days")
    return errors


def run(root: Path, path: Path, now: _dt.datetime) -> int:
    floors = ratchet_floors(root)
    if not floors:
        print("mutation: no mutation.score rows in quality/ratchet.tsv", file=sys.stderr)
        return 2
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"mutation: cannot read {path}: {error}", file=sys.stderr)
        return 2
    errors = check(text, floors, now)
    if errors:
        for message in errors:
            print(message)
        print(f"mutation: {len(errors)} violation(s)")
        return 1
    print(f"mutation: {len(floors)} module(s) meet their floors and ran within seven days")
    return 0


def self_test() -> int:
    now = _dt.datetime(2026, 12, 8, 12, 0, tzinfo=_dt.timezone.utc)
    floors = {"core": 65.0, "chrono": 65.0, "com": 65.0}
    header = "# module\tmutants\tkilled\tscore\tlast_run\n"
    body = (
        "core\t100\t70\t70.0\t2026-12-08T06:00:00Z\n"
        "chrono\t100\t65\t65.0\t2026-12-08T06:00:00Z\n"
        "com\t100\t66\t66.0\t2026-12-08T06:00:00Z\n"
    )
    if check(header + body, floors, now):
        print("self-test FAILED: a passing report was rejected")
        return 1
    low = header + body.replace("core\t100\t70\t70.0", "core\t100\t60\t60.0")
    if not any("below the floor" in error for error in check(low, floors, now)):
        print("self-test FAILED: a low score was accepted")
        return 1
    missing = header + body.replace("com\t100\t66\t66.0\t2026-12-08T06:00:00Z\n", "")
    if not any("has no report row" in error for error in check(missing, floors, now)):
        print("self-test FAILED: a missing module was accepted")
        return 1
    stale = header + body.replace("2026-12-08T06:00:00Z", "2026-11-01T06:00:00Z", 1)
    if not any("older than seven days" in error for error in check(stale, floors, now)):
        print("self-test FAILED: a stale report was accepted")
        return 1
    print("mutation self-test: floor, missing module and stale report checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--file", default=DEFAULT_FILE)
    parser.add_argument("--now", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    now = parse_time(args.now) if args.now else _dt.datetime.now(_dt.timezone.utc)
    if now is None:
        parser.error("--now must be an ISO timestamp")
    root = Path(args.root).resolve()
    path = Path(args.file)
    if not path.is_absolute():
        path = root / path
    return run(root, path, now)


if __name__ == "__main__":
    sys.exit(main())
