#!/usr/bin/env python3
"""Run the release bar and emit one report.

The report (`quality/release-bar.tsv`) names every gate and its verdict:

```
# gate	verdict	detail
coverage	PASS	...
measurement	PASS	...
...
```

Verdicts are `PASS`, `FAIL`, or `SKIP` (an artifact-only gate whose nightly
report is absent). The script exits non-zero when any gate fails; a skip is
reported but does not hide a failure.

The `header-cost` gate runs `cmake/measure_header_cost.py` against
`build-release-com` into a temporary file and fails when the tool fails, a row
is malformed, or a sample exceeds the hard bound (`header-cost-metrics`,
ADR 0030). It parses the nine-column protocol rows (ADR 0060), reports the
sample median/p95 and the worst spread with its header, and does not compare
against the recorded medians or gate on spread, because the runners vary by
more than the improvements we chase. A runner without
`build-release-com/compile_commands.json` reports the gate as SKIP, like the
other artifact-only gates.

Usage:
  release_bar.py [--root DIR] [--skip-heavy] [--report PATH]
  release_bar.py --self-test
"""

from __future__ import annotations

import argparse
import datetime as _dt
import math
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Callable

_HERE = Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))

import check_latency as latency_check  # noqa: E402

DEFAULT_REPORT = "quality/release-bar.tsv"
HEAVY = ("coverage",)
HEADER_COST_BUILD = "build-release-com"
HARD_BOUND_MS = 5000.0
LATENCY_ARTIFACT = "quality/latency.tsv"
LATENCY_BUDGET = "quality/latency-budget.tsv"
LATENCY_HISTORY = "quality/latency-history.tsv"

Gate = tuple[str, list[list[str]] | Callable[[Path], tuple[bool, str]], str | None]


def _percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    index = max(0, math.ceil(fraction * len(ordered)) - 1)
    return ordered[index]


def header_cost_verdict(rows: list[list[str]]) -> tuple[bool, str]:
    """Verdict and report detail from the measured nine-column header-cost rows."""
    if not rows:
        return False, "the measurement produced no rows"
    parsed: list[tuple[str, float, float, float, float]] = []
    for index, row in enumerate(rows, start=1):
        if len(row) != 9:
            name = row[0] if row and row[0] else "<empty>"
            return False, (f"malformed header-cost row {index} ({name}): expected "
                           f"9 columns, got {len(row)}")
        header = row[0].strip()
        if not header:
            return False, f"malformed header-cost row {index}: empty header name"
        try:
            median = float(row[1])
            p95 = float(row[2])
            maximum = float(row[3])
            runs = int(row[7])
            spread = float(row[8])
        except ValueError:
            return False, (f"malformed header-cost row {index} ({header}): "
                           "non-numeric value")
        if runs < 1:
            return False, (f"malformed header-cost row {index} ({header}): "
                           "invalid run count")
        parsed.append((header, median, p95, maximum, spread))
    medians = [row[1] for row in parsed]
    worst = max(parsed, key=lambda row: row[3])
    if worst[3] > HARD_BOUND_MS:
        return False, (f"{worst[0]} {worst[3]:.0f} ms exceeds the "
                       f"{HARD_BOUND_MS:.0f} ms hard bound")
    worst_spread = max(parsed, key=lambda row: row[4])
    return True, (f"{len(parsed)} header(s): median {_percentile(medians, 0.5):.0f} ms, "
                  f"p95 {_percentile(medians, 0.95):.0f} ms, worst spread "
                  f"{worst_spread[4]:.1f}% on {worst_spread[0]}")


def latency_verdict(text: str) -> tuple[bool, str]:
    """Report-only detail from the latency artifact rows."""
    rows = [line.split("\t") for line in text.splitlines()
            if line and not line.startswith("#")]
    if not rows:
        return False, "the artifact has no scenario rows"
    try:
        worst = max(rows, key=lambda row: int(row[5]))
        return True, f"worst p99.9 {int(worst[5])} ns on {worst[8]}"
    except (IndexError, ValueError):
        return False, "the artifact row is malformed"


def latency(root: Path, now: _dt.datetime | None = None) -> tuple[bool, str]:
    """Enforce the budget and regression rules against the nightly artifacts."""
    try:
        artifact_text = (root / LATENCY_ARTIFACT).read_text(encoding="utf-8")
    except OSError as error:
        return False, f"cannot read {LATENCY_ARTIFACT}: {error}"
    budget_path = root / LATENCY_BUDGET
    try:
        budget_text = budget_path.read_text(encoding="utf-8")
    except OSError as error:
        return False, f"cannot read {LATENCY_BUDGET}: {error}"
    history_path = root / LATENCY_HISTORY
    try:
        history_text = history_path.read_text(encoding="utf-8")
    except OSError:
        return False, (f"{LATENCY_HISTORY} is missing; provide a complete history or a "
                       "fresh baseline")
    timestamp = now or _dt.datetime.now(_dt.timezone.utc)
    errors, _warnings = latency_check.check(artifact_text, timestamp)
    baseline = latency_check._load_budget_baseline(
        root, budget_path, None, latency_check.DEFAULT_GIT_REF)
    budget_errors, notes, budget_rows = latency_check.check_budget_text(
        artifact_text, timestamp, budget_text, history_text, root, baseline)
    errors.extend(budget_errors)
    if errors:
        return False, "; ".join(errors)
    if not budget_rows:
        return False, "the budget file has no rows"
    worst = latency_verdict(artifact_text)[1]
    detail = f"within budget; {worst}"
    if notes:
        detail = f"{detail}; {notes[0]}"
    return True, detail


def header_cost(root: Path) -> tuple[bool, str]:
    """Measure the sampled include cost and enforce the hard bound."""
    with tempfile.TemporaryDirectory(prefix="nexigen-header-cost-") as directory:
        output = Path(directory) / "header-cost.tsv"
        command = [sys.executable, "cmake/measure_header_cost.py", "--root", ".",
                   "--build-dir", HEADER_COST_BUILD, "--output", str(output)]
        result = subprocess.run(command, cwd=root, capture_output=True, text=True)
        if result.returncode != 0:
            tail = (result.stderr or result.stdout).strip().splitlines()
            return False, tail[-1] if tail else f"exit {result.returncode}"
        rows = [line.split("\t") for line in
                output.read_text(encoding="utf-8").splitlines()
                if line and not line.startswith("#")]
        return header_cost_verdict(rows)


def gates(root: Path, skip_heavy: bool) -> list[Gate]:
    """Return (name, commands or callable, artifact path) per gate."""
    python = sys.executable
    coverage = [] if skip_heavy else [["scripts/validate.sh", "--tier", "coverage", "--j", "64"]]
    fuzz_artifact = root / "quality/fuzz-status.tsv"
    mutation_artifact = root / "quality/mutation.tsv"
    latency_artifact = root / LATENCY_ARTIFACT
    supply_artifact = root / "quality/sbom.cdx.json"
    header_cost_artifact = root / HEADER_COST_BUILD / "compile_commands.json"
    return [
        ("coverage", coverage,
         "run scripts/validate.sh --tier coverage" if skip_heavy else None),
        ("measurement", [[python, "cmake/check_ratchet.py", "--root", "."],
                         [python, "cmake/coverage_report.py", "--self-test"]], None),
        ("flake", [[python, "cmake/check_flake_policy.py", "--root", "."]], None),
        ("static-depth", [["scripts/run-quality-gates.sh"]], None),
        ("fuzzing", [[python, "cmake/check_fuzz_status.py", "--root", "."]],
         None if fuzz_artifact.is_file() else "quality/fuzz-status.tsv absent (nightly artifact)"),
        ("mutation", [[python, "cmake/check_mutation.py", "--root", "."]],
         None if mutation_artifact.is_file() else "quality/mutation.tsv absent (nightly artifact)"),
        ("latency", latency,
         None if latency_artifact.is_file() else f"{LATENCY_ARTIFACT} absent (nightly artifact)"),
        ("traceability", [[python, "cmake/check_traceability.py", "--root", "."],
                          [python, "cmake/gen_scenario_map.py", "--root", ".", "--check"]], None),
        ("safety", [[python, "cmake/check_safety_traceability.py"]], None),
        ("maintainability", [[python, "cmake/check_build_budget.py", "--root", "."]], None),
        ("header-cost", header_cost,
         None if header_cost_artifact.is_file()
         else f"{HEADER_COST_BUILD}/compile_commands.json absent (configure a build to measure)"),
        ("supply-chain", [[python, "cmake/check_supply_chain.py", "--root", "."]],
         None if supply_artifact.is_file() else "quality/sbom.cdx.json absent (release artifact)"),
    ]


def skip_verdict(name: str, reason: str, strict: bool) -> tuple[tuple[str, str, str], bool]:
    """Turn an absent artifact into SKIP, or FAIL under `--strict`."""
    if strict:
        return (name, "FAIL", f"{reason} (--strict)"), True
    return (name, "SKIP", reason), False


def run(root: Path, report: Path, skip_heavy: bool, strict: bool) -> int:
    rows: list[tuple[str, str, str]] = []
    failed = False
    for name, spec, skip_reason in gates(root, skip_heavy):
        if skip_reason is not None:
            row, strict_failure = skip_verdict(name, skip_reason, strict)
            rows.append(row)
            failed = failed or strict_failure
            continue
        start = time.monotonic()
        if callable(spec):
            passed, detail = spec(root)
            failure = "" if passed else detail
        else:
            detail = ""
            failure = ""
            for command in spec:
                result = subprocess.run(command, cwd=root, capture_output=True, text=True)
                if result.returncode != 0:
                    tail = (result.stdout or result.stderr).strip().splitlines()
                    failure = tail[-1] if tail else f"exit {result.returncode}"
                    break
        elapsed = time.monotonic() - start
        if failure:
            failed = True
            rows.append((name, "FAIL", f"{failure} ({elapsed:.1f}s)"))
        else:
            summary = f"{detail} ({elapsed:.1f}s)" if detail else f"{elapsed:.1f}s"
            rows.append((name, "PASS", summary))
        print(f"release-bar: {name:16} {'FAIL' if failure else 'PASS'}  {failure or ''}")

    report.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# gate\tverdict\tdetail"]
    lines.extend(f"{name}\t{verdict}\t{detail}" for name, verdict, detail in rows)
    report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"release-bar: {sum(1 for _, v, _ in rows if v == 'PASS')} pass, "
          f"{sum(1 for _, v, _ in rows if v == 'FAIL')} fail, "
          f"{sum(1 for _, v, _ in rows if v == 'SKIP')} skip -> {report}")
    return 1 if failed else 0


def self_test() -> int:
    def row(header: str, median: str, p95: str, maximum: str,
            runs: str = "3", spread: str = "1.0") -> list[str]:
        return [header, median, p95, maximum, "/usr/bin/c++", "-std=c++23",
                "2026-12-20", runs, spread]

    cases = [
        ([row("core/a.hpp", "900.0", "950.0", "980.0")], True, "within the bound"),
        ([row("app/x.hpp", "4900.0", "5100.0", "6200.0")], False, "over the bound"),
        ([row("h.hpp", "4900.0", "5000.0", "5000.0")], True, "exactly at the bound"),
        ([], False, "no rows"),
        ([["core/a.hpp", "900.0", "950.0", "980.0"]], False, "malformed"),
        ([row("bad.hpp", "oops", "950.0", "980.0")], False, "malformed"),
        ([row("bad.hpp", "900.0", "950.0", "980.0", runs="0")], False, "malformed"),
    ]
    for rows, expected, label in cases:
        passed, detail = header_cost_verdict(rows)
        if passed != expected:
            print(f"self-test FAILED: {label} returned {passed} ({detail})")
            return 1
    for rows, label in [
        ([["core/a.hpp", "900.0", "950.0", "980.0"]], "short row"),
        ([row("bad.hpp", "oops", "950.0", "980.0")], "non-numeric row"),
    ]:
        passed, detail = header_cost_verdict(rows)
        if passed or "malformed" not in detail:
            print(f"self-test FAILED: a malformed row ({label}) was not rejected ({detail})")
            return 1
    passed, detail = header_cost_verdict([row("a.hpp", "100.0", "100.0", "100.0", spread="5.0"),
                                          row("b.hpp", "200.0", "200.0", "200.0", spread="25.5"),
                                          row("c.hpp", "300.0", "300.0", "300.0", spread="10.0")])
    if not passed or "median 200 ms" not in detail or "p95 300 ms" not in detail or \
            "worst spread 25.5% on b.hpp" not in detail:
        print(f"self-test FAILED: the sample statistics are wrong ({detail})")
        return 1
    latency_rows = ("# scenario\tmethod\tsamples\tp50_ns\tp99_ns\tp99_9_ns\tmax_ns\t"
                    "repeats\thost\tcpu\tlast_run\n"
                    "supervisor_tick\tlatency-1\t10000\t100\t200\t520\t900\t5\trunner\t2\t"
                    "2026-12-13T03:00:00Z\n")
    passed, detail = latency_verdict(latency_rows)
    if not passed or "worst p99.9 520 ns on runner" not in detail:
        print(f"self-test FAILED: the latency verdict is wrong ({detail})")
        return 1
    if latency_verdict("# scenario\tmethod\n")[0]:
        print("self-test FAILED: an empty latency artifact passed")
        return 1
    now = _dt.datetime.now(_dt.timezone.utc)
    stamp = now.isoformat().replace("+00:00", "Z")
    scenarios = latency_check.SCENARIOS

    def latency_artifact(p99_9: int) -> str:
        lines = ["\t".join(latency_check.HEADER)]
        for index, scenario in enumerate(scenarios):
            lines.append(
                f"{scenario}\tlatency-1\t10000\t100\t110\t{p99_9}\t130\t5\trunner\t{index}\t"
                f"{stamp}")
        return "\n".join(lines) + "\n"

    def budget_file(budget_ns: int) -> str:
        lines = ["\t".join(latency_check.BUDGET_HEADER)]
        for scenario, metric in latency_check.REQUIRED_BUDGET_ROWS:
            lines.append(
                f"{scenario}\t{metric}\t{budget_ns}\t25\t2027-03-31\t0039-latency-budget.md")
        return "\n".join(lines) + "\n"

    def history_file(value: int) -> str:
        lines = ["\t".join(latency_check.HISTORY_HEADER)]
        for scenario in scenarios:
            for _ in range(latency_check.REQUIRED_PRIOR_RUNS):
                lines.append(f"{stamp}\tlatency-1\t{scenario}\t{value}\trunner\t0")
        return "\n".join(lines) + "\n"

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "quality").mkdir()
        (root / "docs" / "adr").mkdir(parents=True)
        (root / "docs" / "adr" / "0039-latency-budget.md").write_text(
            "latency budget gate\n", encoding="utf-8")
        (root / LATENCY_ARTIFACT).write_text(latency_artifact(120), encoding="utf-8")
        (root / LATENCY_BUDGET).write_text(budget_file(130), encoding="utf-8")
        (root / LATENCY_HISTORY).write_text(history_file(100), encoding="utf-8")
        passed, detail = latency(root, now)
        if not passed or "within budget" not in detail:
            print(f"self-test FAILED: a compliant budget run failed ({detail})")
            return 1
        (root / LATENCY_ARTIFACT).write_text(latency_artifact(521), encoding="utf-8")
        passed, detail = latency(root, now)
        if passed or "supervisor_tick" not in detail or "budget" not in detail or \
                "521" not in detail:
            print(f"self-test FAILED: an absolute breach passed or lost detail ({detail})")
            return 1
        (root / LATENCY_ARTIFACT).write_text(latency_artifact(120), encoding="utf-8")
        (root / LATENCY_BUDGET).unlink()
        passed, detail = latency(root, now)
        if passed or LATENCY_BUDGET not in detail:
            print(f"self-test FAILED: a missing budget file passed ({detail})")
            return 1
        (root / LATENCY_BUDGET).write_text(budget_file(130), encoding="utf-8")
        (root / LATENCY_HISTORY).unlink()
        passed, detail = latency(root, now)
        if passed or LATENCY_HISTORY not in detail:
            print(f"self-test FAILED: a missing history passed ({detail})")
            return 1
        (root / LATENCY_HISTORY).write_text(history_file(100), encoding="utf-8")
        latency_gate = next(gate for gate in gates(root, True) if gate[0] == "latency")
        if latency_gate[2] is not None:
            print("self-test FAILED: an existing current artifact was marked SKIP")
            return 1
        missing_root = root / "missing"
        missing_root.mkdir()
        missing_gate = next(gate for gate in gates(missing_root, True) if gate[0] == "latency")
        reason = missing_gate[2]
        if reason is None or LATENCY_ARTIFACT not in reason:
            print("self-test FAILED: the latency gate does not skip a missing artifact")
            return 1
        # @scenario quality/latency#A missing artifact is skipped, not passed
        row, strict_failure = skip_verdict("latency", reason, True)
        if row[1] != "FAIL" or not strict_failure:
            print("self-test FAILED: --strict did not turn the missing latency artifact into FAIL")
            return 1
        row, strict_failure = skip_verdict("latency", reason, False)
        if row[1] != "SKIP" or strict_failure:
            print("self-test FAILED: a missing latency artifact is not SKIP without --strict")
            return 1
    print("release-bar self-test: header-cost verdict (within, over, at the bound, empty, "
          "malformed/short rows, statistics and worst-spread detail), the latency budget "
          "PASS/breach/missing-budget/missing-history verdicts and the missing-artifact "
          "SKIP/--strict path checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--report", default=DEFAULT_REPORT)
    parser.add_argument("--skip-heavy", action="store_true",
                        help="skip the coverage rerun (report-only parity run)")
    parser.add_argument("--strict", action="store_true",
                        help="treat every absent artifact (a SKIP) as a failure")
    parser.add_argument("--self-test", action="store_true",
                        help="check the header-cost verdict without measuring")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    report = Path(args.report)
    if not report.is_absolute():
        report = root / report
    return run(root, report, args.skip_heavy, args.strict)


if __name__ == "__main__":
    sys.exit(main())
