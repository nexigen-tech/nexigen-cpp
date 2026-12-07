#!/usr/bin/env python3
"""Run clang-tidy over the configured translation units and enforce a baseline.

A new finding fails the gate. An accepted finding is listed in
`cmake/tidy-baseline.tsv` with an expiry date; an expired entry also fails, so
accepted debt has to be paid or explicitly renewed.

Baseline grammar
----------------
```
# path	line	check	deadline	reason
include/nexigen/core/example.hpp	42	bugprone-use-after-move	2027-03-31	accepted
```
`path` is repository-relative, `check` is the clang-tidy check name without the
`,warnings-as-errors` suffix, `deadline` is an ISO date.

Usage
-----
  check_tidy.py --build-dir <dir> [--baseline PATH] [--scope src|all]
                [--jobs N] [--self-test]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import datetime as _dt
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DEFAULT_BASELINE = "cmake/tidy-baseline.tsv"
HEADER = ["# path", "line", "check", "deadline", "reason"]
DIAGNOSTIC = re.compile(
    r"^(?P<path>[^:\n]+):(?P<line>\d+):(?P<column>\d+): "
    r"(?P<severity>warning|error): (?P<message>.*?) "
    r"\[(?P<check>[^\]]+)\]$")
DATE = re.compile(r"\d{4}-\d{2}-\d{2}")


def check_name(raw: str) -> str:
    return raw.split(",")[0].strip()


def load_entries(text: str) -> tuple[dict[tuple[str, int, str], tuple[str, str]], list[str]]:
    entries: dict[tuple[str, int, str], tuple[str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [c.strip().lstrip("#").strip() for c in raw.split("\t")] == [
                    "path", "line", "check", "deadline", "reason"]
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
        if not path.strip() or not check.strip() or not reason.strip():
            errors.append(f"baseline:{number}: path, check and reason are required")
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
        findings.append((relative, int(match.group("line")), check_name(match.group("check"))))
    return findings


def select_files(root: Path, database: Path, scope: str) -> list[dict]:
    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"tidy: cannot read {database}: {error}") from error
    prefixes = ("src/",) if scope == "src" else ("src/", "tests/", "tools/")
    selected: list[dict] = []
    seen: set[str] = set()
    for entry in entries:
        name = os.path.realpath(entry.get("file", ""))
        if name in seen:
            continue
        try:
            relative = Path(name).relative_to(root).as_posix()
        except ValueError:
            continue
        if not relative.startswith(prefixes):
            continue
        seen.add(name)
        selected.append(entry)
    return selected


def run_one(entry: dict, build_dir: Path) -> tuple[str, str]:
    try:
        result = subprocess.run(
            ["clang-tidy", "-p", str(build_dir), "--quiet", entry["file"]],
            cwd=entry["directory"], capture_output=True, text=True, timeout=900)
    except (OSError, subprocess.TimeoutExpired) as error:
        return entry["file"], f"error: {error}"
    return entry["file"], result.stdout + result.stderr


def run(root: Path, build_dir: Path, baseline_path: Path, scope: str, jobs: int) -> int:
    selected = select_files(root, build_dir / "compile_commands.json", scope)
    if not selected:
        print(f"tidy: no translation units for scope {scope}", file=sys.stderr)
        return 2

    accepted: dict[tuple[str, int, str], tuple[str, str]] = {}
    baseline_errors: list[str] = []
    if baseline_path.is_file():
        accepted, baseline_errors = load_entries(baseline_path.read_text(encoding="utf-8"))
    if baseline_errors:
        for message in baseline_errors:
            print(message)
        return 1

    today = _dt.date.today()
    findings: list[tuple[str, int, str]] = []
    failures: list[str] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as executor:
        for path, output in executor.map(lambda e: run_one(e, build_dir), selected):
            parsed = parse_findings(root, output)
            findings.extend(parsed)
            if not parsed and any("error:" in line for line in output.splitlines()):
                failures.append(f"tidy: {path} failed to analyze:\n{output[-2000:]}")

    errors: list[str] = list(failures)
    used: set[tuple[str, int, str]] = set()
    for path, line, check in findings:
        key = (path, line, check)
        if key not in accepted:
            errors.append(f"tidy: new finding {path}:{line} {check}")
            continue
        used.add(key)
        deadline = accepted[key][0]
        if _dt.date.fromisoformat(deadline) < today:
            errors.append(f"tidy: accepted finding {path}:{line} {check} expired on {deadline}")
    for key, (deadline, _reason) in accepted.items():
        if key not in used:
            if _dt.date.fromisoformat(deadline) < today:
                errors.append(f"tidy: expired baseline entry no longer observed: "
                              f"{key[0]}:{key[1]} {key[2]} ({deadline})")
            else:
                print(f"tidy: baseline entry no longer observed: {key[0]}:{key[1]} {key[2]}")
    if errors:
        for message in errors:
            print(message)
        print(f"tidy: {len(errors)} violation(s)")
        return 1
    print(f"tidy: {len(selected)} translation unit(s), {len(findings)} finding(s), "
          f"{len(used)} accepted")
    return 0


# --- self-test -------------------------------------------------------------

def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        good = (
            "# path\tline\tcheck\tdeadline\treason\n"
            "include/nexigen/core/a.hpp\t42\tbugprone-use-after-move\t2027-01-31\taccepted\n"
        )
        entries, errors = load_entries(good)
        if errors or len(entries) != 1:
            print(f"self-test FAILED: valid baseline produced {errors}")
            return 1
        key = ("include/nexigen/core/a.hpp", 42, "bugprone-use-after-move")
        if key not in entries:
            print("self-test FAILED: baseline key missing")
            return 1
        expired = good.replace("2027-01-31", "2026-01-01")
        entries, errors = load_entries(expired)
        if errors or not _dt.date.fromisoformat(entries[key][0]) < _dt.date(2026, 12, 8):
            print("self-test FAILED: expired baseline not detected")
            return 1
        bad = good + "include/nexigen/core/b.hpp\tx\tcheck\t2027-01-31\tr\n"
        _entries, errors = load_entries(bad)
        if not any("not an integer" in error for error in errors):
            print(f"self-test FAILED: malformed line accepted: {errors}")
            return 1
        sample = (f"{root}/include/nexigen/core/a.hpp:42:5: error: moved value "
                  "[bugprone-use-after-move,-warnings-as-errors]\n")
        parsed = parse_findings(root, sample)
        if parsed != [("include/nexigen/core/a.hpp", 42, "bugprone-use-after-move")]:
            print(f"self-test FAILED: diagnostic parsing produced {parsed}")
            return 1
        print("tidy self-test: baseline match, expiry, malformed line and parsing checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", default=None)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--scope", choices=("src", "all"), default="src")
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
    return run(root, Path(args.build_dir).resolve(), baseline, args.scope, args.jobs)


if __name__ == "__main__":
    sys.exit(main())
