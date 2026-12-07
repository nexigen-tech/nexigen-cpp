#!/usr/bin/env python3
"""Run the ten-gate release bar and emit one report.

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

Usage:
  release_bar.py [--root DIR] [--skip-heavy] [--report PATH]
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_REPORT = "quality/release-bar.tsv"
HEAVY = ("coverage",)


def gates(root: Path, skip_heavy: bool) -> list[tuple[str, list[list[str]], str | None]]:
    """Return (name, commands, artifact path) per gate."""
    python = sys.executable
    coverage = [] if skip_heavy else [["scripts/validate.sh", "--tier", "coverage", "--j", "64"]]
    fuzz_artifact = root / "quality/fuzz-status.tsv"
    mutation_artifact = root / "quality/mutation.tsv"
    supply_artifact = root / "quality/sbom.cdx.json"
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
        ("supply-chain", [[python, "cmake/check_supply_chain.py", "--root", "."]],
         None if supply_artifact.is_file() else "quality/sbom.cdx.json absent (release artifact)"),
    ]


def run(root: Path, report: Path, skip_heavy: bool) -> int:
    rows: list[tuple[str, str, str]] = []
    failed = False
    for name, commands, skip_reason in gates(root, skip_heavy):
        if skip_reason is not None:
            rows.append((name, "SKIP", skip_reason))
            continue
        start = time.monotonic()
        failure = ""
        for command in commands:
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
            rows.append((name, "PASS", f"{elapsed:.1f}s"))
        print(f"release-bar: {name:16} {'FAIL' if failure else 'PASS'}  {failure or ''}")

    report.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# gate\tverdict\tdetail"]
    lines.extend(f"{name}\t{verdict}\t{detail}" for name, verdict, detail in rows)
    report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"release-bar: {sum(1 for _, v, _ in rows if v == 'PASS')} pass, "
          f"{sum(1 for _, v, _ in rows if v == 'FAIL')} fail, "
          f"{sum(1 for _, v, _ in rows if v == 'SKIP')} skip -> {report}")
    return 1 if failed else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--report", default=DEFAULT_REPORT)
    parser.add_argument("--skip-heavy", action="store_true",
                        help="skip the coverage rerun (report-only parity run)")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    report = Path(args.report)
    if not report.is_absolute():
        report = root / report
    return run(root, report, args.skip_heavy)


if __name__ == "__main__":
    sys.exit(main())
