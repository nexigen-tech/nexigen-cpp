#!/usr/bin/env python3
"""Binary-level regression tests for `nexigen-latency`.

Covers the paths a unit test of the checker cannot reach:

* a refused `sched_setaffinity` exits non-zero and writes no artifact;
* a COM-free build exits 2 naming `NEXIGEN_ENABLE_COM=ON` (a COM build must
  produce the complete five-row artifact);
* a COM build with `NEXIGEN_LATENCY_INJECT_NS=431` fails the budget gate naming
  `supervisor_tick`, the budget and the measured value, and passes again when
  the supervisor budget is loosened.

Usage:
  latency_binary_test.py --binary PATH [--com]

Exit status 77 (a CTest skip) when the pin scenario cannot be exercised because
the host allows the candidate CPU.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

PIN_CANDIDATE = 1023  # CPU_SETSIZE - 1; rejected unless the host really has 1024 CPUs
REPO_ROOT = Path(__file__).resolve().parents[3]
SCENARIOS = (
    "supervisor_tick",
    "com_publish_receive",
    "logging_emit_drain",
    "recorder_capture_pwrite",
    "waitset_try_wait_drain",
)
INJECT_NS = 431
SUPERVISOR_BUDGET_NS = 539


def run(binary: Path, directory: Path, cpu: int | None = None,
        inject_ns: int | None = None) -> subprocess.CompletedProcess[str]:
    directory.mkdir(parents=True, exist_ok=True)
    output = directory / "latency.tsv"
    command = [str(binary), "--output", str(output), "--file-dir", str(directory)]
    if cpu is not None:
        command.extend(["--cpu", str(cpu)])
    env = os.environ.copy()
    if inject_ns is not None:
        env["NEXIGEN_LATENCY_INJECT_NS"] = str(inject_ns)
    result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=300)
    return result


def check_pin_failure(binary: Path, directory: Path) -> bool | None:
    allowed = os.sched_getaffinity(0)
    if PIN_CANDIDATE in allowed:
        print(f"pin test: skipped (CPU {PIN_CANDIDATE} is allowed)")
        return None
    result = run(binary, directory, PIN_CANDIDATE)
    output = directory / "latency.tsv"
    if result.returncode == 0:
        print("pin test FAILED: a refused pin returned 0")
        return False
    if "sched_setaffinity" not in result.stderr:
        print(f"pin test FAILED: stderr does not name sched_setaffinity: {result.stderr!r}")
        return False
    if output.exists():
        print("pin test FAILED: a refused pin wrote an artifact")
        return False
    # @scenario quality/latency#A denied pin fails the run
    print("pin test: refused affinity exits non-zero and writes no artifact")
    return True


def check_com(binary: Path, directory: Path, com_enabled: bool) -> bool:
    result = run(binary, directory)
    output = directory / "latency.tsv"
    # @scenario quality/latency#A pinned run writes one row per scenario
    if com_enabled:
        if result.returncode != 0:
            print(f"com test FAILED: a COM build exited {result.returncode}: {result.stderr!r}")
            return False
        lines = output.read_text(encoding="utf-8").splitlines()
        if len(lines) != 6:
            print(f"com test FAILED: expected 6 artifact lines, got {len(lines)}")
            return False
        print("com test: a COM build wrote the header and five scenario rows")
        return True
    # @scenario quality/latency#A scenario without its build option fails the run
    if result.returncode != 2:
        print(f"com test FAILED: a COM-free build exited {result.returncode}, not 2")
        return False
    if "NEXIGEN_ENABLE_COM=ON" not in result.stderr:
        print(f"com test FAILED: the missing-option message is absent: {result.stderr!r}")
        return False
    if output.exists():
        print("com test FAILED: a failed run left a partial artifact")
        return False
    print("com test: a COM-free build exits 2 naming the missing option and writes no artifact")
    return True


def _artifact_rows(text: str) -> dict[str, list[str]]:
    rows: dict[str, list[str]] = {}
    for line in text.splitlines():
        if not line or line.startswith("#"):
            continue
        cells = line.split("\t")
        if cells:
            rows[cells[0]] = cells
    return rows


def _write_injection_fixture(root: Path, artifact: str, supervisor_budget_ns: int) -> None:
    rows = _artifact_rows(artifact)
    (root / "quality").mkdir(parents=True, exist_ok=True)
    (root / "docs" / "adr").mkdir(parents=True, exist_ok=True)
    (root / "docs" / "adr" / "0039-latency-budget.md").write_text(
        "latency budget gate\n", encoding="utf-8")
    (root / "quality" / "latency.tsv").write_text(artifact, encoding="utf-8")

    budget_lines = ["# scenario\tmetric\tbudget_ns\tslack_pct\ttarget_date\tadr"]
    for scenario in SCENARIOS:
        budget = supervisor_budget_ns if scenario == "supervisor_tick" else 1_000_000_000
        budget_lines.append(
            f"{scenario}\tlatency.p999\t{budget}\t25\t2027-03-31\t0039-latency-budget.md")
    budget_lines.append(
        f"supervisor_tick\tjitter.p999\t{supervisor_budget_ns}\t25\t2027-03-31\t"
        "0039-latency-budget.md")
    (root / "quality" / "latency-budget.tsv").write_text(
        "\n".join(budget_lines) + "\n", encoding="utf-8")

    history_lines = ["# last_run\tmethod\tscenario\tp99_9_ns\thost\tcpu"]
    for scenario in SCENARIOS:
        row = rows.get(scenario)
        if row is None or len(row) != 11:
            raise ValueError(f"the injected artifact has no valid {scenario} row")
        for _ in range(9):
            history_lines.append(
                f"{row[10]}\t{row[1]}\t{scenario}\t{row[5]}\t{row[8]}\t{row[9]}")
    (root / "quality" / "latency-history.tsv").write_text(
        "\n".join(history_lines) + "\n", encoding="utf-8")


def check_injection(binary: Path, directory: Path, com_enabled: bool) -> bool:
    if not com_enabled:
        print("injection test: skipped (COM-free build cannot emit the five-row artifact)")
        return True
    result = run(binary, directory, inject_ns=INJECT_NS)
    output = directory / "latency.tsv"
    if result.returncode != 0:
        print(f"injection test FAILED: the injected run exited {result.returncode}: "
              f"{result.stderr!r}")
        return False
    if not output.is_file():
        print("injection test FAILED: the injected run wrote no artifact")
        return False
    artifact = output.read_text(encoding="utf-8")
    rows = _artifact_rows(artifact)
    supervisor = rows.get("supervisor_tick")
    if supervisor is None or len(supervisor) != 11:
        print("injection test FAILED: the injected artifact has no valid supervisor_tick row")
        return False
    try:
        measured = int(supervisor[5])
    except ValueError:
        print(f"injection test FAILED: supervisor p99.9 is not an integer: {supervisor[5]!r}")
        return False
    if measured <= SUPERVISOR_BUDGET_NS:
        print(f"injection test FAILED: injected measured {measured} ns did not exceed "
              f"budget {SUPERVISOR_BUDGET_NS} ns")
        return False

    checker = REPO_ROOT / "cmake" / "check_latency.py"
    gate_root = directory / "gate"
    _write_injection_fixture(gate_root, artifact, SUPERVISOR_BUDGET_NS)
    command = [
        sys.executable,
        str(checker),
        "--root",
        str(gate_root),
        "--budget",
        "--history",
        "quality/latency-history.tsv",
    ]
    failed = subprocess.run(command, capture_output=True, text=True, timeout=120)
    failed_text = failed.stdout + failed.stderr
    if failed.returncode == 0:
        print("injection test FAILED: the gate passed the injected artifact")
        return False
    # @scenario quality/latency#The rule is proven by injection
    for token in ("supervisor_tick", "budget", str(SUPERVISOR_BUDGET_NS), str(measured)):
        if token not in failed_text:
            print(f"injection test FAILED: the gate diagnostic is missing {token!r}: "
                  f"{failed_text!r}")
            return False

    _write_injection_fixture(gate_root, artifact, max(1_000_000_000, measured + 1_000))
    passed = subprocess.run(command, capture_output=True, text=True, timeout=120)
    if passed.returncode != 0:
        print(f"injection test FAILED: the loosened budget still failed: "
              f"{(passed.stdout or passed.stderr)!r}")
        return False
    print(f"injection test: NEXIGEN_LATENCY_INJECT_NS={INJECT_NS} measured {measured} ns, "
          f"gate failed naming supervisor_tick/budget/{measured}, and passed when loosened")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", required=True)
    parser.add_argument("--com", action="store_true", help="the binary was built with COM")
    args = parser.parse_args()
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f"binary test FAILED: {binary} does not exist")
        return 1
    with tempfile.TemporaryDirectory(prefix="nexigen-latency-test-") as directory:
        root = Path(directory)
        pin_ok = check_pin_failure(binary, root / "pin")
        com_ok = check_com(binary, root / "com", args.com)
        injection_ok = check_injection(binary, root / "injection", args.com)
    if not com_ok or not injection_ok:
        return 1
    if pin_ok is None:
        print("binary test: skipped (the pin scenario is not exercisable on this host)")
        return 77
    return 0 if pin_ok else 1


if __name__ == "__main__":
    sys.exit(main())
