#!/usr/bin/env python3
"""Check the standalone include cost of the moved CanClient header.

The pre-move `include/nexigen/hw/can/com/can_client.hpp` baseline is 1440 ms in
ADR 0018 (GCC 15.2.0 release flags, no ccache). This check compiles
`<nexigen/tools/can/can_client.hpp>` standalone (`-fsyntax-only`) with the
semantic project flags from the configured build tree and the tool-support
include path, takes the median of `--runs` runs (default three), and fails when
the median exceeds `baseline * (1 + tolerance)`.

Usage:
  check_can_client_header_cost.py --build-dir <dir> [--root DIR]
                                  [--baseline-ms 1440] [--tolerance 0.25]
                                  [--runs 3]

Exit codes: 0 within budget, 1 regression/compile failure, 2 usage/read error.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

import measure_header_cost as cost  # noqa: E402

DEFAULT_BASELINE_MS = 1440.0
DEFAULT_TOLERANCE = 0.25
DEFAULT_RUNS = 3
DROPPED_PREFIXES = ("-fsanitize=", "-fno-sanitize=", "-fprofile", "-fcoverage")


def _semantic_flags(flags: list[str]) -> list[str]:
    kept: list[str] = []
    for flag in flags:
        if flag == "-g" or flag.startswith(DROPPED_PREFIXES):
            continue
        kept.append(flag)
    return kept


def run(root: Path, build: Path, baseline_ms: float, tolerance: float, runs: int) -> int:
    database_path = build / "compile_commands.json"
    try:
        database = json.loads(database_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"can-client-header: cannot read {database_path}: {error}", file=sys.stderr)
        return 2
    entry = cost.choose_entry(database, root)
    if entry is None:
        print("can-client-header: no project translation unit in the compilation database",
              file=sys.stderr)
        return 2
    compiler, raw_flags = cost.compile_flags(entry)
    flags = _semantic_flags(raw_flags)
    flags.append(f"-I{root / 'tools/can-support/include'}")
    header = root / "tools/can-support/include/nexigen/tools/can/can_client.hpp"
    if not header.is_file():
        print(f"can-client-header: header not found: {header}", file=sys.stderr)
        return 2
    command = [compiler, *flags, "-fsyntax-only", "-x", "c++", "-"]
    source = "#include <nexigen/tools/can/can_client.hpp>\n"
    durations: list[float] = []
    try:
        for _ in range(max(1, runs)):
            start = time.perf_counter()
            result = subprocess.run(command, cwd=root, input=source, text=True,
                                    capture_output=True, timeout=cost.COMPILE_TIMEOUT_S)
            elapsed = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                detail = (result.stderr or result.stdout).strip().splitlines()
                message = detail[-1] if detail else f"exit {result.returncode}"
                print(f"can-client-header: standalone include failed: {message}",
                      file=sys.stderr)
                return 1
            durations.append(elapsed)
    except (OSError, subprocess.TimeoutExpired) as error:
        print(f"can-client-header: measurement failed: {error}", file=sys.stderr)
        return 2
    median = cost.percentile(durations, 0.5)
    limit = baseline_ms * (1.0 + tolerance)
    verdict = "PASS" if median <= limit else "FAIL"
    print(f"can-client-header: median {median:.1f} ms "
          f"(runs: {', '.join(f'{value:.1f}' for value in durations)}), "
          f"baseline {baseline_ms:.1f} ms, limit {limit:.1f} ms -> {verdict}")
    return 0 if verdict == "PASS" else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--baseline-ms", type=float, default=DEFAULT_BASELINE_MS)
    parser.add_argument("--tolerance", type=float, default=DEFAULT_TOLERANCE)
    parser.add_argument("--runs", type=int, default=DEFAULT_RUNS)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    return run(root, Path(args.build_dir).resolve(), args.baseline_ms,
               args.tolerance, args.runs)


if __name__ == "__main__":
    sys.exit(main())
