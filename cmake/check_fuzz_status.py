#!/usr/bin/env python3
"""Enforce the fuzz status rules: every target ran, no recent crash.

`quality/fuzz-status.tsv` is written by the nightly matrix:

```
# target	last_run	last_crash_date	corpus_size
http_parse	2026-12-08T03:00:00Z	-	4
```

Rules:
* every known target has a row;
* `last_run` is within the last 48 hours (a target absent for 48 hours fails);
* if `last_crash_date` is a date, it is at least 30 days old (the clean window).

Usage:
  check_fuzz_status.py [--root DIR] [--file PATH] [--now ISO] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import sys
import tempfile
from pathlib import Path

TARGETS = ("http_parse", "eds_sdo", "nxrec_reader", "mcap_chunk", "settings_json",
           "schema_descriptor")
DEFAULT_FILE = "quality/fuzz-status.tsv"
HEADER = ["# target", "last_run", "last_crash_date", "corpus_size"]
CLEAN_WINDOW = _dt.timedelta(days=30)
MAX_AGE = _dt.timedelta(hours=48)


def parse_time(text: str) -> _dt.datetime | None:
    try:
        value = _dt.datetime.fromisoformat(text.replace("Z", "+00:00"))
    except ValueError:
        return None
    if value.tzinfo is None:
        value = value.replace(tzinfo=_dt.timezone.utc)
    return value


def scan(text: str) -> tuple[list[str], dict[str, tuple[str, str, int]]]:
    errors: list[str] = []
    rows: dict[str, tuple[str, str, int]] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")] == [
                    "target", "last_run", "last_crash_date", "corpus_size"]
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"fuzz:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        target, last_run, crash_date, corpus_size = cells
        try:
            size = int(corpus_size)
        except ValueError:
            errors.append(f"fuzz:{number}: corpus_size '{corpus_size}' is not an integer")
            continue
        if target in rows:
            errors.append(f"fuzz:{number}: duplicate target {target}")
        rows[target] = (last_run, crash_date, size)
    if not header_seen:
        errors.append("fuzz: missing the target/last_run/last_crash_date/corpus_size header")
    return errors, rows


def check(text: str, now: _dt.datetime) -> list[str]:
    errors, rows = scan(text)
    for target in TARGETS:
        if target not in rows:
            errors.append(f"fuzz: target {target} has no status row")
            continue
        last_run_text, crash_text, _size = rows[target]
        last_run = parse_time(last_run_text)
        if last_run is None:
            errors.append(f"fuzz: {target} last_run '{last_run_text}' is not an ISO timestamp")
        elif now - last_run > MAX_AGE:
            errors.append(
                f"fuzz: {target} last ran at {last_run_text}, more than 48 hours before {now.isoformat()}")
        if crash_text != "-":
            try:
                crash = _dt.date.fromisoformat(crash_text)
            except ValueError:
                errors.append(f"fuzz: {target} last_crash_date '{crash_text}' is not an ISO date")
            else:
                if now.date() - crash < CLEAN_WINDOW:
                    errors.append(
                        f"fuzz: {target} crashed on {crash_text}; the 30-day clean window is not met")
    return errors


def run(root: Path, path: Path, now: _dt.datetime) -> int:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"fuzz: cannot read {path}: {error}", file=sys.stderr)
        return 2
    errors = check(text, now)
    if errors:
        for message in errors:
            print(message)
        print(f"fuzz: {len(errors)} violation(s)")
        return 1
    print(f"fuzz: {len(TARGETS)} targets ran within 48 h and no crash is newer than 30 days")
    return 0


def self_test() -> int:
    now = _dt.datetime(2026, 12, 8, 12, 0, tzinfo=_dt.timezone.utc)
    header = "# target\tlast_run\tlast_crash_date\tcorpus_size\n"
    body = "".join(f"{target}\t2026-12-08T06:00:00Z\t-\t1\n" for target in TARGETS)
    if check(header + body, now):
        print("self-test FAILED: a fresh status was rejected")
        return 1

    stale = header + body.replace("2026-12-08T06:00:00Z", "2026-12-05T06:00:00Z", 1)
    if not any("more than 48 hours" in error for error in check(stale, now)):
        print("self-test FAILED: a stale target was accepted")
        return 1

    missing = header + "".join(f"{target}\t2026-12-08T06:00:00Z\t-\t1\n" for target in TARGETS[:-1])
    if not any("has no status row" in error for error in check(missing, now)):
        print("self-test FAILED: a missing target was accepted")
        return 1

    recent = header + body.replace(f"{TARGETS[0]}\t2026-12-08T06:00:00Z\t-",
                                   f"{TARGETS[0]}\t2026-12-08T06:00:00Z\t2026-12-01", 1)
    if not any("clean window" in error for error in check(recent, now)):
        print("self-test FAILED: a recent crash was accepted")
        return 1

    old = header + body.replace(f"{TARGETS[0]}\t2026-12-08T06:00:00Z\t-",
                                f"{TARGETS[0]}\t2026-12-08T06:00:00Z\t2026-10-01", 1)
    if check(old, now):
        print("self-test FAILED: a 30-day-old crash was rejected")
        return 1
    print("fuzz self-test: fresh, stale, missing, recent crash and clean window checked")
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
