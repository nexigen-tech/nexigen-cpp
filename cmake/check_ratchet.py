#!/usr/bin/env python3
"""Enforce the single quality-threshold ratchet.

`quality/ratchet.tsv` is the only place a quality threshold lives. This gate
checks that the file is strict TSV, that every floor/target pair is coherent,
that every `adr` value names an existing decision record which mentions the
gate, and that no floor or target became *lower* than the value committed at
`HEAD`. A deliberate decrease is allowed only when the row carries an ADR that
names the gate, so a threshold can never drift silently. A removed `gate`/`scope`
row is accepted only when an Accepted ADR under `docs/adr/` contains the exact
literal pair `<gate> <scope>`; a missing, non-accepted or partial-token ADR
still fails with the removal diagnostic.

The gate also parses `quality/traceability-risk.tsv` (one row per capability:
`capability<TAB>tier<TAB>floor<TAB>reason`, optional fifth column `adr`) and
compares its floors with the baseline at `HEAD`: a lowered capability floor or
a removed row for a capability that still has a spec fails; a deliberate
decrease is allowed only for standard/low tiers when the optional fifth-column
ADR exists under `docs/adr/` and mentions both `traceability.risk` and the
capability path, while a critical floor can never be lowered.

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

Risk registry grammar
---------------------
* the header is exactly ``# capability<TAB>tier<TAB>floor<TAB>reason``;
* every row has 4 or 5 tab-separated fields, no surrounding whitespace, a
  non-empty capability and reason, a known tier (critical/standard/low), a
  percentage floor in ``[0, 100]`` and an optional fifth-column ADR file name.

Exit codes
----------
  0  the files are valid and no floor was lowered without an ADR
  1  one or more violations (printed on stdout, one per line)
  2  usage error or the ratchet file could not be read

Usage
-----
  check_ratchet.py [--root DIR] [--file PATH] [--baseline PATH|--git-ref REF]
                   [--risk-file PATH] [--risk-baseline PATH] [--self-test]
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
RISK_FILE = "quality/traceability-risk.tsv"
ADR_DIR = "docs/adr"
HEADER = ["# gate", "scope", "floor", "target", "target_date", "adr"]
RISK_HEADER = ["# capability", "tier", "floor", "reason"]
RISK_TIERS = {"critical", "standard", "low"}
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


class RiskRow:
    """One parsed per-capability risk row."""

    __slots__ = ("capability", "tier", "floor", "reason", "adr", "line")

    def __init__(self, capability: str, tier: str, floor: float, reason: str,
                 adr: str, line: int) -> None:
        self.capability = capability
        self.tier = tier
        self.floor = floor
        self.reason = reason
        self.adr = adr
        self.line = line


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


STATUS_ACCEPTED = re.compile(
    r"^\s*(?:[-*]\s*)?(?:\*\*)?Status:?(?:\*\*)?\s*(?:\*\*)?Accepted(?:\*\*)?\s*$",
    re.IGNORECASE | re.MULTILINE,
)


def _accepted_adr_allows_removal(gate: str, scope: str, root: Path) -> bool:
    """Whether an Accepted ADR names the exact literal ``<gate> <scope>`` pair."""
    pair = f"{gate} {scope}"
    pattern = re.compile(
        r"(?<![A-Za-z0-9_./-])" + re.escape(pair) + r"(?![A-Za-z0-9_./-])"
    )
    adr_dir = root / ADR_DIR
    if not adr_dir.is_dir():
        return False
    for path in sorted(adr_dir.glob("*.md")):
        try:
            text = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        if STATUS_ACCEPTED.search(text) and pattern.search(text):
            return True
    return False


def compare(rows: list[Row], baseline: list[Row], root: Path) -> list[str]:
    """Return errors for gates removed or lowered relative to a baseline."""
    errors: list[str] = []
    now = {row.key: row for row in rows}
    for old in baseline:
        new = now.get(old.key)
        if new is None:
            if not _accepted_adr_allows_removal(old.gate, old.scope, root):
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


def parse_risk(text: str) -> tuple[list[RiskRow], list[str]]:
    """Parse one risk-registry text; return (rows, errors)."""
    errors: list[str] = []
    rows: list[RiskRow] = []
    seen: dict[str, int] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if not header_seen:
            if raw != "\t".join(RISK_HEADER):
                errors.append(
                    f"risk:{number}: header must be "
                    "'# capability<TAB>tier<TAB>floor<TAB>reason'"
                )
            header_seen = True
            continue
        if raw != raw.rstrip():
            errors.append(f"risk:{number}: trailing whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) not in (4, 5):
            errors.append(
                f"risk:{number}: expected 4 or 5 tab-separated fields, "
                f"got {len(cells)}"
            )
            continue
        capability, tier, floor_text, reason = cells[:4]
        adr = cells[4] if len(cells) == 5 else "-"
        if any(cell != cell.strip() for cell in cells):
            errors.append(f"risk:{number}: a field has surrounding whitespace")
            continue
        if not capability:
            errors.append(f"risk:{number}: empty capability")
            continue
        if tier not in RISK_TIERS:
            errors.append(
                f"risk:{number}: capability {capability}: unknown tier '{tier}'"
            )
            continue
        if not NUMBER_PATTERN.fullmatch(floor_text):
            errors.append(
                f"risk:{number}: capability {capability}: floor "
                f"'{floor_text}' is not a percentage"
            )
            continue
        floor = float(floor_text)
        if floor > 100.0:
            errors.append(
                f"risk:{number}: capability {capability}: floor must not exceed 100"
            )
            continue
        if not reason.strip():
            errors.append(
                f"risk:{number}: capability {capability}: missing reason"
            )
            continue
        if adr != "-" and not ADR_PATTERN.fullmatch(adr):
            errors.append(
                f"risk:{number}: capability {capability}: adr '{adr}' is not a "
                "docs/adr file name"
            )
            continue
        if capability in seen:
            errors.append(
                f"risk:{number}: duplicate capability {capability} "
                f"(first seen on line {seen[capability]})"
            )
            continue
        seen[capability] = number
        rows.append(RiskRow(capability, tier, floor, reason, adr, number))
    if not header_seen:
        errors.append(
            "risk: missing the capability/tier/floor/reason header"
        )
    return rows, errors


def _risk_adr_allows_decrease(row: RiskRow, capability: str, root: Path) -> bool:
    if row.adr == "-":
        return False
    adr_path = root / ADR_DIR / row.adr
    if not adr_path.is_file():
        return False
    text = adr_path.read_text(encoding="utf-8")
    return "traceability.risk" in text and capability in text


def compare_risk(rows: list[RiskRow], baseline: list[RiskRow],
                 root: Path) -> list[str]:
    """Return errors for risk rows removed or lowered relative to a baseline."""
    errors: list[str] = []
    now = {row.capability: row for row in rows}
    for old in baseline:
        new = now.get(old.capability)
        if new is None:
            spec = root / "openspec" / "specs" / old.capability / "spec.md"
            if spec.is_file():
                errors.append(
                    f"risk: capability {old.capability}: removed risk row for an "
                    "existing capability"
                )
            continue
        if new.floor < old.floor:
            if old.tier == "critical" or new.tier == "critical":
                errors.append(
                    f"risk: capability {new.capability}: critical floor decreased "
                    f"from {old.floor:g} to {new.floor:g}; critical floors must "
                    "remain 100"
                )
            elif not _risk_adr_allows_decrease(new, old.capability, root):
                errors.append(
                    f"risk: capability {new.capability}: floor decreased from "
                    f"{old.floor:g} to {new.floor:g} without an ADR"
                )
    return errors


def load_risk_baseline(root: Path, baseline_path: str | None, git_ref: str,
                       risk_path: Path) -> list[RiskRow]:
    """Load the baseline risk rows; an absent baseline is an empty list."""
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
            relative = risk_path.relative_to(root)
        except ValueError:
            relative = Path(RISK_FILE)
        result = subprocess.run(
            ["git", "-C", str(root), "show", f"{git_ref}:{relative.as_posix()}"],
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            return []
        text = result.stdout
    rows, errors = parse_risk(text)
    return [] if errors else rows


def run(root: Path, ratchet_path: Path, baseline_path: str | None,
        git_ref: str, risk_path: Path, risk_baseline_path: str | None) -> int:
    try:
        text = ratchet_path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"ratchet: cannot read {ratchet_path}: {error}", file=sys.stderr)
        return 2
    rows, errors = parse(text, root)
    if not errors:
        baseline = load_baseline(root, baseline_path, git_ref, ratchet_path)
        errors = compare(rows, baseline, root)
    risk_rows: list[RiskRow] = []
    risk_errors: list[str] = []
    try:
        risk_text = risk_path.read_text(encoding="utf-8")
    except OSError:
        risk_errors.append(f"risk: risk registry missing: {risk_path}")
    else:
        risk_rows, risk_errors = parse_risk(risk_text)
        if not risk_errors:
            risk_baseline = load_risk_baseline(
                root, risk_baseline_path, git_ref, risk_path)
            risk_errors = compare_risk(risk_rows, risk_baseline, root)
    errors = errors + risk_errors
    if errors:
        for message in errors:
            print(message)
        print(f"ratchet: {len(errors)} violation(s)")
        return 1
    print(f"ratchet: {len(rows)} gates accepted; "
          f"{len(risk_rows)} risk floors accepted")
    return 0


# --- self-test -------------------------------------------------------------

_GOOD = (
    "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
    "coverage.total\t-\t92.0\t95.0\t2027-03-31\t-\n"
    "coverage.module\tcore\t96.0\t96.0\t-\t-\n"
)
_GOOD_RISK = (
    "# capability\ttier\tfloor\treason\n"
    "core/result\tcritical\t100.0\tfixture reason\n"
    "ghost/old\tlow\t50.0\tretired fixture capability\n"
)


def _expect_risk(description: str, text: str, needle: str) -> bool:
    _rows, errors = parse_risk(text)
    if not errors:
        print(f"self-test FAILED: {description}: expected a violation, got none")
        return False
    if not any(needle in error for error in errors):
        print(f"self-test FAILED: {description}: no violation contained "
              f"'{needle}': {errors}")
        return False
    return True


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
        decrease_errors = compare(lowered_rows, baseline, root)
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
        if compare(adr_rows, baseline, root):
            print("self-test FAILED: an ADR-backed decrease was still rejected")
            failures += 1
        removals = (
            "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
            "coverage.total\t-\t92.0\t95.0\t2027-03-31\t-\n"
        )
        removed_rows, removed_errors = parse(removals, root)
        if removed_errors:
            print(f"self-test FAILED: removal fixture did not parse: {removed_errors}")
            return 1
        if not any("coverage.module core was removed" in error
                   for error in compare(removed_rows, baseline, root)):
            print("self-test FAILED: removed ratchet row without ADR was accepted")
            failures += 1
        accepted_removal = (
            "- **Status:** Accepted\n"
            "Retires the exact pair `coverage.module core`.\n"
        )
        (root / ADR_DIR / "0009-retire-core.md").write_text(
            accepted_removal, encoding="utf-8")
        if compare(removed_rows, baseline, root):
            print("self-test FAILED: Accepted ADR naming exact gate/scope did not allow removal")
            failures += 1
        proposed_removal = accepted_removal.replace("Accepted", "Proposed")
        (root / ADR_DIR / "0009-retire-core.md").write_text(
            proposed_removal, encoding="utf-8")
        if not any("coverage.module core was removed" in error
                   for error in compare(removed_rows, baseline, root)):
            print("self-test FAILED: non-Accepted ADR allowed ratchet row removal")
            failures += 1
        partial_removal = (
            "- **Status:** Accepted\n"
            "Retires the exact pair `coverage.module core_extra`.\n"
        )
        (root / ADR_DIR / "0009-retire-core.md").write_text(
            partial_removal, encoding="utf-8")
        if not any("coverage.module core was removed" in error
                   for error in compare(removed_rows, baseline, root)):
            print("self-test FAILED: partial gate/scope ADR allowed ratchet row removal")
            failures += 1

        for description, text, needle in cases:
            if not _expect(description, text, root, needle):
                failures += 1

        risk_failures = _risk_self_test(root)
        failures += risk_failures
        if failures:
            return 1
        print(
            f"ratchet self-test: {len(cases) + 2} failing fixtures and "
            f"2 passing fixtures checked; {len(_RISK_PARSE_CASES) + 5} failing "
            "risk fixtures and 4 passing risk fixtures checked"
        )
        return 0


_RISK_PARSE_CASES = [
    (
        "risk wrong header",
        _GOOD_RISK.replace("# capability\ttier\tfloor\treason",
                           "# capability\ttier\tfloor"),
        "header must be",
    ),
    (
        "risk wrong field count",
        _GOOD_RISK + "bad/row\tcritical\t0.0\n",
        "expected 4 or 5 tab-separated fields",
    ),
    (
        "risk surrounding whitespace",
        _GOOD_RISK + " core/x\tcritical\t0.0\treason\n",
        "surrounding whitespace",
    ),
    (
        "risk empty capability",
        _GOOD_RISK + "\tcritical\t0.0\treason\n",
        "empty capability",
    ),
    (
        "risk unknown tier",
        _GOOD_RISK + "core/x\turgent\t0.0\treason\n",
        "unknown tier",
    ),
    (
        "risk malformed floor",
        _GOOD_RISK + "core/x\tcritical\tabc\treason\n",
        "not a percentage",
    ),
    (
        "risk floor above 100",
        _GOOD_RISK + "core/x\tcritical\t101.0\treason\n",
        "must not exceed 100",
    ),
    (
        "risk missing reason",
        _GOOD_RISK + "core/x\tcritical\t0.0\t\t-\n",
        "missing reason",
    ),
    (
        "risk duplicate capability",
        _GOOD_RISK + "core/result\tstandard\t0.0\tduplicate reason\n",
        "duplicate capability core/result",
    ),
    (
        "risk malformed optional adr",
        _GOOD_RISK + "core/x\tcritical\t0.0\treason\tnot-an-adr.md\n",
        "not a docs/adr file name",
    ),
]


def _risk_self_test(root: Path) -> int:
    failures = 0
    spec = root / "openspec" / "specs" / "core" / "result"
    spec.mkdir(parents=True, exist_ok=True)
    (spec / "spec.md").write_text("# spec\n", encoding="utf-8")
    adrs = root / ADR_DIR
    adrs.mkdir(parents=True, exist_ok=True)
    (adrs / "0010-risk-decrease.md").write_text(
        "Lowers traceability.risk for capability core/result.\n",
        encoding="utf-8")
    (adrs / "0011-no-gate.md").write_text(
        "Lowers core/result coverage.\n", encoding="utf-8")
    (adrs / "0012-no-capability.md").write_text(
        "Lowers traceability.risk coverage.\n", encoding="utf-8")
    (adrs / "0014-risk-ghost.md").write_text(
        "Lowers traceability.risk for capability ghost/old.\n", encoding="utf-8")

    rows, errors = parse_risk(_GOOD_RISK)
    if errors:
        print(f"self-test FAILED: valid risk fixture produced {errors}")
        return 1
    if len(rows) != 2:
        print("self-test FAILED: valid risk fixture produced the wrong row count")
        return 1
    for description, text, needle in _RISK_PARSE_CASES:
        if not _expect_risk(description, text, needle):
            failures += 1

    baseline, baseline_errors = parse_risk(_GOOD_RISK)
    if baseline_errors:
        print(f"self-test FAILED: baseline risk fixture produced {baseline_errors}")
        return 1
    lowered = _GOOD_RISK.replace("core/result\tcritical\t100.0",
                                 "core/result\tcritical\t50.0")
    lowered_rows, lowered_errors = parse_risk(lowered)
    if lowered_errors:
        print(f"self-test FAILED: lowered risk fixture did not parse: {lowered_errors}")
        return 1
    decrease_errors = compare_risk(lowered_rows, baseline, root)
    if not any("floor decreased" in error for error in decrease_errors):
        print(f"self-test FAILED: risk floor decrease not rejected: {decrease_errors}")
        failures += 1
    if not any("core/result" in error and "100" in error and "50" in error
               for error in decrease_errors):
        print(f"self-test FAILED: risk decrease did not name capability/floors: "
              f"{decrease_errors}")
        failures += 1

    with_adr = lowered.replace(
        "core/result\tcritical\t50.0\tfixture reason",
        "core/result\tcritical\t50.0\tfixture reason\t0010-risk-decrease.md")
    adr_rows, adr_errors = parse_risk(with_adr)
    if adr_errors:
        print(f"self-test FAILED: risk ADR fixture did not parse: {adr_errors}")
        return 1
    critical_adr_errors = compare_risk(adr_rows, baseline, root)
    if not any("critical floor decreased" in error and "core/result" in error
               for error in critical_adr_errors):
        print(f"self-test FAILED: ADR-backed critical floor decrease was accepted: "
              f"{critical_adr_errors}")
        failures += 1
    low_adr = _GOOD_RISK.replace(
        "ghost/old\tlow\t50.0\tretired fixture capability",
        "ghost/old\tlow\t25.0\tretired fixture capability\t0014-risk-ghost.md")
    low_rows, low_errors = parse_risk(low_adr)
    if low_errors:
        print(f"self-test FAILED: low ADR fixture did not parse: {low_errors}")
        return 1
    if compare_risk(low_rows, baseline, root):
        print("self-test FAILED: an ADR-backed low decrease was still rejected")
        failures += 1

    for name in ("0011-no-gate.md", "0012-no-capability.md", "0013-missing.md"):
        rejected = lowered.replace(
            "core/result\tcritical\t50.0\tfixture reason",
            f"core/result\tcritical\t50.0\tfixture reason\t{name}")
        rejected_rows, rejected_errors = parse_risk(rejected)
        if rejected_errors:
            print(f"self-test FAILED: risk ADR {name} fixture did not parse: "
                  f"{rejected_errors}")
            return 1
        if not compare_risk(rejected_rows, baseline, root):
            print(f"self-test FAILED: risk ADR {name} decrease was accepted")
            failures += 1

    raised_baseline = (
        "# capability\ttier\tfloor\treason\n"
        "core/result\tstandard\t25.0\tfixture reason\n"
    )
    raised_rows, raised_errors = parse_risk(
        "# capability\ttier\tfloor\treason\n"
        "core/result\tcritical\t50.0\tfixture reason\n")
    base_rows, base_errors = parse_risk(raised_baseline)
    if raised_errors or base_errors:
        print("self-test FAILED: raised risk fixture did not parse")
        return 1
    if compare_risk(raised_rows, base_rows, root):
        print("self-test FAILED: a raised risk floor was rejected")
        failures += 1

    removed = "# capability\ttier\tfloor\treason\nghost/old\tlow\t50.0\treason\n"
    removed_rows, removed_errors = parse_risk(removed)
    if removed_errors:
        print(f"self-test FAILED: removed risk fixture did not parse: {removed_errors}")
        return 1
    removed_errors = compare_risk(removed_rows, baseline, root)
    if not any("removed risk row" in error and "core/result" in error
               for error in removed_errors):
        print(f"self-test FAILED: removed existing risk row not rejected: "
              f"{removed_errors}")
        failures += 1

    cleaned = "# capability\ttier\tfloor\treason\ncore/result\tcritical\t100.0\treason\n"
    cleaned_rows, cleaned_errors = parse_risk(cleaned)
    if cleaned_errors:
        print(f"self-test FAILED: cleaned risk fixture did not parse: {cleaned_errors}")
        return 1
    if compare_risk(cleaned_rows, baseline, root):
        print("self-test FAILED: removing a row for a gone capability was rejected")
        failures += 1
    return failures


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
        "--risk-file",
        default=RISK_FILE,
        help=f"per-capability risk TSV (default: {RISK_FILE})",
    )
    parser.add_argument(
        "--risk-baseline",
        default=None,
        help="compare the risk registry against this file instead of HEAD",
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
    risk = Path(args.risk_file)
    if not risk.is_absolute():
        risk = root / risk
    return run(root, ratchet, args.baseline, args.git_ref, risk,
               args.risk_baseline)


if __name__ == "__main__":
    sys.exit(main())
