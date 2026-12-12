#!/usr/bin/env python3
"""Measure the standalone include cost of the sampled public headers.

Every header in `cmake/header-cost-sample.txt` is compiled standalone
(`-fsyntax-only`) with the project flags of one translation unit from
`<build-dir>/compile_commands.json`, `--runs` times (default three). The median,
p95 and maximum of the runs are written to `quality/header-cost.tsv` together
with the compiler, the project flags and the date:

```
# header	median_ms	p95_ms	max_ms	compiler	flags	date
core/result.hpp	88.1	89.5	89.5	/usr/bin/c++	-std=c++23 ...	2026-12-12
```

The median is the header's recorded cost; a single cold-cache run cannot
dominate it, and the file keeps the history for comparison. The release bar
(`cmake/release_bar.py`) runs this on every release and fails when a sample
exceeds its hard bound (see `HARD_BOUND_MS` there), so the numbers are not a
pre-commit gate.

The flags come from the project translation unit with the widest include path
set, without its output arguments, its `-c`, its source file or its
precompiled-header arguments: the sample measures a consumer including the
header from scratch. Optimizer, LTO and machine-code flags (`-O*`, `-flto*`,
`-march`, `-mtune`, `-fPIC`, ...) are dropped too: the sample measures the
front-end parse cost, and `-O3` moves `-fsyntax-only` time without changing
what a consumer parses. Semantic flags (`-std`, `-D`, `-I`, `-isystem`,
`-fno-exceptions`, `-fno-rtti`, warnings) are kept.

Usage:
  measure_header_cost.py --build-dir <dir> [--root DIR] [--sample PATH]
                         [--output PATH] [--runs N]

Exit codes: 0 measured, 2 usage/read/compile error.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import json
import math
import os
import shlex
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_SAMPLE = "cmake/header-cost-sample.txt"
DEFAULT_OUTPUT = "quality/header-cost.tsv"
HEADER = "# header\tmedian_ms\tp95_ms\tmax_ms\tcompiler\tflags\tdate"
SAMPLE_HEADER = "# header\treason"
RUNS = 3
COMPILE_TIMEOUT_S = 180
DROP_WITH_ARGUMENT = ("-o", "-MF", "-MT", "-MQ", "-include", "-imacros")
DROP_FLAG = ("-c", "-MD", "-MMD", "-Winvalid-pch", "--coverage")
DROP_PREFIXES = ("-O", "-flto", "-march", "-mtune", "-fno-fat-lto-objects",
                 "-fomit-frame-pointer", "-fno-signed-zeros", "-fno-trapping-math",
                 "-fPIC")
SOURCE_SUFFIXES = (".cpp", ".cc", ".cxx", ".c")


class MeasureError(Exception):
    """A header could not be measured."""


def parse_sample(text: str) -> tuple[list[str], list[str]]:
    headers: list[str] = []
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == SAMPLE_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 2:
            errors.append(f"sample:{number}: expected header<TAB>reason, got {len(cells)} field(s)")
            continue
        header, reason = (cell.strip() for cell in cells)
        if not header or not reason:
            errors.append(f"sample:{number}: header and reason are required")
            continue
        if header in headers:
            errors.append(f"sample:{number}: '{header}' is listed twice")
            continue
        headers.append(header)
    if not header_seen:
        errors.append("sample: missing the '# header<TAB>reason' header")
    return headers, errors


def _tokens(entry: dict) -> list[str]:
    if "arguments" in entry:
        return list(entry["arguments"])
    return shlex.split(entry["command"])


def _include_width(entry: dict) -> int:
    return sum(1 for token in _tokens(entry)
               if token.startswith("-I") or token == "-isystem")


def choose_entry(database: list[dict], root: Path) -> dict | None:
    """The project library translation unit with the widest include path set."""
    best: dict | None = None
    best_rank = (-1, -1)
    for entry in database:
        path = Path(entry.get("file", ""))
        if path.suffix not in SOURCE_SUFFIXES:
            continue
        real = os.path.realpath(path)
        if "_deps" in Path(real).parts or not real.startswith(str(root) + os.sep):
            continue
        rank = (1 if real.startswith(str(root / "src") + os.sep) else 0,
                _include_width(entry))
        if rank > best_rank:
            best, best_rank = entry, rank
    return best


def compile_flags(entry: dict) -> tuple[str, list[str]]:
    """Compiler and standalone-include flags from one translation unit."""
    tokens = _tokens(entry)
    if not tokens:
        raise MeasureError("the compilation database entry has no command")
    compiler = tokens[0]
    flags: list[str] = []
    index = 1
    while index < len(tokens):
        token = tokens[index]
        if token in DROP_WITH_ARGUMENT:
            index += 2
            continue
        if token in DROP_FLAG or token.endswith(SOURCE_SUFFIXES) or \
                token.startswith(DROP_PREFIXES):
            index += 1
            continue
        flags.append(token)
        index += 1
    return compiler, flags


def percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    index = max(0, math.ceil(fraction * len(ordered)) - 1)
    return ordered[index]


def measure(compiler: str, flags: list[str], header: str, runs: int,
            root: Path) -> list[float]:
    command = [compiler, *flags, "-fsyntax-only", "-x", "c++", "-"]
    source = f"#include <nexigen/{header}>\n"
    durations: list[float] = []
    for _ in range(max(1, runs)):
        start = time.perf_counter()
        result = subprocess.run(command, cwd=root, input=source, text=True,
                                capture_output=True, timeout=COMPILE_TIMEOUT_S)
        durations.append((time.perf_counter() - start) * 1000.0)
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip().splitlines()
            raise MeasureError(f"{header}: standalone include failed"
                               + (f": {detail[-1]}" if detail else ""))
    return durations


def run(root: Path, build: Path, sample_path: Path, output: Path, runs: int) -> int:
    if not sample_path.is_file():
        print(f"measure: sample not found: {sample_path}", file=sys.stderr)
        return 2
    headers, errors = parse_sample(sample_path.read_text(encoding="utf-8"))
    if errors:
        for message in errors:
            print(message, file=sys.stderr)
        return 2
    database_path = build / "compile_commands.json"
    if not database_path.is_file():
        print(f"measure: no compilation database: {database_path}", file=sys.stderr)
        return 2
    database = json.loads(database_path.read_text(encoding="utf-8"))
    entry = choose_entry(database, root)
    if entry is None:
        print("measure: no project translation unit in the compilation database",
              file=sys.stderr)
        return 2
    compiler, flags = compile_flags(entry)
    base = root / "include/nexigen"
    rows: list[str] = [HEADER]
    medians: list[float] = []
    for header in headers:
        if not (base / header).is_file():
            print(f"measure: sampled header is missing: {header}", file=sys.stderr)
            return 2
        durations = measure(compiler, flags, header, runs, root)
        median = percentile(durations, 0.5)
        medians.append(median)
        rows.append(f"{header}\t{median:.1f}\t{percentile(durations, 0.95):.1f}\t"
                    f"{max(durations):.1f}\t{compiler}\t{shlex.join(flags)}\t"
                    f"{_dt.date.today().isoformat()}")
        print(f"measure: {header}: median {median:.1f} ms")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(rows) + "\n", encoding="utf-8")
    print(f"measure: {len(medians)} header(s), sample median {percentile(medians, 0.5):.1f} ms, "
          f"p95 {percentile(medians, 0.95):.1f} ms, max {max(medians):.1f} ms -> {output}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--sample", default=DEFAULT_SAMPLE)
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--runs", type=int, default=RUNS)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    sample_path = Path(args.sample)
    if not sample_path.is_absolute():
        sample_path = root / sample_path
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    try:
        return run(root, Path(args.build_dir).resolve(), sample_path, output, args.runs)
    except (MeasureError, subprocess.TimeoutExpired) as error:
        print(f"measure: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
