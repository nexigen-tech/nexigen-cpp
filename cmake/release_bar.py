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
`build-release-com` into a temporary file and fails when the tool fails or a
sample exceeds the hard bound (`header-cost-metrics`, ADR 0030). It reports the
sample median and p95; it does not compare against the recorded medians,
because the runners vary by more than the improvements we chase. A runner
without `build-release-com/compile_commands.json` reports the gate as SKIP, like
the other artifact-only gates.

Usage:
  release_bar.py [--root DIR] [--skip-heavy] [--report PATH]
  release_bar.py --self-test
"""

from __future__ import annotations

import argparse
import math
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Callable

DEFAULT_REPORT = "quality/release-bar.tsv"
HEAVY = ("coverage",)
HEADER_COST_BUILD = "build-release-com"
HARD_BOUND_MS = 5000.0

Gate = tuple[str, list[list[str]] | Callable[[Path], tuple[bool, str]], str | None]


def _percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    index = max(0, math.ceil(fraction * len(ordered)) - 1)
    return ordered[index]


def header_cost_verdict(rows: list[list[str]]) -> tuple[bool, str]:
    """Verdict and report detail from the measured header-cost rows."""
    if not rows:
        return False, "the measurement produced no rows"
    medians = [float(row[1]) for row in rows]
    worst = max(rows, key=lambda row: float(row[3]))
    if float(worst[3]) > HARD_BOUND_MS:
        return False, (f"{worst[0]} {float(worst[3]):.0f} ms exceeds the "
                       f"{HARD_BOUND_MS:.0f} ms hard bound")
    return True, (f"{len(rows)} header(s): median {_percentile(medians, 0.5):.0f} ms, "
                  f"p95 {_percentile(medians, 0.95):.0f} ms")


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


def run(root: Path, report: Path, skip_heavy: bool) -> int:
    rows: list[tuple[str, str, str]] = []
    failed = False
    for name, spec, skip_reason in gates(root, skip_heavy):
        if skip_reason is not None:
            rows.append((name, "SKIP", skip_reason))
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
    cases = [
        ([["core/a.hpp", "900.0", "950.0", "980.0"]], True, "within the bound"),
        ([["app/x.hpp", "4900.0", "5100.0", "6200.0"]], False, "over the bound"),
        ([["h.hpp", "4900.0", "5000.0", "5000.0"]], True, "exactly at the bound"),
        ([], False, "no rows"),
    ]
    for rows, expected, label in cases:
        passed, detail = header_cost_verdict(rows)
        if passed != expected:
            print(f"self-test FAILED: {label} returned {passed} ({detail})")
            return 1
    passed, detail = header_cost_verdict([["a.hpp", "100.0", "100.0", "100.0"],
                                          ["b.hpp", "200.0", "200.0", "200.0"],
                                          ["c.hpp", "300.0", "300.0", "300.0"]])
    if not passed or "median 200 ms" not in detail or "p95 300 ms" not in detail:
        print(f"self-test FAILED: the sample statistics are wrong ({detail})")
        return 1
    print("release-bar self-test: header-cost verdict (within, over, at the bound, empty, "
          "statistics) checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--report", default=DEFAULT_REPORT)
    parser.add_argument("--skip-heavy", action="store_true",
                        help="skip the coverage rerun (report-only parity run)")
    parser.add_argument("--self-test", action="store_true",
                        help="check the header-cost verdict without measuring")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    report = Path(args.report)
    if not report.is_absolute():
        report = root / report
    return run(root, report, args.skip_heavy)


if __name__ == "__main__":
    sys.exit(main())
