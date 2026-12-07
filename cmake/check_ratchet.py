#!/usr/bin/env python3
"""Enforce the single quality-threshold ratchet.

`quality/ratchet.tsv` is the only place a quality threshold lives. This gate
checks that the file is strict TSV, that every floor/target pair is coherent,
that every `adr` value names an existing decision record which mentions the
gate, and that no floor or target became *lower* than the value committed at
`HEAD`. A deliberate decrease is allowed only when the row carries an ADR that
names the gate, so a threshold can never drift silently.

Ratchet grammar
---------------
* the first non-empty line is exactly
  ``# gate<TAB>scope<TAB>floor<TAB>target<TAB>target_date<TAB>adr``;
* every later line has exactly six tab-separated fields, no surrounding or
  trailing whitespace, and no inline comment;
* ``gate`` matches ``a.b`` (lower-case dotted identifiers);
* ``floor`` and ``target`` are percentages in ``[0, 100]`` and
  ``target >= floor``;
* ``target_date`` is ``-`` or an ISO ``YYYY-MM-DD`` date; a target above the
  floor must carry a date;
* ``adr`` is ``-`` or a file name under ``docs/adr/`` whose text mentions the
  gate.

Exit codes
----------
  0  the file is valid and no gate was lowered without an ADR
  1  one or more violations (printed on stdout, one per line)
  2  usage error or the ratchet file could not be read

Usage
-----
  check_ratchet.py [--root DIR] [--file PATH] [--baseline PATH|--git-ref REF]
                   [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DEFAULT_FILE = "quality/ratchet.tsv"
DEFAULT_GIT_REF = "HEAD"
ADR_DIR = "docs/adr"
HEADER = ["# gate", "scope", "floor", "target", "target_date", "adr"]
GATE_PATTERN = re.compile(r"[a-z][a-z0-9]*(?:\.[a-z0-9][a-z0-9-]*)+")
NUMBER_PATTERN = re.compile(r"\d+(?:\.\d+)?")
ADR_PATTERN = re.compile(r"[0-9]{4}-[a-z0-9][a-z0-9-]*\.md")


class Row:
    """One parsed ratchet row."""

    __slots__ = ("gate", "scope", "floor", "target", "target_date", "adr", "line")

    def __init__(self, gate: str, scope: str, floor: float, target: float,
                 target_date: str, adr: str, line: int) -> None:
        self.gate = gate
        self.scope = scope
        self.floor = floor
        self.target = target
        self.target_date = target_date
        self.adr = adr
        self.line = line

    @property
    def key(self) -> tuple[str, str]:
        return (self.gate, self.scope)


def _is_iso_date(text: str) -> bool:
    if text == "-":
        return True
    try:
        _dt.date.fromisoformat(text)
    except ValueError:
        return False
    return bool(re.fullmatch(r"\d{4}-\d{2}-\d{2}", text))


def _mention(gate: str, text: str) -> bool:
    return gate in text


def parse(text: str, root: Path) -> tuple[list[Row], list[str]]:
    """Parse one ratchet text; return (rows, errors)."""
    errors: list[str] = []
    rows: list[Row] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if not header_seen:
            if raw != "\t".join(HEADER):
                errors.append(
                    f"ratchet:{number}: header must be "
                    "'# gate<TAB>scope<TAB>floor<TAB>target<TAB>target_date<TAB>adr'"
                )
            header_seen = True
            continue
        if raw != raw.rstrip():
            errors.append(f"ratchet:{number}: trailing whitespace is not allowed")
            continue
        if "#" in raw:
            errors.append(f"ratchet:{number}: inline comments are not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) != len(HEADER):
            errors.append(
                f"ratchet:{number}: expected {len(HEADER)} tab-separated fields, "
                f"got {len(cells)}"
            )
            continue
        gate, scope, floor_text, target_text, target_date, adr = cells
        for label, cell in zip(("gate", "scope", "floor", "target", "target_date", "adr"),
                               cells):
            if cell != cell.strip():
                errors.append(f"ratchet:{number}: {label} has surrounding whitespace")
        if not GATE_PATTERN.fullmatch(gate):
            errors.append(f"ratchet:{number}: invalid gate identifier '{gate}'")
            continue
        if scope == "":
            errors.append(f"ratchet:{number}: {gate} has an empty scope")
            continue
        if not NUMBER_PATTERN.fullmatch(floor_text):
            errors.append(f"ratchet:{number}: floor '{floor_text}' is not a percentage")
            continue
        if not NUMBER_PATTERN.fullmatch(target_text):
            errors.append(f"ratchet:{number}: target '{target_text}' is not a percentage")
            continue
        floor = float(floor_text)
        target = float(target_text)
        if floor > 100.0 or target > 100.0:
            errors.append(f"ratchet:{number}: percentages must not exceed 100")
            continue
        if target < floor:
            errors.append(
                f"ratchet:{number}: {gate} {scope}: target {target_text} is below "
                f"floor {floor_text}"
            )
            continue
        if not _is_iso_date(target_date):
            errors.append(f"ratchet:{number}: target_date '{target_date}' is not an ISO date")
            continue
        if target > floor and target_date == "-":
            errors.append(
                f"ratchet:{number}: {gate} {scope}: a target above the floor needs "
                "a target_date"
            )
            continue
        if adr != "-":
            if not ADR_PATTERN.fullmatch(adr):
                errors.append(f"ratchet:{number}: adr '{adr}' is not a docs/adr file name")
                continue
            adr_path = root / ADR_DIR / adr
            if not adr_path.is_file():
                errors.append(f"ratchet:{number}: adr file is missing: {ADR_DIR}/{adr}")
                continue
            if not _mention(gate, adr_path.read_text(encoding="utf-8")):
                errors.append(
                    f"ratchet:{number}: {ADR_DIR}/{adr} does not mention gate '{gate}'"
                )
                continue
        rows.append(Row(gate, scope, floor, target, target_date, adr, number))

    if not header_seen:
        errors.append("ratchet: missing the gate/scope/floor/target/target_date/adr header")

    seen: dict[tuple[str, str], int] = {}
    for row in rows:
        if row.key in seen:
            errors.append(
                f"ratchet:{row.line}: duplicate gate/scope {row.gate} {row.scope} "
                f"(first seen on line {seen[row.key]})"
            )
        seen.setdefault(row.key, row.line)
    return rows, errors


def compare(rows: list[Row], baseline: list[Row]) -> list[str]:
    """Return errors for gates removed or lowered relative to a baseline."""
    errors: list[str] = []
    now = {row.key: row for row in rows}
    for old in baseline:
        new = now.get(old.key)
        if new is None:
            errors.append(
                f"ratchet: {old.gate} {old.scope} was removed; remove it together with "
                "its gate script and record the decision in an ADR"
            )
            continue
        if new.floor < old.floor and new.adr == "-":
            errors.append(
                f"ratchet: {new.gate} {new.scope}: floor decreased from "
                f"{old.floor:g} to {new.floor:g} without an ADR"
            )
        if new.target < old.target and new.adr == "-":
            errors.append(
                f"ratchet: {new.gate} {new.scope}: target decreased from "
                f"{old.target:g} to {new.target:g} without an ADR"
            )
    return errors


def load_baseline(root: Path, baseline_path: str | None, git_ref: str,
                  ratchet_path: Path) -> list[Row]:
    """Load the baseline rows; an absent baseline is an empty list."""
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError:
            return []
    else:
        try:
            relative = ratchet_path.relative_to(root)
        except ValueError:
            relative = Path(DEFAULT_FILE)
        result = subprocess.run(
            ["git", "-C", str(root), "show", f"{git_ref}:{relative.as_posix()}"],
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            return []
        text = result.stdout
    rows, errors = parse(text, root)
    return [] if errors else rows


def run(root: Path, ratchet_path: Path, baseline_path: str | None,
        git_ref: str) -> int:
    try:
        text = ratchet_path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"ratchet: cannot read {ratchet_path}: {error}", file=sys.stderr)
        return 2
    rows, errors = parse(text, root)
    if not errors:
        baseline = load_baseline(root, baseline_path, git_ref, ratchet_path)
        errors = compare(rows, baseline)
    if errors:
        for message in errors:
            print(message)
        print(f"ratchet: {len(errors)} violation(s)")
        return 1
    print(f"ratchet: {len(rows)} gates accepted")
    return 0


# --- self-test -------------------------------------------------------------

_GOOD = (
    "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
    "coverage.total\t-\t92.0\t95.0\t2027-03-31\t-\n"
    "coverage.module\tcore\t96.0\t96.0\t-\t-\n"
)


def _expect(description: str, text: str, root: Path, needle: str) -> bool:
    _rows, errors = parse(text, root)
    if not errors:
        print(f"self-test FAILED: {description}: expected a violation, got none")
        return False
    if not any(needle in error for error in errors):
        print(f"self-test FAILED: {description}: no violation contained '{needle}': {errors}")
        return False
    return True


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / ADR_DIR).mkdir(parents=True)
        accepted = (
            "# A decision\r\n\r\n"
            "This ADR records the coverage.module exec decrease.\r\n"
        )
        (root / ADR_DIR / "0009-lower-exec.md").write_text(accepted, encoding="utf-8")

        rows, errors = parse(_GOOD, root)
        if errors:
            print(f"self-test FAILED: valid fixture produced {errors}")
            return 1
        if len(rows) != 2:
            print("self-test FAILED: valid fixture produced the wrong row count")
            return 1

        cases = [
            (
                "trailing whitespace",
                _GOOD.replace("core\t96.0\t96.0\t-\t-", "core\t96.0\t96.0\t-\t- "),
                "trailing whitespace",
            ),
            (
                "wrong field count",
                _GOOD + "flake.rate\t-\t0.5\t0.5\t-\n",
                "expected 6 tab-separated fields",
            ),
            (
                "missing ADR file",
                _GOOD + "mutation.score\tcore\t0.0\t65.0\t2027-03-31\t0010-missing.md\n",
                "adr file is missing",
            ),
            (
                "target below floor",
                _GOOD.replace("core\t96.0\t96.0", "core\t96.0\t90.0"),
                "target 90.0 is below floor 96.0",
            ),
            (
                "target above floor without date",
                _GOOD.replace("coverage.total\t-\t92.0\t95.0\t2027-03-31",
                              "coverage.total\t-\t92.0\t95.0\t-"),
                "needs a target_date",
            ),
            (
                "duplicate gate scope",
                _GOOD + "coverage.module\tcore\t97.0\t97.0\t-\t-\n",
                "duplicate gate/scope",
            ),
            (
                "inline comment",
                _GOOD + "flake.rate\t-\t0.5\t0.5\t-\t- # retry\n",
                "inline comments are not allowed",
            ),
        ]

        # The decrease fixture needs a baseline: parse it directly through
        # compare() so the self-test exercises the ratchet rule, not just syntax.
        baseline, baseline_errors = parse(_GOOD, root)
        if baseline_errors:
            print(f"self-test FAILED: baseline fixture produced {baseline_errors}")
            return 1

        failures = 0
        lowered = _GOOD.replace(
            "coverage.module\tcore\t96.0\t96.0\t-\t-",
            "coverage.module\tcore\t95.0\t95.0\t2027-03-31\t-",
        )
        lowered_rows, lowered_errors = parse(lowered, root)
        if lowered_errors:
            print(f"self-test FAILED: lowered fixture did not parse: {lowered_errors}")
            return 1
        decrease_errors = compare(lowered_rows, baseline)
        if not any("floor decreased" in error for error in decrease_errors):
            print(f"self-test FAILED: floor decrease not rejected: {decrease_errors}")
            failures += 1
        if "core" not in " ".join(decrease_errors):
            print(f"self-test FAILED: floor decrease did not name the gate: {decrease_errors}")
            failures += 1

        with_adr = lowered.replace(
            "coverage.module\tcore\t95.0\t95.0\t2027-03-31\t-",
            "coverage.module\tcore\t95.0\t95.0\t2027-03-31\t0009-lower-exec.md",
        )
        adr_rows, adr_errors = parse(with_adr, root)
        if adr_errors:
            print(f"self-test FAILED: ADR fixture did not parse: {adr_errors}")
            return 1
        if compare(adr_rows, baseline):
            print("self-test FAILED: an ADR-backed decrease was still rejected")
            failures += 1

        for description, text, needle in cases:
            if not _expect(description, text, root, needle):
                failures += 1
        if failures:
            return 1
        print(
            f"ratchet self-test: {len(cases) + 2} failing fixtures and "
            "2 passing fixtures checked"
        )
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--file", default=DEFAULT_FILE, help=f"ratchet TSV (default: {DEFAULT_FILE})")
    parser.add_argument(
        "--baseline",
        default=None,
        help="compare against this ratchet file instead of the HEAD revision",
    )
    parser.add_argument(
        "--git-ref",
        default=DEFAULT_GIT_REF,
        help=f"revision that holds the accepted baseline (default: {DEFAULT_GIT_REF})",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="run the embedded fixtures instead of scanning a tree",
    )
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    ratchet = Path(args.file)
    if not ratchet.is_absolute():
        ratchet = root / ratchet
    return run(root, ratchet, args.baseline, args.git_ref)


if __name__ == "__main__":
    sys.exit(main())
