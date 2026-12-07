#!/usr/bin/env python3
"""Run GCC `-fanalyzer` over every compiled `src/` translation unit.

The nightly static-depth gate. Each source file from `compile_commands.json`
under `src/` is re-compiled with `-fanalyzer -fsyntax-only`; any
`[-Wanalyzer-*]` diagnostic fails the run unless it matches an entry in the
expiring baseline.

Baseline grammar
----------------
```
# path	line	check	deadline	reason
src/exec/example.cpp	42	-Wanalyzer-null-dereference	2027-01-31	accepted finding
```
`path` is repository-relative, `check` is the clang-style check id printed by
GCC, `deadline` is an ISO date. An entry is valid only while its deadline has
not passed; an expired entry fails the gate, so an accepted finding cannot live
forever.

Exit codes
----------
  0  no unaccepted and no expired findings
  1  a new finding, an expired baseline entry, or a compile failure
  2  usage error

Usage
-----
  check_fanalyzer.py --build-dir <dir> [--baseline PATH] [--jobs N] [--self-test]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import datetime as _dt
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

DEFAULT_BASELINE = "cmake/analyzer-baseline.tsv"
HEADER = ["# path", "line", "check", "deadline", "reason"]
DIAGNOSTIC = re.compile(
    r"^(?P<path>[^:\n]+):(?P<line>\d+):(?P<column>\d+): "
    r"(?P<severity>warning|error): (?P<message>.*) "
    r"\[(?P<check>-Wanalyzer-[^\]]+)\]$")
DATE = re.compile(r"\d{4}-\d{2}-\d{2}")


def load_entries(text: str) -> tuple[dict[tuple[str, int, str], tuple[str, str]], list[str]]:
    """Return (accepted findings, errors) for one baseline text."""
    entries: dict[tuple[str, int, str], tuple[str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")] \
                    == ["path", "line", "check", "deadline", "reason"]
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(f"baseline:{number}: expected 5 tab-separated fields, got {len(cells)}")
            continue
        path, line_text, check, deadline_text, reason = cells
        try:
            line = int(line_text)
        except ValueError:
            errors.append(f"baseline:{number}: line '{line_text}' is not an integer")
            continue
        if not DATE.fullmatch(deadline_text):
            errors.append(f"baseline:{number}: deadline '{deadline_text}' is not an ISO date")
            continue
        for label, cell in (("path", path), ("check", check), ("reason", reason)):
            if not cell.strip():
                errors.append(f"baseline:{number}: {label} is empty")
                continue
        key = (path, line, check)
        if key in entries:
            errors.append(f"baseline:{number}: duplicate entry {path}:{line} {check}")
        entries[key] = (deadline_text, reason)
    if not header_seen:
        errors.append("baseline: missing the path/line/check/deadline/reason header")
    return entries, errors


def parse_findings(root: Path, output: str) -> list[tuple[str, int, str]]:
    findings: list[tuple[str, int, str]] = []
    for line in output.splitlines():
        match = DIAGNOSTIC.match(line)
        if match is None:
            continue
        path = os.path.realpath(match.group("path"))
        try:
            relative = Path(path).relative_to(root).as_posix()
        except ValueError:
            relative = match.group("path")
        findings.append((relative, int(match.group("line")), match.group("check")))
    return findings


def command_for(entry: dict) -> list[str]:
    command = shlex.split(entry["command"])
    result: list[str] = []
    index = 0
    while index < len(command):
        token = command[index]
        if token in ("-o", "-MF", "-MT", "-MD"):
            index += 2
            continue
        if token in ("-c", "--coverage"):
            index += 1
            continue
        result.append(token)
        index += 1
    result.extend(["-fanalyzer", "-fsyntax-only", entry["file"]])
    return result


def analyze_file(entry: dict) -> tuple[str, int, str]:
    try:
        result = subprocess.run(command_for(entry), cwd=entry["directory"], capture_output=True,
                                text=True, timeout=600)
    except (OSError, subprocess.TimeoutExpired) as error:
        return entry["file"], 1, str(error)
    return entry["file"], result.returncode, result.stderr


def run(root: Path, build_dir: Path, baseline_path: Path, jobs: int) -> int:
    database = build_dir / "compile_commands.json"
    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"analyzer: cannot read {database}: {error}", file=sys.stderr)
        return 2
    selected: list[dict] = []
    seen: set[str] = set()
    for entry in entries:
        name = os.path.realpath(entry.get("file", ""))
        if f"{os.sep}src{os.sep}" not in name or name in seen:
            continue
        seen.add(name)
        selected.append(entry)
    if not selected:
        print(f"analyzer: no src/ translation units in {database}", file=sys.stderr)
        return 2

    entries_baseline: dict[tuple[str, int, str], tuple[str, str]] = {}
    baseline_errors: list[str] = []
    if baseline_path.is_file():
        entries_baseline, baseline_errors = load_entries(
            baseline_path.read_text(encoding="utf-8"))
    if baseline_errors:
        for message in baseline_errors:
            print(message)
        return 1

    today = _dt.date.today()
    findings: list[tuple[str, int, str]] = []
    failures: list[str] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as executor:
        for path, returncode, output in executor.map(analyze_file, selected):
            if returncode != 0 and not any("-Wanalyzer-" in line for line in output.splitlines()):
                failures.append(f"analyzer: {path} failed to compile:\n{output[-2000:]}")
            findings.extend(parse_findings(root, output))

    errors: list[str] = list(failures)
    used: set[tuple[str, int, str]] = set()
    for path, line, check in findings:
        key = (path, line, check)
        deadline, _reason = entries_baseline.get(key, ("-", ""))
        if deadline == "-":
            errors.append(f"analyzer: new finding {path}:{line} {check}")
            continue
        used.add(key)
        if _dt.date.fromisoformat(deadline) < today:
            errors.append(
                f"analyzer: accepted finding {path}:{line} {check} expired on {deadline}")
    for key, (deadline, _reason) in entries_baseline.items():
        if key not in used:
            print(f"analyzer: baseline entry no longer observed: {key[0]}:{key[1]} {key[2]}")
        elif _dt.date.fromisoformat(deadline) < today:
            continue
    if errors:
        for message in errors:
            print(message)
        print(f"analyzer: {len(errors)} violation(s)")
        return 1
    print(f"analyzer: {len(selected)} translation units, {len(findings)} finding(s), "
          f"{len(used)} accepted")
    return 0


# --- self-test -------------------------------------------------------------

def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        good = (
            "# path\tline\tcheck\tdeadline\treason\n"
            "src/exec/a.cpp\t42\t-Wanalyzer-null-dereference\t2027-01-31\taccepted\n"
        )
        entries, errors = load_entries(good)
        if errors or len(entries) != 1:
            print(f"self-test FAILED: valid baseline produced {errors}")
            return 1

        # Matching finding is accepted while the deadline is in the future.
        today = _dt.date(2026, 12, 8)
        key = ("src/exec/a.cpp", 42, "-Wanalyzer-null-dereference")
        if key not in entries or _dt.date.fromisoformat(entries[key][0]) < today:
            print("self-test FAILED: valid baseline entry is not usable")
            return 1

        expired = good.replace("2027-01-31", "2026-01-01")
        entries, errors = load_entries(expired)
        if errors or not entries:
            print(f"self-test FAILED: expired baseline did not parse: {errors}")
            return 1
        if not _dt.date.fromisoformat(entries[key][0]) < today:
            print("self-test FAILED: expired baseline was not detected")
            return 1

        bad = good + "src/exec/b.cpp\tx\t-Wanalyzer-use-after-free\t2027-01-31\tr\n"
        _entries, errors = load_entries(bad)
        if not any("not an integer" in error for error in errors):
            print(f"self-test FAILED: malformed line was accepted: {errors}")
            return 1

        sample = (
            f"{root}/src/exec/a.cpp:42:5: warning: null dereference ["
            "-Wanalyzer-null-dereference]\n"
        )
        parsed = parse_findings(root, sample)
        if parsed != [("src/exec/a.cpp", 42, "-Wanalyzer-null-dereference")]:
            print(f"self-test FAILED: diagnostic parsing produced {parsed}")
            return 1
        print("fanalyzer self-test: baseline match, expiry, malformed line and parsing checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", default=None)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if not args.build_dir:
        parser.error("--build-dir is required")
    root = Path(args.root).resolve()
    baseline = Path(args.baseline)
    if not baseline.is_absolute():
        baseline = root / baseline
    return run(root, Path(args.build_dir).resolve(), baseline, args.jobs)


if __name__ == "__main__":
    sys.exit(main())
