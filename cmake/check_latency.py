#!/usr/bin/env python3
"""Enforce the latency artifact schema and, in budget mode, the latency budget.

`quality/latency.tsv` is written by the nightly `scripts/run-latency.sh`:

```
# scenario	method	samples	p50_ns	p99_ns	p99_9_ns	max_ns	repeats	host	cpu	last_run
supervisor_tick	latency-1	10000	231	321	391	192249	5	runner	2	2026-12-13T03:10:00Z
```

Report-only rules:
* the header is exactly the spec header;
* every declared scenario has exactly one row and no unknown scenario appears;
* every numeric column is a non-negative integer;
* `samples` is at least 10 000 and `repeats` at least 5;
* every `last_run` is an ISO timestamp no older than seven days;
* a differing `method` between rows is a warning (the series is not directly
  comparable), not a failure.

Budget mode (`--budget`) adds:
* `quality/latency-budget.tsv` schema and one row per required
  `(scenario, metric)` pair;
* an absolute rule: measured p99.9 > `budget_ns` fails;
* a two-criteria regression rule over `quality/latency-history.tsv`: the latest
  five-run median (four prior + current) fails only when it exceeds the previous
  five-run median by both >15 % and >2σ of the previous five runs;
* nine prior runs per scenario, a matching `method`, no slack increase without
  an ADR, and no expired `target_date` without an ADR.

Usage:
  check_latency.py [--root DIR] [--file PATH] [--now ISO] [--report]
  check_latency.py [--root DIR] [--file PATH] [--now ISO] --budget
                   [--budget-file PATH] [--history PATH]
                   [--baseline PATH | --git-ref REF]
  check_latency.py --self-test
"""

from __future__ import annotations

import argparse
import datetime as _dt
import math
import re
import statistics
import subprocess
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
DEFAULT_BUDGET_FILE = "quality/latency-budget.tsv"
DEFAULT_HISTORY_FILE = "quality/latency-history.tsv"
DEFAULT_GIT_REF = "HEAD"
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
BUDGET_HEADER = [
    "# scenario",
    "metric",
    "budget_ns",
    "slack_pct",
    "target_date",
    "adr",
]
HISTORY_HEADER = ["# last_run", "method", "scenario", "p99_9_ns", "host", "cpu"]
REQUIRED_BUDGET_ROWS = tuple(
    [(scenario, "latency.p999") for scenario in SCENARIOS]
    + [("supervisor_tick", "jitter.p999")]
)
STARTING_SLACK_PCT = 25.0
REGRESSION_FRACTION = 0.15
REGRESSION_SIGMA = 2.0
WINDOW_SIZE = 5
REQUIRED_PRIOR_RUNS = 2 * WINDOW_SIZE - 1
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
GATE_NAME = "latency"
ADR_DIR = "docs/adr"
ADR_PATTERN = re.compile(r"[0-9]{4}-[a-z0-9][a-z0-9-]*\.md")
ISO_DATE_PATTERN = re.compile(r"\d{4}-\d{2}-\d{2}")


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


def _is_iso_date(text: str) -> bool:
    if not ISO_DATE_PATTERN.fullmatch(text):
        return False
    try:
        _dt.date.fromisoformat(text)
    except ValueError:
        return False
    return True


def _adr_problem(root: Path, adr: str) -> str | None:
    if not ADR_PATTERN.fullmatch(adr):
        return f"adr '{adr}' is not a docs/adr file name"
    path = root / ADR_DIR / adr
    if not path.is_file():
        return f"adr file is missing: {ADR_DIR}/{adr}"
    if GATE_NAME not in path.read_text(encoding="utf-8"):
        return f"{ADR_DIR}/{adr} does not mention gate '{GATE_NAME}'"
    return None


def parse_budget(text: str, root: Path) -> tuple[dict[tuple[str, str], dict[str, object]],
                                                   list[str]]:
    """Parse `quality/latency-budget.tsv`; return rows keyed by (scenario, metric)."""
    errors: list[str] = []
    rows: dict[tuple[str, str], dict[str, object]] = {}
    lines = [line for line in text.splitlines() if line != ""]
    if not lines:
        return {}, ["budget: the budget file is empty"]
    if lines[0].split("\t") != BUDGET_HEADER:
        errors.append("budget: header differs from the required schema")
    for number, raw in enumerate(lines[1:], start=2):
        cells = raw.split("\t")
        if len(cells) != len(BUDGET_HEADER):
            errors.append(
                f"budget:{number}: expected {len(BUDGET_HEADER)} tab-separated fields, "
                f"got {len(cells)}")
            continue
        scenario, metric, budget_text, slack_text, target_date, adr = cells
        if scenario not in SCENARIOS:
            errors.append(f"budget:{number}: unknown scenario '{scenario}'")
            continue
        if (scenario, metric) not in REQUIRED_BUDGET_ROWS:
            errors.append(f"budget:{number}: unknown metric '{metric}' for scenario '{scenario}'")
            continue
        try:
            budget_ns = int(budget_text)
        except ValueError:
            errors.append(f"budget:{number}: budget_ns '{budget_text}' is not an integer")
            continue
        if budget_ns < 0:
            errors.append(f"budget:{number}: budget_ns '{budget_text}' is negative")
            continue
        try:
            slack_pct = float(slack_text)
        except ValueError:
            errors.append(f"budget:{number}: slack_pct '{slack_text}' is not a number")
            continue
        if not math.isfinite(slack_pct) or slack_pct < 0.0 or slack_pct > 100.0:
            errors.append(f"budget:{number}: slack_pct '{slack_text}' is outside [0, 100]")
            continue
        if target_date != "-" and not _is_iso_date(target_date):
            errors.append(f"budget:{number}: target_date '{target_date}' is not an ISO date")
            continue
        if adr != "-":
            problem = _adr_problem(root, adr)
            if problem is not None:
                errors.append(f"budget:{number}: {problem}")
                continue
        key = (scenario, metric)
        if key in rows:
            errors.append(f"budget:{number}: duplicate row {scenario} {metric}")
            continue
        rows[key] = {
            "scenario": scenario,
            "metric": metric,
            "budget_ns": budget_ns,
            "slack_pct": slack_pct,
            "target_date": target_date,
            "adr": adr,
            "line": number,
        }
    for key in REQUIRED_BUDGET_ROWS:
        if key not in rows:
            errors.append(f"budget: missing row for {key[0]} {key[1]}")
    return rows, errors


def _parse_history(text: str) -> tuple[list[dict[str, object]], list[str]]:
    errors: list[str] = []
    rows: list[dict[str, object]] = []
    lines = [line for line in text.splitlines() if line != ""]
    if not lines:
        return [], ["history: the history file is empty"]
    if lines[0].split("\t") != HISTORY_HEADER:
        errors.append("history: header differs from the required schema")
    for number, raw in enumerate(lines[1:], start=2):
        cells = raw.split("\t")
        if len(cells) != len(HISTORY_HEADER):
            errors.append(
                f"history:{number}: expected {len(HISTORY_HEADER)} tab-separated fields, "
                f"got {len(cells)}")
            continue
        last_run, method, scenario, p99_text, host, cpu = cells
        if scenario not in SCENARIOS:
            errors.append(f"history:{number}: unknown scenario '{scenario}'")
            continue
        if not method:
            errors.append(f"history:{number}: empty method")
            continue
        try:
            p99_9 = int(p99_text)
        except ValueError:
            errors.append(f"history:{number}: p99_9_ns '{p99_text}' is not an integer")
            continue
        if p99_9 < 0:
            errors.append(f"history:{number}: p99_9_ns '{p99_text}' is negative")
            continue
        rows.append({
            "last_run": last_run,
            "method": method,
            "scenario": scenario,
            "p99_9_ns": p99_9,
            "host": host,
            "cpu": cpu,
        })
    return rows, errors


def _load_budget_baseline(root: Path, budget_path: Path, baseline_path: str | None,
                          git_ref: str) -> dict[tuple[str, str], dict[str, object]]:
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError:
            return {}
    else:
        try:
            relative = budget_path.relative_to(root)
        except ValueError:
            relative = Path(DEFAULT_BUDGET_FILE)
        result = subprocess.run(
            ["git", "-C", str(root), "show", f"{git_ref}:{relative.as_posix()}"],
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            return {}
        text = result.stdout
    rows, errors = parse_budget(text, root)
    return {} if errors else rows


def _compare_budget(rows: dict[tuple[str, str], dict[str, object]],
                    baseline: dict[tuple[str, str], dict[str, object]],
                    today: _dt.date) -> list[str]:
    errors: list[str] = []
    for key, row in rows.items():
        scenario = str(row["scenario"])
        metric = str(row["metric"])
        slack = float(row["slack_pct"])
        adr = str(row["adr"])
        if key not in baseline and slack > STARTING_SLACK_PCT and adr == "-":
            errors.append(
                f"budget: {scenario} {metric}: slack_pct {slack:g} exceeds the starting "
                f"{STARTING_SLACK_PCT:g} without an ADR")
        old = baseline.get(key)
        if old is not None and slack > float(old["slack_pct"]) and adr == "-":
            errors.append(
                f"budget: {scenario} {metric}: slack_pct increased from "
                f"{float(old['slack_pct']):g} to {slack:g} without an ADR")
        target_date = str(row["target_date"])
        if target_date != "-" and adr == "-":
            deadline = _dt.date.fromisoformat(target_date)
            if deadline < today:
                errors.append(
                    f"budget: {scenario} {metric}: target_date {target_date} expired before "
                    f"{today.isoformat()} without an ADR")
    return errors


def _method_error(scenario: str, methods: list[str]) -> str | None:
    distinct = sorted(set(methods))
    if len(distinct) <= 1:
        return None
    return (f"latency: {scenario} method mismatch across {' and '.join(distinct)}; "
            "provide a fresh baseline")


def _regression_check(scenario: str, history_rows: list[dict[str, object]],
                      current_p99: int, current_method: str) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    notes: list[str] = []
    if len(history_rows) < REQUIRED_PRIOR_RUNS:
        errors.append(
            f"latency: {scenario} history has {len(history_rows)} prior run(s), need "
            f"{REQUIRED_PRIOR_RUNS}; provide a complete history or a fresh baseline")
        return errors, notes
    methods = [current_method] + [str(row["method"]) for row in history_rows]
    mismatch = _method_error(scenario, methods)
    if mismatch is not None:
        errors.append(mismatch)
        return errors, notes
    prior = history_rows[-REQUIRED_PRIOR_RUNS:]
    previous_values = [int(row["p99_9_ns"]) for row in prior[:WINDOW_SIZE]]
    current_values = [int(row["p99_9_ns"]) for row in prior[WINDOW_SIZE:]] + [current_p99]
    previous_median = float(statistics.median(previous_values))
    current_median = float(statistics.median(current_values))
    delta = current_median - previous_median
    sigma = float(statistics.pstdev(previous_values))
    percentage = (delta / previous_median * 100.0) if previous_median > 0.0 else (
        math.inf if delta > 0.0 else 0.0)
    percent_exceeded = delta > REGRESSION_FRACTION * previous_median
    sigma_exceeded = delta > REGRESSION_SIGMA * sigma
    if percentage == math.inf:
        movement = f"movement {delta:.1f} ns from a zero baseline"
    else:
        movement = f"movement {percentage:.1f} %"
    if sigma > 0.0:
        sigma_text = f"{delta / sigma:.1f}σ"
    else:
        sigma_text = "0σ" if delta <= 0.0 else "above 0σ"
    if percent_exceeded and sigma_exceeded:
        errors.append(
            f"latency: regression: {scenario} current median {current_median:.1f} ns exceeds "
            f"previous median {previous_median:.1f} ns ({movement}, {sigma_text}; both >15 % "
            "and >2σ)")
    elif percent_exceeded or sigma_exceeded:
        notes.append(
            f"latency: {scenario} {movement} from previous median "
            f"{previous_median:.1f} ns ({sigma_text}); one bound exceeded, regression passes")
    else:
        notes.append(
            f"latency: {scenario} {movement} from previous median "
            f"{previous_median:.1f} ns ({sigma_text}); within both bounds")
    return errors, notes


def budget_report(rows: dict[tuple[str, str], dict[str, object]]) -> None:
    """Print each budget row with its slack percentage."""
    for key in REQUIRED_BUDGET_ROWS:
        row = rows.get(key)
        if row is None:
            continue
        print(
            f"latency budget: {row['scenario']}\t{row['metric']}\t"
            f"budget_ns={row['budget_ns']} slack={float(row['slack_pct']):g}% "
            f"target_date={row['target_date']} adr={row['adr']}")


def check_budget_text(text: str, now: _dt.datetime, budget_text: str, history_text: str,
                      root: Path,
                      baseline: dict[tuple[str, str], dict[str, object]] | None = None
                      ) -> tuple[list[str], list[str], dict[tuple[str, str], dict[str, object]]]:
    """Evaluate the budget file, absolute rule and regression rule.

    Returns `(errors, notes, budget_rows)`. The artifact schema and freshness
    check is expected to have run separately (or be included by the caller).
    """
    errors: list[str] = []
    notes: list[str] = []
    budget_rows, budget_errors = parse_budget(budget_text, root)
    errors.extend(budget_errors)
    if baseline is None:
        baseline = {}
    errors.extend(_compare_budget(budget_rows, baseline, now.date()))

    _artifact_errors, artifact_rows = scan(text)
    for key in REQUIRED_BUDGET_ROWS:
        row = budget_rows.get(key)
        if row is None:
            continue
        scenario = str(row["scenario"])
        metric = str(row["metric"])
        artifact_row = artifact_rows.get(scenario)
        if artifact_row is None or not isinstance(artifact_row.get("p99_9_ns"), int):
            continue
        measured = int(artifact_row["p99_9_ns"])
        budget_ns = int(row["budget_ns"])
        if measured > budget_ns:
            errors.append(
                f"latency: {scenario} {metric} measured {measured} ns exceeds budget "
                f"{budget_ns} ns")

    history_rows, history_errors = _parse_history(history_text)
    errors.extend(history_errors)
    if not history_errors:
        for scenario in SCENARIOS:
            artifact_row = artifact_rows.get(scenario)
            if artifact_row is None or not isinstance(artifact_row.get("p99_9_ns"), int):
                continue
            scenario_history = [row for row in history_rows if row["scenario"] == scenario]
            current_p99 = int(artifact_row["p99_9_ns"])
            current_method = str(artifact_row["method"])
            # The nightly job appends the validated current run before calling
            # the budget gate. When the history already ends with this exact
            # current run (10+ rows), drop that appended copy so it is not
            # counted twice in the two five-run windows.
            if len(scenario_history) >= REQUIRED_PRIOR_RUNS + 1:
                last = scenario_history[-1]
                if (str(last["last_run"]) == str(artifact_row["last_run"]) and
                        str(last["method"]) == current_method and
                        int(last["p99_9_ns"]) == current_p99):
                    scenario_history = scenario_history[:-1]
            scenario_errors, scenario_notes = _regression_check(
                scenario, scenario_history, current_p99, current_method)
            errors.extend(scenario_errors)
            notes.extend(scenario_notes)
    return errors, notes, budget_rows


def report(rows: dict[str, dict[str, object]]) -> None:
    """Print the p99.9 per scenario and the host."""
    host = next(iter(rows.values()))["host"] if rows else "unknown"
    print(f"latency report (host {host}):")
    for scenario in SCENARIOS:
        row = rows.get(scenario)
        if row is not None:
            print(f"  {scenario}\tp99.9 {row['p99_9_ns']} ns")


def run(root: Path, path: Path, now: _dt.datetime, show_report: bool,
        budget: bool = False, budget_path: Path | None = None,
        history_path: Path | None = None, baseline_path: str | None = None,
        git_ref: str = DEFAULT_GIT_REF) -> int:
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
    if not budget:
        if errors:
            for message in errors:
                print(message)
            print(f"latency: {len(errors)} violation(s)")
            return 1
        print(f"latency: {len(SCENARIOS)} scenarios measured within seven days")
        return 0

    if budget_path is None:
        budget_path = root / DEFAULT_BUDGET_FILE
    if history_path is None:
        history_path = root / DEFAULT_HISTORY_FILE
    try:
        budget_text = budget_path.read_text(encoding="utf-8")
    except OSError as error:
        errors.append(f"latency: cannot read budget file {budget_path}: {error}")
        budget_text = ""
    try:
        history_text = history_path.read_text(encoding="utf-8")
    except OSError:
        errors.append(
            f"latency: history file {history_path} is missing; provide a complete history "
            "or a fresh baseline")
        history_text = None

    budget_rows: dict[tuple[str, str], dict[str, object]] = {}
    if budget_text:
        baseline = _load_budget_baseline(root, budget_path, baseline_path, git_ref)
        budget_errors, notes, budget_rows = check_budget_text(
            text, now, budget_text, history_text or "", root, baseline)
        errors.extend(budget_errors)
        if history_text is None:
            # Keep the missing-history diagnostic even if the empty history
            # also produced schema errors.
            errors = [e for e in errors if not e.startswith("history: the history file is empty")]
        if budget_rows:
            budget_report(budget_rows)
        for message in notes:
            print(message)
    if errors:
        for message in errors:
            print(message)
        print(f"latency: {len(errors)} violation(s)")
        return 1
    print(f"latency: budget gate passed for {len(SCENARIOS)} scenarios")
    return 0


def _artifact(now: _dt.datetime, samples: int = 10_000, repeats: int = 5,
              timestamp: _dt.datetime | None = None, p99_9: int = 120,
              method: str = "latency-1") -> str:
    stamp = (timestamp or now).isoformat().replace("+00:00", "Z")
    lines = ["\t".join(HEADER)]
    for index, scenario in enumerate(SCENARIOS):
        lines.append(
            f"{scenario}\t{method}\t{samples}\t100\t110\t{p99_9}\t130\t{repeats}\trunner\t"
            f"{index}\t{stamp}")
    return "\n".join(lines) + "\n"


def _budget(now: _dt.datetime, budget_ns: int = 130, slack: float = 25.0,
            target_date: str = "-", adr: str = "-") -> str:
    lines = ["\t".join(BUDGET_HEADER)]
    for scenario, metric in REQUIRED_BUDGET_ROWS:
        lines.append(
            f"{scenario}\t{metric}\t{budget_ns}\t{slack:g}\t{target_date}\t{adr}")
    return "\n".join(lines) + "\n"


def _history(now: _dt.datetime, values: dict[str, list[int]] | None = None,
             method: str = "latency-1") -> str:
    lines = ["\t".join(HISTORY_HEADER)]
    stamp = now.isoformat().replace("+00:00", "Z")
    for scenario in SCENARIOS:
        series = (values or {}).get(scenario, [100, 100, 100, 100, 100, 100, 100, 100, 100])
        for value in series:
            lines.append(f"{stamp}\t{method}\t{scenario}\t{value}\trunner\t0")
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
        root = Path(directory)
        (root / ADR_DIR).mkdir(parents=True)
        (root / ADR_DIR / "0039-latency-budget.md").write_text(
            "latency budget gate decision\n", encoding="utf-8")
        path = root / "latency.tsv"
        path.write_text(complete, encoding="utf-8")
        if run(root, path, now, show_report=False) != 0:
            print("self-test FAILED: run() rejected a complete artifact")
            return 1

        budget_text = _budget(now)
        history_text = _history(now)
        errors, _notes, _rows = check_budget_text(
            complete, now, budget_text, history_text, root)
        if errors:
            print(f"self-test FAILED: a clean budget run failed ({errors[0]})")
            return 1

        breach = _artifact(now, p99_9=521)
        errors, _notes, _rows = check_budget_text(
            breach, now, budget_text, history_text, root)
        if not any("supervisor_tick" in e and "budget" in e and "521" in e
                   for e in errors):
            print("self-test FAILED: an absolute budget breach was accepted")
            return 1

        # Previous five are 100 ns with zero sigma; latest four prior runs and
        # the current run are 120 ns -> current median +20 % and >2σ.
        noisy = {scenario: [100, 100, 100, 100, 100,
                            120, 120, 120, 120] for scenario in SCENARIOS}
        erratic = {scenario: [100, 50, 150, 100, 100,
                              125, 125, 125, 125] for scenario in SCENARIOS}
        fine_budget = _budget(now, budget_ns=1000)
        errors, notes, _rows = check_budget_text(
            _artifact(now, p99_9=120), now, fine_budget, _history(now, noisy), root)
        if not any("regression" in e for e in errors):
            print("self-test FAILED: a two-criteria regression was accepted")
            return 1
        # One bound only: 25 % move with sigma ~31.6 ns, so 2σ passes.
        errors, notes, _rows = check_budget_text(
            _artifact(now, p99_9=125), now, fine_budget, _history(now, erratic), root)
        if errors or not any("one bound exceeded" in note for note in notes):
            print(f"self-test FAILED: a one-bound movement did not report as pass ({errors})")
            return 1
        # 16 % move with previous values tightly clustered enough that 2σ is
        # ~0.8 ns -> both bounds fail.
        tight = {scenario: [100, 100, 100, 100, 101,
                            116, 116, 116, 116] for scenario in SCENARIOS}
        errors, _notes, _rows = check_budget_text(
            _artifact(now, p99_9=116), now, fine_budget, _history(now, tight), root)
        if not any("regression" in e for e in errors):
            print("self-test FAILED: both tight bounds did not fail")
            return 1
        short_history = _history(now, {scenario: [100] * 8 for scenario in SCENARIOS})
        errors, _notes, _rows = check_budget_text(
            complete, now, fine_budget, short_history, root)
        if not any("complete history or a fresh baseline" in e for e in errors):
            print("self-test FAILED: insufficient history was accepted")
            return 1
        method_history = _history(now, method="latency-2")
        errors, _notes, _rows = check_budget_text(
            complete, now, fine_budget, method_history, root)
        if not any("latency-1" in e and "latency-2" in e and "fresh baseline" in e
                   for e in errors):
            print("self-test FAILED: a mixed method history was accepted")
            return 1
        # Slack increase vs baseline without ADR.
        baseline = parse_budget(budget_text, root)[0]
        raised = parse_budget(_budget(now, slack=30.0), root)[0]
        if not any("slack_pct increased" in e
                   for e in _compare_budget(raised, baseline, now.date())):
            print("self-test FAILED: a slack increase without ADR was accepted")
            return 1
        # Expired target date without ADR.
        expired = parse_budget(_budget(now, target_date="2026-01-01"), root)[0]
        if not any("expired" in e for e in _compare_budget(expired, {}, now.date())):
            print("self-test FAILED: an expired target date without ADR was accepted")
            return 1
        expired_adr = parse_budget(
            _budget(now, target_date="2026-01-01", adr="0039-latency-budget.md"),
            root)[0]
        if any("expired" in e for e in _compare_budget(expired_adr, {}, now.date())):
            print("self-test FAILED: an expired target date with ADR was rejected")
            return 1
    print("latency self-test: header, complete, missing, stale, short samples, short repeats, "
          "negative, mixed method, absolute breach, two-criteria regression, one bound, "
          "insufficient history, mixed method history, slack increase, expired target date "
          "and run checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--file", default=DEFAULT_FILE)
    parser.add_argument("--now", default=None)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--budget", action="store_true",
                        help="enforce the budget and regression rules")
    parser.add_argument("--budget-file", default=None)
    parser.add_argument("--history", default=None)
    parser.add_argument("--baseline", default=None,
                        help="budget baseline file (default: git show HEAD:<budget-file>)")
    parser.add_argument("--git-ref", default=DEFAULT_GIT_REF)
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
    budget_path = None
    if args.budget_file:
        budget_path = Path(args.budget_file)
        if not budget_path.is_absolute():
            budget_path = root / budget_path
    history_path = None
    if args.history:
        history_path = Path(args.history)
        if not history_path.is_absolute():
            history_path = root / history_path
    return run(root, path, now, args.report, budget=args.budget, budget_path=budget_path,
               history_path=history_path, baseline_path=args.baseline, git_ref=args.git_ref)


if __name__ == "__main__":
    sys.exit(main())
