#!/usr/bin/env python3
"""Check the generated numeric quality summary in docs/agents/quality-gates.md.

The summary lives between one pair of markers
(`<!-- quality-gates-summary:begin -->` / `<!-- quality-gates-summary:end -->`)
and is derived from repository authorities:

* `quality/ratchet.tsv` -- traceability floors/targets and row count;
* `quality/traceability-risk.tsv` -- risk tiers, row count and tier counts;
* `quality/scenario-map.tsv` -- bound scenarios and unique annotations;
* `openspec/specs/**/spec.md` -- capabilities and scenario headings;
* `cmake/header-closure-budget.tsv` -- header-closure registry row count;
* `cmake/test-size-budget.tsv` -- test-size registry row count.

Default check mode is read-only and fails closed on stale values, malformed or
missing authorities, duplicate scenario headings and missing/duplicate/nested/
unbalanced markers. `--write` rewrites only the bytes between existing markers
atomically and is idempotent. Diagnostics name the document line and field plus
the documented and computed values.

Usage:
  check_quality_gates_docs.py [--root DIR] [--write] [--self-test]

Exit codes: 0 clean, 1 violation, 2 usage/input error.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import os
import re
import sys
import tempfile
from collections import Counter
from pathlib import Path

SUMMARY_DOC = "docs/agents/quality-gates.md"
RATCHET = "quality/ratchet.tsv"
SCENARIO_MAP = "quality/scenario-map.tsv"
RISK = "quality/traceability-risk.tsv"
SPECS = "openspec/specs"
HEADER_CLOSURE = "cmake/header-closure-budget.tsv"
TEST_SIZE = "cmake/test-size-budget.tsv"

BEGIN_MARKER = "<!-- quality-gates-summary:begin -->"
END_MARKER = "<!-- quality-gates-summary:end -->"
RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr"
RISK_HEADER = "# capability\ttier\tfloor\treason"
MAP_HEADER = "# capability\tscenario\ttest\tsource\tline"
CLOSURE_HEADER = ["header", "budget", "note"]
TEST_SIZE_HEADER = ["file", "budget", "deadline", "reason"]

TIERS = ("critical", "standard", "low")
SCENARIO_RE = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
NUMBER_RE = re.compile(r"^\d+(?:\.\d+)?$")
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
ADR_RE = re.compile(r"^[0-9]{4}-[a-z0-9][a-z0-9-]*\.md$")
GATE_RE = re.compile(r"^[a-z][a-z0-9]*(?:\.[a-z0-9][a-z0-9-]*)+$")
CEILING_RE = re.compile(r"^#\s*ceiling\s+(\d+)\s*$")
CEILING_PREFIX_RE = re.compile(r"^#\s*ceiling\b")
ROW_RE = re.compile(r"^\|\s*`([^`]+)`\s*\|\s*(.*?)\s*\|\s*$")

FIELDS = (
    "ratchet_rows",
    "risk_rows",
    "risk_tiers",
    "traceability_bound_total",
    "traceability_share_pct",
    "traceability_floor_pct",
    "traceability_residual",
    "module_floor_measured",
    "tier_floor_target_measured",
    "scenario_map_rows",
    "scenario_map_unique_annotations",
    "scenario_headings_unique",
    "header_closure_rows",
    "test_size_rows",
)


def grouped_int(value: int) -> str:
    return f"{value:,}".replace(",", " ")


def normalize_value(text: str) -> str:
    """Ignore thousands grouping (space/comma) and cosmetic whitespace."""
    return re.sub(r"\s+", "", text.replace(",", ""))


def display_value(raw: str) -> str:
    value = raw.strip()
    if len(value) >= 2 and value[0] == "`" and value[-1] == "`":
        value = value[1:-1].strip()
    return value


def _iso_date(text: str) -> bool:
    if not DATE_RE.fullmatch(text):
        return False
    try:
        _dt.date.fromisoformat(text)
    except ValueError:
        return False
    return True


def _read(root: Path, relative: str, errors: list[str]) -> str | None:
    path = root / relative
    if not path.is_file():
        errors.append(f"{relative}: file not found")
        return None
    try:
        return path.read_text(encoding="utf-8")
    except OSError as error:
        errors.append(f"{relative}: cannot read: {error}")
        return None


def parse_ratchet(text: str) -> tuple[tuple[int, list[tuple[str, float, float, str, int]]] | None,
                                      list[str]]:
    errors: list[str] = []
    lines = text.splitlines()
    header_index = next((i for i, line in enumerate(lines) if line.strip()), None)
    if header_index is None:
        return None, [f"{RATCHET}: empty file"]
    if lines[header_index] != RATCHET_HEADER:
        return None, [f"{RATCHET}:{header_index + 1}: header must be {RATCHET_HEADER!r}"]
    rows = 0
    scenarios: list[tuple[str, float, float, str, int]] = []
    seen_scopes: dict[str, int] = {}
    for number, raw in enumerate(lines[header_index + 1:], start=header_index + 2):
        if raw == "":
            continue
        if raw.startswith("#"):
            errors.append(f"{RATCHET}:{number}: unexpected comment line")
            continue
        if raw != raw.strip():
            errors.append(f"{RATCHET}:{number}: surrounding whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) != 6:
            errors.append(f"{RATCHET}:{number}: expected 6 tab-separated fields, got {len(cells)}")
            continue
        gate, scope, floor_text, target_text, target_date, adr = cells
        if not GATE_RE.fullmatch(gate):
            errors.append(f"{RATCHET}:{number}: invalid gate identifier {gate!r}")
            continue
        if not scope:
            errors.append(f"{RATCHET}:{number}: empty scope")
            continue
        if not NUMBER_RE.fullmatch(floor_text) or not NUMBER_RE.fullmatch(target_text):
            errors.append(f"{RATCHET}:{number}: floor/target must be percentages")
            continue
        floor = float(floor_text)
        target = float(target_text)
        if not (0.0 <= floor <= 100.0 and 0.0 <= target <= 100.0):
            errors.append(f"{RATCHET}:{number}: percentages must be in [0, 100]")
            continue
        if target_date != "-" and not _iso_date(target_date):
            errors.append(f"{RATCHET}:{number}: target_date {target_date!r} is not an ISO date")
            continue
        if adr != "-" and not ADR_RE.fullmatch(adr):
            errors.append(f"{RATCHET}:{number}: adr {adr!r} is not a docs/adr file name")
            continue
        rows += 1
        if gate == "traceability.scenario":
            if scope in seen_scopes:
                errors.append(
                    f"{RATCHET}:{number}: duplicate traceability.scenario scope {scope!r} "
                    f"(first at line {seen_scopes[scope]})")
                continue
            seen_scopes[scope] = number
            scenarios.append((scope, floor, target, target_date, number))
    if errors:
        return None, errors
    return (rows, scenarios), []


def parse_risk(text: str) -> tuple[tuple[list[tuple[str, str, int]], dict[str, int]] | None,
                                   list[str]]:
    errors: list[str] = []
    lines = text.splitlines()
    header_index = next((i for i, line in enumerate(lines) if line.strip()), None)
    if header_index is None:
        return None, [f"{RISK}: empty file"]
    if lines[header_index] != RISK_HEADER:
        return None, [f"{RISK}:{header_index + 1}: header must be {RISK_HEADER!r}"]
    rows: list[tuple[str, str, int]] = []
    seen: set[str] = set()
    for number, raw in enumerate(lines[header_index + 1:], start=header_index + 2):
        if not raw.strip() or raw.startswith("#"):
            continue
        if raw != raw.strip():
            errors.append(f"{RISK}:{number}: surrounding whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) not in (4, 5):
            errors.append(f"{RISK}:{number}: expected 4 or 5 tab-separated fields, got {len(cells)}")
            continue
        capability, tier, floor_text, reason = cells[:4]
        adr = cells[4] if len(cells) == 5 else "-"
        if any(cell != cell.strip() for cell in cells):
            errors.append(f"{RISK}:{number}: surrounding whitespace is not allowed")
            continue
        if not capability:
            errors.append(f"{RISK}:{number}: empty capability")
            continue
        if capability in seen:
            errors.append(f"{RISK}:{number}: duplicate risk row for capability {capability}")
            continue
        seen.add(capability)
        if tier not in TIERS:
            errors.append(f"{RISK}:{number}: unknown tier {tier!r} for capability {capability}")
            continue
        if not NUMBER_RE.fullmatch(floor_text):
            errors.append(f"{RISK}:{number}: malformed floor {floor_text!r} for capability {capability}")
            continue
        floor = float(floor_text)
        if not (0.0 <= floor <= 100.0):
            errors.append(f"{RISK}:{number}: floor for capability {capability} outside [0, 100]")
            continue
        if not reason.strip():
            errors.append(f"{RISK}:{number}: missing reason for capability {capability}")
            continue
        if adr != "-" and not ADR_RE.fullmatch(adr):
            errors.append(f"{RISK}:{number}: malformed ADR file name {adr!r}")
            continue
        rows.append((capability, tier, number))
    if errors:
        return None, errors
    tier_counts = Counter(tier for _capability, tier, _line in rows)
    return (rows, {tier: tier_counts.get(tier, 0) for tier in TIERS}), []


def parse_specs(root: Path) -> tuple[dict[str, list[str]] | None, list[str]]:
    base = root / SPECS
    if not base.is_dir():
        return None, [f"{SPECS}: directory not found"]
    paths = sorted(path for path in base.rglob("spec.md") if path.is_file())
    if not paths:
        return None, [f"{SPECS}: no spec.md files found"]
    known: dict[str, list[str]] = {}
    errors: list[str] = []
    for path in paths:
        relative = path.relative_to(root).as_posix()
        capability = path.parent.relative_to(base).as_posix()
        names: list[str] = []
        first_line: dict[str, int] = {}
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
            match = SCENARIO_RE.match(line.strip())
            if match is None:
                continue
            heading = match.group(1)
            if heading in first_line:
                errors.append(
                    f"{relative}:{number}: duplicate scenario heading {heading!r} "
                    f"(first at line {first_line[heading]})")
            else:
                first_line[heading] = number
                names.append(heading)
        known[capability] = names
    if errors:
        return None, errors
    return known, []


def parse_scenario_map(text: str) -> tuple[list[tuple[str, str, str, str, int]] | None,
                                           list[str]]:
    errors: list[str] = []
    lines = text.splitlines()
    header_index = next((i for i, line in enumerate(lines) if line.strip()), None)
    if header_index is None:
        return None, [f"{SCENARIO_MAP}: empty file"]
    if lines[header_index] != MAP_HEADER:
        return None, [f"{SCENARIO_MAP}:{header_index + 1}: header must be {MAP_HEADER!r}"]
    rows: list[tuple[str, str, str, str, int]] = []
    seen: dict[tuple[str, str], int] = {}
    for number, raw in enumerate(lines[header_index + 1:], start=header_index + 2):
        if not raw.strip() or raw.startswith("#"):
            continue
        if raw != raw.strip():
            errors.append(f"{SCENARIO_MAP}:{number}: surrounding whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(
                f"{SCENARIO_MAP}:{number}: expected 5 tab-separated fields, got {len(cells)}")
            continue
        capability, scenario, test, source, line_text = cells
        if not capability or not scenario or not test or not source or not line_text:
            errors.append(f"{SCENARIO_MAP}:{number}: empty field")
            continue
        if not line_text.isdigit() or int(line_text) < 1:
            errors.append(f"{SCENARIO_MAP}:{number}: line {line_text!r} is not a positive integer")
            continue
        key = (capability, scenario)
        if key in seen:
            errors.append(
                f"{SCENARIO_MAP}:{number}: duplicate annotation for {capability}#{scenario} "
                f"(first at line {seen[key]})")
            continue
        seen[key] = number
        rows.append((capability, scenario, test, source, int(line_text)))
    if errors:
        return None, errors
    return rows, []


def parse_header_closure(text: str) -> tuple[int | None, list[str]]:
    errors: list[str] = []
    header_seen = False
    rows = 0
    for number, raw in enumerate(text.splitlines(), start=1):
        if not raw.strip():
            continue
        if raw.startswith("#"):
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == CLOSURE_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"{HEADER_CLOSURE}:{number}: expected 3 tab-separated fields, got {len(cells)}")
            continue
        header, budget_text, note = (cell.strip() for cell in cells)
        if not header or not note:
            errors.append(f"{HEADER_CLOSURE}:{number}: empty header or note")
            continue
        try:
            budget = int(budget_text)
        except ValueError:
            errors.append(f"{HEADER_CLOSURE}:{number}: budget {budget_text!r} is not an integer")
            continue
        if budget < 0:
            errors.append(f"{HEADER_CLOSURE}:{number}: negative budget")
            continue
        rows += 1
    if not header_seen:
        errors.append(f"{HEADER_CLOSURE}: missing header/budget/note header")
    if errors:
        return None, errors
    return rows, []


def parse_test_size(text: str) -> tuple[int | None, list[str]]:
    errors: list[str] = []
    header_seen = False
    ceiling: int | None = None
    rows = 0
    for number, raw in enumerate(text.splitlines(), start=1):
        if not raw.strip():
            continue
        if raw.startswith("#"):
            if CEILING_RE.match(raw.strip()):
                if ceiling is not None:
                    errors.append(f"{TEST_SIZE}:{number}: duplicate # ceiling row")
                else:
                    ceiling = int(CEILING_RE.match(raw.strip()).group(1))
                continue
            if CEILING_PREFIX_RE.match(raw.strip()):
                errors.append(f"{TEST_SIZE}:{number}: malformed # ceiling row")
                continue
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == TEST_SIZE_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"{TEST_SIZE}:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        file_text, budget_text, deadline, reason = (cell.strip() for cell in cells)
        if not file_text or not reason:
            errors.append(f"{TEST_SIZE}:{number}: empty file or reason")
            continue
        try:
            budget = int(budget_text)
        except ValueError:
            errors.append(f"{TEST_SIZE}:{number}: budget {budget_text!r} is not an integer")
            continue
        if budget <= 0:
            errors.append(f"{TEST_SIZE}:{number}: budget must be positive")
            continue
        if not _iso_date(deadline):
            errors.append(f"{TEST_SIZE}:{number}: deadline {deadline!r} is not YYYY-MM-DD")
            continue
        rows += 1
    if not header_seen:
        errors.append(f"{TEST_SIZE}: missing file/budget/deadline/reason header")
    if ceiling is None:
        errors.append(f"{TEST_SIZE}: missing # ceiling row")
    if errors:
        return None, errors
    return rows, []


def compute_fields(root: Path) -> tuple[dict[str, str] | None, list[str]]:
    errors: list[str] = []

    ratchet_text = _read(root, RATCHET, errors)
    risk_text = _read(root, RISK, errors)
    map_text = _read(root, SCENARIO_MAP, errors)
    closure_text = _read(root, HEADER_CLOSURE, errors)
    test_size_text = _read(root, TEST_SIZE, errors)
    specs, spec_errors = parse_specs(root)
    errors.extend(spec_errors)

    ratchet = risk = scenario_map = None
    closure_rows = test_size_rows = None
    if ratchet_text is not None:
        ratchet, parse_errors = parse_ratchet(ratchet_text)
        errors.extend(parse_errors)
    if risk_text is not None:
        risk, parse_errors = parse_risk(risk_text)
        errors.extend(parse_errors)
    if map_text is not None:
        scenario_map, parse_errors = parse_scenario_map(map_text)
        errors.extend(parse_errors)
    if closure_text is not None:
        closure_rows, parse_errors = parse_header_closure(closure_text)
        errors.extend(parse_errors)
    if test_size_text is not None:
        test_size_rows, parse_errors = parse_test_size(test_size_text)
        errors.extend(parse_errors)
    if errors or specs is None or ratchet is None or risk is None \
            or scenario_map is None or closure_rows is None or test_size_rows is None:
        return None, errors

    ratchet_rows, ratchet_scenarios = ratchet
    risk_rows, risk_tier_counts = risk
    risk_tier_by_capability = {capability: tier for capability, tier, _line in risk_rows}

    for capability, _tier, line in risk_rows:
        if capability not in specs:
            errors.append(
                f"{RISK}:{line}: capability {capability!r} is absent from {SPECS}")
    for capability in sorted(specs):
        if capability not in risk_tier_by_capability:
            errors.append(f"{RISK}: missing risk row for capability {capability}")

    for capability, scenario, _test, _source, line in scenario_map:
        if capability not in specs:
            errors.append(
                f"{SCENARIO_MAP}:{line}: unknown capability {capability!r}")
        elif scenario not in set(specs[capability]):
            errors.append(
                f"{SCENARIO_MAP}:{line}: unknown scenario {capability}#{scenario}")

    known_modules = {capability.split("/", 1)[0] for capability in specs}
    scope_rows: dict[str, tuple[float, float, str, int]] = {}
    module_scopes: list[str] = []
    for scope, floor, target, target_date, line in ratchet_scenarios:
        if scope == "-":
            pass
        elif scope in {f"tier:{tier}" for tier in TIERS}:
            pass
        elif scope in known_modules:
            module_scopes.append(scope)
        else:
            errors.append(
                f"{RATCHET}:{line}: unknown traceability.scenario scope {scope!r}")
            continue
        scope_rows[scope] = (floor, target, target_date, line)
    if "-" not in scope_rows:
        errors.append(f"{RATCHET}: missing global traceability.scenario scope '-'")
    for tier in TIERS:
        if f"tier:{tier}" not in scope_rows:
            errors.append(f"{RATCHET}: missing traceability.scenario scope 'tier:{tier}'")
    if errors:
        return None, errors

    capability_totals = {capability: len(names) for capability, names in specs.items()}
    total_headings = sum(capability_totals.values())
    if total_headings == 0:
        return None, [f"{SPECS}: no scenario headings found"]
    bound = len(scenario_map)
    unique_annotations = len(set(scenario_map))
    headings_unique = len({
        (capability, heading)
        for capability, names in specs.items()
        for heading in set(names)
    })
    share = 100.0 * bound / total_headings
    residual = total_headings - bound
    global_floor = scope_rows["-"][0]

    module_totals: Counter[str] = Counter()
    for capability, count in capability_totals.items():
        module_totals[capability.split("/", 1)[0]] += count
    module_bounds: Counter[str] = Counter(
        capability.split("/", 1)[0] for capability, *_rest in scenario_map)
    module_parts: list[str] = []
    for module in module_scopes:
        if module_totals[module] == 0:
            errors.append(f"{RATCHET}: module scope {module!r} has no scenario headings")
            continue
        measured = 100.0 * module_bounds[module] / module_totals[module]
        floor = scope_rows[module][0]
        module_parts.append(f"{module}={floor:.2f}/{measured:.2f}")

    tier_totals: Counter[str] = Counter()
    for capability, count in capability_totals.items():
        tier_totals[risk_tier_by_capability[capability]] += count
    tier_bounds: Counter[str] = Counter()
    for capability, _scenario, _test, _source, _line in scenario_map:
        tier_bounds[risk_tier_by_capability[capability]] += 1
    tier_parts: list[str] = []
    for tier in TIERS:
        floor, target, target_date, _line = scope_rows[f"tier:{tier}"]
        total = tier_totals[tier]
        measured = 100.0 * tier_bounds[tier] / total if total else 0.0
        tier_parts.append(
            f"{tier}={floor:.2f}/{target:.2f}/{target_date}/{measured:.2f}")

    if errors:
        return None, errors

    return {
        "ratchet_rows": grouped_int(ratchet_rows),
        "risk_rows": grouped_int(len(risk_rows)),
        "risk_tiers": ";".join(
            f"{tier}={risk_tier_counts[tier]}" for tier in TIERS),
        "traceability_bound_total": f"{grouped_int(bound)} / {grouped_int(total_headings)}",
        "traceability_share_pct": f"{share:.2f}",
        "traceability_floor_pct": f"{global_floor:.2f}",
        "traceability_residual": grouped_int(residual),
        "module_floor_measured": ";".join(module_parts),
        "tier_floor_target_measured": ";".join(tier_parts),
        "scenario_map_rows": grouped_int(len(scenario_map)),
        "scenario_map_unique_annotations": grouped_int(unique_annotations),
        "scenario_headings_unique": grouped_int(headings_unique),
        "header_closure_rows": grouped_int(closure_rows),
        "test_size_rows": grouped_int(test_size_rows),
    }, []


def render_table(fields: dict[str, str]) -> list[str]:
    lines = ["| Field | Value |", "|---|---|"]
    for key in FIELDS:
        lines.append(f"| `{key}` | {fields[key]} |")
    return lines


def locate_markers(text: str) -> tuple[int | None, int | None, list[str]]:
    lines = text.splitlines()
    begins = [index for index, line in enumerate(lines) if line.strip() == BEGIN_MARKER]
    ends = [index for index, line in enumerate(lines) if line.strip() == END_MARKER]
    errors: list[str] = []
    if not begins and not ends:
        return None, None, [f"{SUMMARY_DOC}:1: missing marker {BEGIN_MARKER}"]
    if not begins:
        return None, None, [
            f"{SUMMARY_DOC}:{ends[0] + 1}: unexpected marker {END_MARKER} "
            f"without {BEGIN_MARKER}"]
    if not ends:
        return None, None, [
            f"{SUMMARY_DOC}:{max(1, len(lines))}: missing marker {END_MARKER}"]
    if len(begins) > 1:
        for extra in begins[1:]:
            errors.append(
                f"{SUMMARY_DOC}:{extra + 1}: duplicate marker {BEGIN_MARKER} "
                f"(first at line {begins[0] + 1})")
    if len(ends) > 1:
        for extra in ends[1:]:
            errors.append(
                f"{SUMMARY_DOC}:{extra + 1}: duplicate marker {END_MARKER} "
                f"(first at line {ends[0] + 1})")
    if ends[0] < begins[0]:
        errors.append(
            f"{SUMMARY_DOC}:{ends[0] + 1}: unexpected marker {END_MARKER} before "
            f"{BEGIN_MARKER} at line {begins[0] + 1}")
    if errors:
        return None, None, errors
    return begins[0], ends[0], []


def check_summary_text(text: str, computed: dict[str, str]) -> list[str]:
    begin, end, errors = locate_markers(text)
    if errors or begin is None or end is None:
        return errors
    lines = text.splitlines()
    region = [
        (number + 1, lines[number])
        for number in range(begin + 1, end)
        if lines[number].strip()
    ]
    if len(region) < 2 or region[0][1].strip() != "| Field | Value |" \
            or region[1][1].strip() != "|---|---|":
        return [f"{SUMMARY_DOC}:{begin + 2}: malformed summary table"]
    documented: dict[str, tuple[str, str, int]] = {}
    actual_order: list[str] = []
    for number, line in region[2:]:
        match = ROW_RE.match(line.strip())
        if match is None:
            errors.append(f"{SUMMARY_DOC}:{number}: malformed summary table row")
            continue
        key = match.group(1)
        value = display_value(match.group(2))
        if key not in FIELDS:
            errors.append(f"{SUMMARY_DOC}:{number}: unknown summary field {key!r}")
            continue
        if key in documented:
            errors.append(
                f"{SUMMARY_DOC}:{number}: duplicate summary field {key!r} "
                f"(first at line {documented[key][2]})")
            continue
        documented[key] = (value, match.group(2).strip(), number)
        actual_order.append(key)
    for key in FIELDS:
        if key not in documented:
            errors.append(
                f"{SUMMARY_DOC}:{begin + 2}: {key}: documented <missing>, "
                f"computed {computed[key]}")
            continue
        value, display, number = documented[key]
        if normalize_value(value) != normalize_value(computed[key]):
            errors.append(
                f"{SUMMARY_DOC}:{number}: {key}: documented {display}, "
                f"computed {computed[key]}")
    expected_order = [key for key in FIELDS if key in documented]
    if actual_order != expected_order:
        for position, key in enumerate(actual_order):
            if position >= len(expected_order) or key != expected_order[position]:
                number = documented[key][2]
                errors.append(
                    f"{SUMMARY_DOC}:{number}: {key}: field order differs from "
                    "canonical summary table")
                break
    return errors


def rewrite_summary_text(text: str, fields: dict[str, str]) -> tuple[str | None, list[str]]:
    begin, end, errors = locate_markers(text)
    if errors or begin is None or end is None:
        return None, errors
    line_ends = text.splitlines(keepends=True)
    start = sum(len(line) for line in line_ends[:begin + 1])
    stop = sum(len(line) for line in line_ends[:end])
    newline = "\r\n" if "\r\n" in text else "\n"
    replacement = newline.join(render_table(fields)) + newline
    return text[:start] + replacement + text[stop:], []


def _atomic_write(path: Path, text: str) -> None:
    descriptor, temporary = tempfile.mkstemp(prefix=f"{path.name}.", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)
        os.chmod(temporary, path.stat().st_mode)
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def run_root(root: Path, write: bool) -> int:
    fields, errors = compute_fields(root)
    if errors or fields is None:
        for message in errors:
            print(message)
        print(f"quality-gates-docs: {len(errors)} error(s) in authorities")
        return 1
    doc_path = root / SUMMARY_DOC
    if not doc_path.is_file():
        print(f"{SUMMARY_DOC}: file not found")
        print("quality-gates-docs: 1 error(s) in authorities")
        return 1
    text = doc_path.read_text(encoding="utf-8")
    if write:
        new_text, marker_errors = rewrite_summary_text(text, fields)
        if marker_errors or new_text is None:
            for message in marker_errors:
                print(message)
            print(f"quality-gates-docs: {len(marker_errors)} violation(s)")
            return 1
        if new_text != text:
            _atomic_write(doc_path, new_text)
            print(f"quality-gates-docs: updated {SUMMARY_DOC}")
        else:
            print(f"quality-gates-docs: unchanged {SUMMARY_DOC}")
        return 0
    violations = check_summary_text(text, fields)
    if violations:
        for message in violations:
            print(message)
        print(f"quality-gates-docs: {len(violations)} violation(s)")
        return 1
    print(f"quality-gates-docs: ok ({len(FIELDS)} field(s) checked)")
    return 0


def _write_fixture(root: Path) -> None:
    def write(relative: str, text: str) -> None:
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    write("openspec/specs/demo/capability/spec.md",
          "# Capability\n\n"
          "## Purpose\n\nDemo.\n\n"
          "### Requirement: Demo\n\n"
          "#### Scenario: First\n\n- **WHEN** a\n- **THEN** b\n\n"
          "#### Scenario: Second\n\n- **WHEN** a\n- **THEN** b\n")
    write(RISK, RISK_HEADER + "\n"
          "demo/capability\tstandard\t50.0\tdemo reason\n")
    write(SCENARIO_MAP, MAP_HEADER + "\n"
          "demo/capability\tFirst\tdemo_test\ttests/demo_test.py\t10\n")
    write(RATCHET, RATCHET_HEADER + "\n"
          "coverage.total\t-\t90.0\t90.0\t-\t-\n"
          "traceability.scenario\t-\t50.0\t50.0\t-\t-\n"
          "traceability.scenario\tdemo\t50.0\t50.0\t-\t-\n"
          "traceability.scenario\ttier:critical\t0.0\t100.0\t2027-12-31\t-\n"
          "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-\n"
          "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-\n")
    write(HEADER_CLOSURE, "# header\tbudget\tnote\n"
          "# fixture registry\n"
          "demo.hpp\t10\tnote\n")
    write(TEST_SIZE, "# file\tbudget\tdeadline\treason\n"
          "# ceiling\t0\n")
    write(SUMMARY_DOC,
          f"# Doc\n\n{BEGIN_MARKER}\nstale\n{END_MARKER}\n\ntrailer\n")


def self_test() -> int:
    with tempfile.TemporaryDirectory(prefix="quality-gates-docs-selftest-") as directory:
        root = Path(directory)
        _write_fixture(root)
        if run_root(root, write=False) == 0:
            print("quality-gates-docs: self-test failed: stale region passed")
            return 1
        if run_root(root, write=True) != 0:
            print("quality-gates-docs: self-test failed: --write failed")
            return 1
        rewritten = (root / SUMMARY_DOC).read_text(encoding="utf-8")
        if not rewritten.startswith(f"# Doc\n\n{BEGIN_MARKER}\n") \
                or not rewritten.endswith(f"{END_MARKER}\n\ntrailer\n") \
                or "| `ratchet_rows` | 6 |" not in rewritten:
            print("quality-gates-docs: self-test failed: unexpected rewritten document")
            return 1
        if run_root(root, write=False) != 0:
            print("quality-gates-docs: self-test failed: check failed after --write")
            return 1
        if run_root(root, write=True) != 0:
            print("quality-gates-docs: self-test failed: second --write failed")
            return 1
        if (root / SUMMARY_DOC).read_text(encoding="utf-8") != rewritten:
            print("quality-gates-docs: self-test failed: --write is not idempotent")
            return 1
    print("quality-gates-docs: self-test ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--write", action="store_true",
                        help="rewrite only the marked summary region deterministically")
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    root = Path(arguments.root).resolve()
    if not root.is_dir():
        print(f"quality-gates-docs: root directory not found: {root}", file=sys.stderr)
        return 2
    return run_root(root, arguments.write)


if __name__ == "__main__":
    sys.exit(main())
