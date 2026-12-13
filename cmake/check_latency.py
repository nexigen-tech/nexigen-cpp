#!/usr/bin/env python3
"""Enforce the latency artifact schema, scenarios, samples and freshness.

`quality/latency.tsv` is written by the nightly `scripts/run-latency.sh`:

```
# scenario	method	samples	p50_ns	p99_ns	p99_9_ns	max_ns	repeats	host	cpu	last_run
supervisor_tick	latency-1	10000	231	321	391	192249	5	runner	2	2026-12-13T03:10:00Z
```

Rules:
* the header is exactly the spec header;
* every declared scenario has exactly one row and no unknown scenario appears;
* every numeric column is a non-negative integer;
* `samples` is at least 10 000 and `repeats` at least 5;
* every `last_run` is an ISO timestamp no older than seven days;
* a differing `method` between rows is a warning (the series is not directly
  comparable), not a failure.

Usage:
  check_latency.py [--root DIR] [--file PATH] [--now ISO] [--report]
  check_latency.py --self-test
"""

from __future__ import annotations

import argparse
import datetime as _dt
import sys
import tempfile
from pathlib import Path

SCENARIOS = (
    "supervisor_tick",
    "com_publish_receive",
    "logging_emit_drain",
    "recorder_capture_pwrite",
    "waitset_try_wait_drain",
)
DEFAULT_FILE = "quality/latency.tsv"
HEADER = [
    "# scenario",
    "method",
    "samples",
    "p50_ns",
    "p99_ns",
    "p99_9_ns",
    "max_ns",
    "repeats",
    "host",
    "cpu",
    "last_run",
]
MAX_AGE = _dt.timedelta(days=7)
MIN_SAMPLES = 10_000
MIN_REPEATS = 5
INTEGER_FIELDS = {
    "samples": 2,
    "p50_ns": 3,
    "p99_ns": 4,
    "p99_9_ns": 5,
    "max_ns": 6,
    "repeats": 7,
    "cpu": 9,
}


def parse_time(text: str) -> _dt.datetime | None:
    try:
        value = _dt.datetime.fromisoformat(text.replace("Z", "+00:00"))
    except ValueError:
        return None
    if value.tzinfo is None:
        value = value.replace(tzinfo=_dt.timezone.utc)
    return value


def scan(text: str) -> tuple[list[str], dict[str, dict[str, object]]]:
    """Return header/row errors and the parsed rows keyed by scenario."""
    errors: list[str] = []
    rows: dict[str, dict[str, object]] = {}
    lines = [line for line in text.splitlines() if line != ""]
    if not lines:
        return ["latency: the artifact is empty"], rows
    if lines[0].split("\t") != HEADER:
        errors.append("latency: header differs from the required schema")
    for number, raw in enumerate(lines[1:], start=2):
        cells = raw.split("\t")
        if len(cells) != len(HEADER):
            errors.append(
                f"latency:{number}: expected {len(HEADER)} tab-separated fields, got {len(cells)}")
            continue
        row: dict[str, object] = {"scenario": cells[0], "method": cells[1], "host": cells[8],
                                  "last_run": cells[10]}
        valid = True
        for name, index in INTEGER_FIELDS.items():
            cell = cells[index]
            try:
                value = int(cell)
            except ValueError:
                errors.append(f"latency:{number}: {name} '{cell}' is not an integer")
                valid = False
                continue
            if value < 0:
                errors.append(f"latency:{number}: {name} '{cell}' is negative")
                valid = False
            row[name] = value
        if not valid:
            continue
        if row["scenario"] in rows:
            errors.append(f"latency:{number}: duplicate scenario {row['scenario']}")
            continue
        rows[str(row["scenario"])] = row
    return errors, rows


def check(text: str, now: _dt.datetime) -> tuple[list[str], list[str]]:
    """Return (errors, warnings) for one artifact."""
    errors, rows = scan(text)
    for scenario in SCENARIOS:
        if scenario not in rows:
            errors.append(f"latency: scenario {scenario} has no row")
    for scenario in rows:
        if scenario not in SCENARIOS:
            errors.append(f"latency: unknown scenario {scenario}")

    methods = set()
    for scenario, row in rows.items():
        samples = row["samples"]
        repeats = row["repeats"]
        if isinstance(samples, int) and samples < MIN_SAMPLES:
            errors.append(
                f"latency: {scenario} samples {samples} is below the {MIN_SAMPLES} minimum")
        if isinstance(repeats, int) and repeats < MIN_REPEATS:
            errors.append(
                f"latency: {scenario} repeats {repeats} is below the {MIN_REPEATS} minimum")
        methods.add(str(row["method"]))
        stamp_text = str(row["last_run"])
        stamp = parse_time(stamp_text)
        if stamp is None:
            errors.append(f"latency: {scenario} last_run '{stamp_text}' is not an ISO timestamp")
        elif now - stamp > MAX_AGE:
            errors.append(
                f"latency: {scenario} last_run {stamp_text} is older than seven days "
                f"before {now.isoformat()}")

    warnings = []
    if len(methods) > 1:
        warnings.append(
            "latency: method differs between rows (" + ", ".join(sorted(methods)) +
            "); rows are not directly comparable")
    return errors, warnings


def report(rows: dict[str, dict[str, object]]) -> None:
    """Print the p99.9 per scenario and the host."""
    host = next(iter(rows.values()))["host"] if rows else "unknown"
    print(f"latency report (host {host}):")
    for scenario in SCENARIOS:
        row = rows.get(scenario)
        if row is not None:
            print(f"  {scenario}\tp99.9 {row['p99_9_ns']} ns")


def run(root: Path, path: Path, now: _dt.datetime, show_report: bool) -> int:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"latency: cannot read {path}: {error}", file=sys.stderr)
        return 2
    errors, rows = scan(text)
    if show_report:
        report(rows)
    errors, warnings = check(text, now)
    for message in warnings:
        print(message, file=sys.stderr)
    if errors:
        for message in errors:
            print(message)
        print(f"latency: {len(errors)} violation(s)")
        return 1
    print(f"latency: {len(SCENARIOS)} scenarios measured within seven days")
    return 0


def _artifact(now: _dt.datetime, samples: int = 10_000, repeats: int = 5,
              timestamp: _dt.datetime | None = None) -> str:
    stamp = (timestamp or now).isoformat().replace("+00:00", "Z")
    lines = ["\t".join(HEADER)]
    for index, scenario in enumerate(SCENARIOS):
        lines.append(
            f"{scenario}\tlatency-1\t{samples}\t100\t110\t120\t130\t{repeats}\trunner\t{index}\t{stamp}")
    return "\n".join(lines) + "\n"


def self_test() -> int:
    now = _dt.datetime(2026, 12, 13, 12, 0, tzinfo=_dt.timezone.utc)
    complete = _artifact(now)
    errors, _warnings = check(complete, now)
    if errors:
        print(f"self-test FAILED: a complete artifact was rejected ({errors[0]})")
        return 1

    missing = "\n".join(complete.splitlines()[:-1]) + "\n"
    if not any("has no row" in error for error in check(missing, now)[0]):
        print("self-test FAILED: a missing scenario was accepted")
        return 1

    stale = _artifact(now, timestamp=now - _dt.timedelta(days=8))
    if not any("older than seven days" in error for error in check(stale, now)[0]):
        print("self-test FAILED: a stale artifact was accepted")
        return 1

    short = _artifact(now, samples=9_999)
    if not any("below the 10000 minimum" in error for error in check(short, now)[0]):
        print("self-test FAILED: a short sample count was accepted")
        return 1

    few = _artifact(now, repeats=4)
    if not any("below the 5 minimum" in error for error in check(few, now)[0]):
        print("self-test FAILED: a short repeat count was accepted")
        return 1

    negative = _artifact(now).replace("\t100\t", "\t-1\t", 1)
    if not any("is negative" in error for error in check(negative, now)[0]):
        print("self-test FAILED: a negative value was accepted")
        return 1

    bad_header = "scenario\tmethod\n" + complete
    if not any("header differs" in error for error in check(bad_header, now)[0]):
        print("self-test FAILED: a bad header was accepted")
        return 1

    mixed = complete.replace("\tlatency-1\t", "\tlatency-2\t", 1)
    if not any("method differs" in warning for warning in check(mixed, now)[1]):
        print("self-test FAILED: a mixed method was not warned about")
        return 1

    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "latency.tsv"
        path.write_text(complete, encoding="utf-8")
        if run(Path(directory), path, now, show_report=False) != 0:
            print("self-test FAILED: run() rejected a complete artifact")
            return 1
    print("latency self-test: header, complete, missing, stale, short samples, short repeats, "
          "negative, mixed method and run checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--file", default=DEFAULT_FILE)
    parser.add_argument("--now", default=None)
    parser.add_argument("--report", action="store_true")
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
    return run(root, path, now, args.report)


if __name__ == "__main__":
    sys.exit(main())
