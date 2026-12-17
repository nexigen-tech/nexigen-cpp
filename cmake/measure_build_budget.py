#!/usr/bin/env python3
"""Measure the incremental compile budget with Clang `-ftime-trace`.

A fixed sample of translation units is compiled `--samples` times; the p95 of
the `ExecuteCompiler` duration is written as `incremental_p95_ms` in
`quality/build-budget.tsv`. The sample and the command come from the build's
compilation database, so the measurement is repeatable.

Usage:
  measure_build_budget.py --build-dir <dir> [--output PATH] [--samples N]
"""

from __future__ import annotations

import argparse
import json
import math
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

SAMPLE = (
    "src/exec/execution_dependency.cpp",
    "src/chrono/adjtimex_status.cpp",
    "src/logging/log_level.cpp",
    "src/metrics/prometheus_render.cpp",
    "src/hub/discovery.cpp",
)
DEFAULT_OUTPUT = "quality/build-budget.tsv"
HEADER = "# metric\tvalue\ttarget\ttarget_date\tadr"


def command_for(entry: dict, output: Path) -> list[str]:
    command = shlex.split(entry["command"])
    result: list[str] = []
    index = 0
    while index < len(command):
        token = command[index]
        if token in ("-o", "-MF", "-MT", "-MD"):
            index += 2
            continue
        if token in ("-c", "--coverage"):
            index += 1
            continue
        result.append(token)
        index += 1
    result.extend(["-ftime-trace", "-c", "-o", str(output)])
    return result


def measure(entry: dict, samples: int) -> list[float]:
    durations: list[float] = []
    directory = entry["directory"]
    with tempfile.TemporaryDirectory(prefix="nexigen-trace-") as root:
        for index in range(samples):
            output = Path(root) / f"unit{index}.o"
            subprocess.run(command_for(entry, output), cwd=directory, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            trace = output.with_suffix(".json")
            if not trace.is_file():
                raise SystemExit(f"measure: clang did not write {trace}")
            data = json.loads(trace.read_text(encoding="utf-8"))
            for event in data.get("traceEvents", []):
                if event.get("name") == "ExecuteCompiler" and "dur" in event:
                    durations.append(float(event["dur"]) / 1000.0)
                    break
    return durations


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--samples", type=int, default=5)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    build = Path(args.build_dir).resolve()
    database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    by_file = {os.path.realpath(entry["file"]): entry for entry in database}
    durations: list[float] = []
    for relative in SAMPLE:
        entry = by_file.get(str(root / relative))
        if entry is None:
            print(f"measure: sample not in the build: {relative}", file=sys.stderr)
            continue
        measured = measure(entry, max(1, args.samples))
        durations.extend(measured)
        print(f"measure: {relative}: {len(measured)} sample(s)")
    if not durations:
        print("measure: no samples measured", file=sys.stderr)
        return 2
    durations.sort()
    index = max(0, math.ceil(0.95 * len(durations)) - 1)
    p95 = durations[index]

    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    rows: list[str] = []
    found = False
    for raw in output.read_text(encoding="utf-8").splitlines() if output.is_file() else []:
        if raw.startswith("#") or not raw:
            rows.append(raw)
            continue
        cells = raw.split("\t")
        if cells[0] == "incremental_p95_ms":
            rows.append(f"incremental_p95_ms\t{p95:.1f}\t-\t-\t-")
            found = True
        else:
            rows.append(raw)
    if not found:
        if not rows:
            rows.append(HEADER)
        rows.append(f"incremental_p95_ms\t{p95:.1f}\t-\t-\t-")
    output.write_text("\n".join(rows) + "\n", encoding="utf-8")
    print(f"measure: incremental p95 {p95:.1f} ms over {len(durations)} sample(s) -> {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
