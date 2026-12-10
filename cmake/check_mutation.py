#!/usr/bin/env python3
"""Enforce the honest mutation-score ratchet per critical module.

``quality/mutation.tsv`` is written by the nightly Mull job
(``scripts/run-mutation.sh``) in schema v2:

```
# module	mutants	killed	survived	timeout	score	borrowed	last_run
core	334	222	71	41	66.5	0	2026-12-08T18:55:33Z
```

``mutants`` counts owned product mutants only (test sources are excluded and
shared headers owned by another module are reported as ``borrowed``). ``score``
is the strict score, ``killed / mutants``; a timeout is not a kill.

Rules:
* every ``mutation.score`` module in ``quality/ratchet.tsv`` has a row;
* ``killed + survived + timeout == mutants``;
* a declared floor above zero is met by the strict ``score``;
* a module above the 15% timeout cap fails even when its strict score passes;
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
TIMEOUT_CAP = 0.15
HEADER = [
    "module",
    "mutants",
    "killed",
    "survived",
    "timeout",
    "score",
    "borrowed",
    "last_run",
]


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


def scan(
    text: str,
) -> tuple[list[str], dict[str, tuple[int, int, int, int, float, int, str]]]:
    errors: list[str] = []
    rows: dict[str, tuple[int, int, int, int, float, int, str]] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [
                    cell.strip().lstrip("#").strip() for cell in raw.split("\t")
                ] == HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != len(HEADER):
            errors.append(
                f"mutation:{number}: expected {len(HEADER)} tab-separated fields, "
                f"got {len(cells)}"
            )
            continue
        (
            module,
            mutants_text,
            killed_text,
            survived_text,
            timeout_text,
            score_text,
            borrowed_text,
            last_run,
        ) = cells
        try:
            mutants = int(mutants_text)
            killed = int(killed_text)
            survived = int(survived_text)
            timeout = int(timeout_text)
            score = float(score_text)
            borrowed = int(borrowed_text)
        except ValueError:
            errors.append(f"mutation:{number}: non-numeric count or score")
            continue
        if module in rows:
            errors.append(f"mutation:{number}: duplicate module {module}")
        rows[module] = (mutants, killed, survived, timeout, score, borrowed, last_run)
    if not header_seen:
        errors.append(
            "mutation: missing the module/mutants/killed/survived/timeout/"
            "score/borrowed/last_run header"
        )
    return errors, rows


def check(text: str, floors: dict[str, float], now: _dt.datetime) -> list[str]:
    errors, rows = scan(text)
    for module, floor in sorted(floors.items()):
        if module not in rows:
            errors.append(f"mutation: module {module} has no report row")
            continue
        mutants, killed, survived, timeout, score, _borrowed, last_run_text = rows[module]
        if killed + survived + timeout != mutants:
            errors.append(
                f"mutation: {module} arithmetic mismatch: killed {killed} + "
                f"survived {survived} + timeout {timeout} != mutants {mutants}"
            )
        if floor > 0.0 and score < floor:
            errors.append(
                f"mutation: {module} score {score:.1f}% is below the floor {floor:.1f}%"
            )
        if mutants > 0 and timeout / mutants > TIMEOUT_CAP:
            share = timeout * 100.0 / mutants
            errors.append(
                f"mutation: {module} timeout share {share:.1f}% exceeds the 15.0% cap"
            )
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
    print(
        f"mutation: {len(floors)} module(s) meet their strict floors, stay under "
        "the timeout cap and ran within seven days"
    )
    return 0


def self_test() -> int:
    now = _dt.datetime(2026, 12, 8, 12, 0, tzinfo=_dt.timezone.utc)
    floors = {"core": 65.0, "chrono": 65.0, "com": 65.0}
    header = (
        "# module\tmutants\tkilled\tsurvived\ttimeout\tscore\tborrowed\tlast_run\n"
    )
    body = (
        "core\t100\t70\t20\t10\t70.0\t0\t2026-12-08T06:00:00Z\n"
        "chrono\t100\t65\t30\t5\t65.0\t0\t2026-12-08T06:00:00Z\n"
        "com\t100\t66\t34\t0\t66.0\t0\t2026-12-08T06:00:00Z\n"
    )
    if check(header + body, floors, now):
        print("self-test FAILED: a passing report was rejected")
        return 1
    low = header + body.replace("core\t100\t70\t20\t10\t70.0", "core\t100\t60\t30\t10\t60.0")
    if not any("below the floor" in error for error in check(low, floors, now)):
        print("self-test FAILED: a low score was accepted")
        return 1
    mismatch = header + body.replace(
        "core\t100\t70\t20\t10\t70.0", "core\t100\t70\t20\t5\t70.0"
    )
    if not any("arithmetic mismatch" in error for error in check(mismatch, floors, now)):
        print("self-test FAILED: an arithmetic mismatch was accepted")
        return 1
    over_cap = header + body.replace(
        "core\t100\t70\t20\t10\t70.0", "core\t100\t70\t14\t16\t70.0"
    )
    if not any("timeout share" in error for error in check(over_cap, floors, now)):
        print("self-test FAILED: a timeout-cap breach was accepted")
        return 1
    missing = header + body.replace(
        "com\t100\t66\t34\t0\t66.0\t0\t2026-12-08T06:00:00Z\n", ""
    )
    if not any("has no report row" in error for error in check(missing, floors, now)):
        print("self-test FAILED: a missing module was accepted")
        return 1
    stale = header + body.replace("2026-12-08T06:00:00Z", "2026-11-01T06:00:00Z", 1)
    if not any("older than seven days" in error for error in check(stale, floors, now)):
        print("self-test FAILED: a stale report was accepted")
        return 1
    print(
        "mutation self-test: strict floor, arithmetic, timeout cap, missing module "
        "and stale report checked"
    )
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
