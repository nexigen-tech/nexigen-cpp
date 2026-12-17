#!/usr/bin/env python3
"""Enforce the flake policy: no retries, no expired quarantine, a rate ceiling.

Three rules, all named in `quality/definition-of-done`:

1. no gate command may contain a `--repeat until-pass` retry - a masked flake is
   not a pass;
2. every entry in `cmake/quarantine.tsv` has an owner, a reason and an ISO
   deadline, and the deadline has not passed;
3. when `quality/flake-report.tsv` exists, the measured flake rate must stay at
   or below the `flake.rate` floor in `quality/ratchet.tsv`.

Exit codes
----------
  0  the policy holds
  1  one or more violations (printed on stdout, one per line)
  2  usage error or an artefact could not be read

Usage
-----
  check_flake_policy.py [--root DIR] [--today YYYY-MM-DD] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import glob
import re
import sys
import tempfile
from pathlib import Path

QUARANTINE_FILE = "cmake/quarantine.tsv"
REPORT_FILE = "quality/flake-report.tsv"
RATCHET_FILE = "quality/ratchet.tsv"
RETRY_PATTERN = re.compile(r"until-pass")
DATE_PATTERN = re.compile(r"\d{4}-\d{2}-\d{2}")


def _iso_date(text: str) -> _dt.date | None:
    if not DATE_PATTERN.fullmatch(text):
        return None
    try:
        return _dt.date.fromisoformat(text)
    except ValueError:
        return None


def scan_retries(root: Path) -> list[str]:
    """Return a violation for every repeat-until-pass retry in the gate inputs."""
    errors: list[str] = []
    candidates = [root / "CMakeLists.txt"]
    candidates += sorted((root / ".github" / "workflows").glob("*.yml"))
    candidates += sorted((root / ".github" / "workflows").glob("*.yaml"))
    for path in candidates:
        if not path.is_file():
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
            if line.lstrip().startswith("#"):
                continue
            if RETRY_PATTERN.search(line):
                rel = path.relative_to(root)
                errors.append(
                    f"flake: retry masking at {rel}:{number}: {line.strip()}")
    return errors


def parse_quarantine(text: str, today: _dt.date) -> tuple[list[str], list[str]]:
    """Return (tests, errors) for one quarantine table."""
    errors: list[str] = []
    tests: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen and "test" in raw:
                header_seen = True
            continue
        if raw != raw.rstrip():
            errors.append(f"quarantine:{number}: trailing whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(
                f"quarantine:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        test, owner, deadline_text, reason = cells
        for label, cell in zip(("test", "owner", "deadline", "reason"), cells):
            if not cell.strip():
                errors.append(f"quarantine:{number}: {label} is empty")
        if not test.strip() or not owner.strip() or not reason.strip():
            continue
        if test in tests:
            errors.append(f"quarantine:{number}: duplicate test {test}")
        tests.append(test)
        deadline = _iso_date(deadline_text)
        if deadline is None:
            errors.append(
                f"quarantine:{number}: {test} deadline '{deadline_text}' is not an ISO date")
        elif deadline < today:
            errors.append(
                f"quarantine:{number}: {test} (owner {owner}) deadline "
                f"{deadline_text} has passed; fix the test or record a new date")
    if not header_seen:
        errors.append("quarantine: missing the '# test<TAB>owner<TAB>deadline<TAB>reason' header")
    return tests, errors


def parse_report(text: str) -> tuple[float, int, int]:
    """Return (rate per 1000 runs, total runs, total failures) for one report."""
    runs = failures = 0
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if number == 1 and cells[0] == "test":
            continue
        if len(cells) != 3:
            raise ValueError(f"report:{number}: expected test<TAB>runs<TAB>failures")
        try:
            runs += int(cells[1])
            failures += int(cells[2])
        except ValueError as error:
            raise ValueError(f"report:{number}: non-integer count") from error
    rate = 1000.0 * failures / runs if runs else 0.0
    return rate, runs, failures


def ratchet_floor(text: str) -> float | None:
    for raw in text.splitlines():
        if raw.startswith("#") or not raw:
            continue
        cells = raw.split("\t")
        if len(cells) >= 5 and cells[0] == "flake.rate":
            return float(cells[2])
    return None


def run(root: Path, today: _dt.date) -> int:
    errors = scan_retries(root)
    quarantine = root / QUARANTINE_FILE
    if quarantine.is_file():
        _tests, quarantine_errors = parse_quarantine(
            quarantine.read_text(encoding="utf-8"), today)
        errors.extend(quarantine_errors)
    else:
        errors.append(f"flake: quarantine table is missing: {QUARANTINE_FILE}")

    report = root / REPORT_FILE
    rate_text = "no flake report yet"
    if report.is_file():
        try:
            rate, runs, failures = parse_report(report.read_text(encoding="utf-8"))
        except ValueError as error:
            errors.append(f"flake: {error}")
        else:
            ratchet = root / RATCHET_FILE
            floor = None
            if ratchet.is_file():
                floor = ratchet_floor(ratchet.read_text(encoding="utf-8"))
            if floor is None:
                errors.append(f"flake: no flake.rate row in {RATCHET_FILE}")
            elif rate > floor:
                errors.append(
                    f"flake: measured rate {rate:.3f}/1000 ({failures}/{runs}) "
                    f"is above the ceiling {floor:.3f}/1000")
            else:
                rate_text = f"rate {rate:.3f}/1000 ({failures}/{runs}) at ceiling {floor:.3f}/1000"

    if errors:
        for message in errors:
            print(message)
        print(f"flake: {len(errors)} violation(s)")
        return 1
    print(f"flake: no retries, quarantine dated, {rate_text}")
    return 0


# --- self-test -------------------------------------------------------------

def self_test() -> int:
    today = _dt.date(2026, 12, 7)
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "quality").mkdir()
        (root / "cmake").mkdir()

        good = (
            "# test\towner\tdeadline\treason\n"
            "nexigen_state_client_tests\texec-team\t2026-12-21\tteardown flake\n"
        )
        tests, errors = parse_quarantine(good, today)
        if errors or tests != ["nexigen_state_client_tests"]:
            print(f"self-test FAILED: valid quarantine produced {errors}")
            return 1

        header_only = "# test\towner\tdeadline\treason\n"
        tests, errors = parse_quarantine(header_only, today)
        if errors or tests:
            print(f"self-test FAILED: header-only quarantine produced {errors}")
            return 1

        expired = good.replace("2026-12-21", "2026-12-01")
        _tests, errors = parse_quarantine(expired, today)
        if not any("has passed" in error and "exec-team" in error for error in errors):
            print(f"self-test FAILED: expired deadline not rejected: {errors}")
            return 1

        missing_owner = good.replace("exec-team", "")
        _tests, errors = parse_quarantine(missing_owner, today)
        if not any("owner is empty" in error for error in errors):
            print(f"self-test FAILED: empty owner not rejected: {errors}")
            return 1

        (root / "CMakeLists.txt").write_text(
            "add_test(NAME x COMMAND ctest --repeat until-pass:2)\n", encoding="utf-8")
        retry_errors = scan_retries(root)
        if not any("until-pass" in error for error in retry_errors):
            print(f"self-test FAILED: until-pass retry not rejected: {retry_errors}")
            return 1

        (root / "CMakeLists.txt").write_text("add_test(NAME x COMMAND true)\n",
                                             encoding="utf-8")
        if scan_retries(root):
            print("self-test FAILED: a clean CMakeLists was rejected")
            return 1

        (root / QUARANTINE_FILE).write_text(good, encoding="utf-8")
        (root / RATCHET_FILE).write_text(
            "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
            "flake.rate\t-\t0.5\t0.5\t-\t-\n", encoding="utf-8")
        report = root / REPORT_FILE
        report.write_text("test\truns\tfailures\nnexigen_state_client_tests\t1000\t6\n",
                          encoding="utf-8")
        if run(root, today) != 1:
            print("self-test FAILED: a rate above the ceiling did not fail")
            return 1
        report.write_text("test\truns\tfailures\nnexigen_state_client_tests\t2000\t1\n",
                          encoding="utf-8")
        if run(root, today) != 0:
            print("self-test FAILED: a rate at the ceiling did not pass")
            return 1
        (root / QUARANTINE_FILE).write_text(header_only, encoding="utf-8")
        report.unlink()
        if run(root, today) != 0:
            print("self-test FAILED: header-only quarantine rejected")
            return 1
        print("flake policy self-test: retry, expired deadline, empty owner, "
              "header-only table and rate ceiling checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--today", default=None, help="override today's ISO date")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(Path(args.root).resolve(), today)


if __name__ == "__main__":
    sys.exit(main())
