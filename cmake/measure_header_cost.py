#!/usr/bin/env python3
"""Measure the standalone include cost of the sampled public headers.

Every header in `cmake/header-cost-sample.txt` is compiled standalone
(`-fsyntax-only`) with the project flags of one translation unit from
`<build-dir>/compile_commands.json`. Each header is compiled `--warmup` times
(default one) and the durations are discarded, then `--runs` measured rounds
(default three) are collected in rotated, interleaved header order. The median,
p95, maximum and spread of the measured runs are written to
`quality/header-cost.tsv` together with the compiler, the project flags, the
date, the run count and the spread percentage:

```
# protocol	measure-header-cost-v1	warmup=1	rounds=3
# header	median_ms	p95_ms	max_ms	compiler	flags	date	runs	spread_pct
core/result.hpp	88.1	89.5	89.5	/usr/bin/c++	-std=c++23 ...	2026-12-20	3	2.1
```

The median is the header's recorded cost; a single cold-cache run cannot
dominate it, and the file keeps the history for comparison. Warmup and
interleaved rounds keep temporal host drift from biasing early and late headers
differently; `spread_pct` makes unstable runs visible. The release bar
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
                         [--output PATH] [--runs N] [--warmup N]
  measure_header_cost.py --self-test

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
from typing import Callable, Sequence

DEFAULT_SAMPLE = "cmake/header-cost-sample.txt"
DEFAULT_OUTPUT = "quality/header-cost.tsv"
HEADER = "# header\tmedian_ms\tp95_ms\tmax_ms\tcompiler\tflags\tdate\truns\tspread_pct"
PROTOCOL = "measure-header-cost-v1"
SAMPLE_HEADER = "# header\treason"
RUNS = 3
WARMUP = 1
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
    if not headers:
        errors.append("sample: no headers listed")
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


def spread_pct(durations: list[float], median: float | None = None) -> float:
    """Spread of the measured durations as a percentage of the median."""
    if not durations:
        return 0.0
    if median is None:
        median = percentile(durations, 0.5)
    if median <= 0:
        return 0.0
    return 100.0 * (max(durations) - min(durations)) / median


def rotated_order(headers: list[str], round_index: int) -> list[str]:
    """Header order for one round, rotated to break consecutive runs."""
    if not headers:
        return []
    offset = round_index % len(headers)
    return headers[offset:] + headers[:offset]


def protocol_line(warmup: int, rounds: int) -> str:
    return f"# protocol\t{PROTOCOL}\twarmup={warmup}\trounds={rounds}"


def compile_once(compiler: str, flags: list[str], header: str, root: Path,
                 runner: Callable[..., object] | None = None,
                 clock: Callable[[], float] | None = None) -> float:
    """Compile one header standalone and return the elapsed milliseconds."""
    run = runner or subprocess.run
    now = clock or time.perf_counter
    command = [compiler, *flags, "-fsyntax-only", "-x", "c++", "-"]
    source = f"#include <nexigen/{header}>\n"
    start = now()
    result = run(command, cwd=root, input=source, text=True,
                 capture_output=True, timeout=COMPILE_TIMEOUT_S)
    elapsed = (now() - start) * 1000.0
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip().splitlines()
        raise MeasureError(f"{header}: standalone include failed"
                           + (f": {detail[-1]}" if detail else ""))
    return elapsed


def collect_measurements(headers: Sequence[str], runs: int, warmup: int,
                         compile_header: Callable[[str], float]) -> dict[str, list[float]]:
    """Discard warmups, then append durations in interleaved rotated rounds."""
    samples: dict[str, list[float]] = {header: [] for header in headers}
    for header in headers:
        for _ in range(max(0, warmup)):
            compile_header(header)
    for round_index in range(max(1, runs)):
        for header in rotated_order(list(headers), round_index):
            samples[header].append(compile_header(header))
    return samples


def measure(compiler: str, flags: list[str], header: str, runs: int,
            root: Path, warmup: int = 0) -> list[float]:
    """Measured durations for one header after discarded warmups."""
    samples = collect_measurements(
        [header], runs, warmup, lambda item: compile_once(compiler, flags, item, root))
    return samples[header]


def build_rows(headers: Sequence[str], samples: dict[str, list[float]],
               compiler: str, flags: list[str], date: str,
               warmup: int, rounds: int) -> list[str]:
    rows: list[str] = [protocol_line(warmup, rounds), HEADER]
    flags_text = shlex.join(flags)
    for header in headers:
        durations = samples[header]
        median = percentile(durations, 0.5)
        rows.append(f"{header}\t{median:.1f}\t{percentile(durations, 0.95):.1f}\t"
                    f"{max(durations):.1f}\t{compiler}\t{flags_text}\t"
                    f"{date}\t{rounds}\t{spread_pct(durations, median):.1f}")
    return rows


def run(root: Path, build: Path, sample_path: Path, output: Path,
        runs: int, warmup: int = WARMUP) -> int:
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
    try:
        database = json.loads(database_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"measure: cannot read {database_path}: {error}", file=sys.stderr)
        return 2
    entry = choose_entry(database, root)
    if entry is None:
        print("measure: no project translation unit in the compilation database",
              file=sys.stderr)
        return 2
    compiler, flags = compile_flags(entry)
    base = root / "include/nexigen"
    for header in headers:
        if not (base / header).is_file():
            print(f"measure: sampled header is missing: {header}", file=sys.stderr)
            return 2
    rounds = max(1, runs)
    warmups = max(0, warmup)
    samples = collect_measurements(
        headers, rounds, warmups,
        lambda header: compile_once(compiler, flags, header, root))
    rows = build_rows(headers, samples, compiler, flags,
                      _dt.date.today().isoformat(), warmups, rounds)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(rows) + "\n", encoding="utf-8")
    medians: list[float] = []
    worst_spread = -1.0
    worst_header = headers[0]
    for header in headers:
        durations = samples[header]
        median = percentile(durations, 0.5)
        spread = spread_pct(durations, median)
        medians.append(median)
        if spread > worst_spread:
            worst_spread, worst_header = spread, header
        print(f"measure: {header}: median {median:.1f} ms, spread {spread:.1f}%")
    print(f"measure: {len(medians)} header(s), sample median {percentile(medians, 0.5):.1f} ms, "
          f"p95 {percentile(medians, 0.95):.1f} ms, max {max(medians):.1f} ms, "
          f"worst spread {worst_spread:.1f}% on {worst_header} -> {output}")
    return 0


def _self_test() -> int:
    def fail(message: str) -> int:
        print(f"self-test FAILED: {message}")
        return 1

    headers = ["a.hpp", "b.hpp", "c.hpp"]
    if rotated_order(headers, 0) != ["a.hpp", "b.hpp", "c.hpp"] or \
            rotated_order(headers, 1) != ["b.hpp", "c.hpp", "a.hpp"] or \
            rotated_order(headers, 2) != ["c.hpp", "a.hpp", "b.hpp"] or \
            rotated_order(headers, 3) != ["a.hpp", "b.hpp", "c.hpp"]:
        return fail("rotated round order is wrong")
    if rotated_order([], 2) != [] or rotated_order(["only.hpp"], 5) != ["only.hpp"]:
        return fail("rotated order edge cases are wrong")

    calls: list[tuple[str, int]] = []
    counter = 0

    def fake_compile(header: str) -> float:
        nonlocal counter
        counter += 1
        calls.append((header, counter))
        return float(counter)

    samples = collect_measurements(headers, 3, 1, fake_compile)
    expected_calls = [
        ("a.hpp", 1), ("b.hpp", 2), ("c.hpp", 3),
        ("a.hpp", 4), ("b.hpp", 5), ("c.hpp", 6),
        ("b.hpp", 7), ("c.hpp", 8), ("a.hpp", 9),
        ("c.hpp", 10), ("a.hpp", 11), ("b.hpp", 12),
    ]
    if calls != expected_calls:
        return fail(f"warmup/interleaving call order is wrong: {calls}")
    if samples != {"a.hpp": [4.0, 9.0, 11.0], "b.hpp": [5.0, 7.0, 12.0],
                   "c.hpp": [6.0, 8.0, 10.0]}:
        return fail(f"warmup durations leaked into samples: {samples}")
    legacy_calls = collect_measurements(["x.hpp", "y.hpp"], 2, 0,
                                        lambda item: float(len(item)))
    if legacy_calls != {"x.hpp": [5.0, 5.0], "y.hpp": [5.0, 5.0]}:
        return fail("warmup=0 does not preserve legacy rounds")

    durations = [10.0, 20.0, 30.0]
    median = percentile(durations, 0.5)
    if median != 20.0 or percentile(durations, 0.95) != 30.0 or max(durations) != 30.0:
        return fail("median/p95/max formulas are wrong")
    if spread_pct(durations, median) != 100.0:
        return fail("spread_pct formula is wrong")
    if spread_pct([0.0, 0.0], 0.0) != 0.0 or spread_pct([5.0], 5.0) != 0.0:
        return fail("zero-median or single-sample spread is wrong")

    rows = build_rows(["h.hpp"], {"h.hpp": durations}, "/usr/bin/c++",
                      ["-std=c++23", "-I/inc"], "2026-12-20", 1, 3)
    if rows[0] != "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=3":
        return fail(f"protocol line is wrong: {rows[0]}")
    if rows[1] != HEADER:
        return fail(f"header line is wrong: {rows[1]}")
    cells = rows[2].split("\t")
    if len(cells) != 9 or cells[:7] != ["h.hpp", "20.0", "30.0", "30.0",
                                        "/usr/bin/c++", "-std=c++23 -I/inc",
                                        "2026-12-20"] or \
            cells[7] != "3" or cells[8] != "100.0":
        return fail(f"row schema/formulas are wrong: {cells}")

    _, empty_errors = parse_sample("")
    if not empty_errors:
        return fail("an empty sample was accepted")
    _, missing_headers = parse_sample("# header\treason\n")
    if not missing_headers:
        return fail("a sample with no headers was accepted")
    _, bad_line = parse_sample("# header\treason\nonly-one-column\n")
    if not bad_line:
        return fail("a malformed sample row was accepted")

    import contextlib
    import io
    import tempfile
    from types import SimpleNamespace
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        sample = root / "sample.txt"
        sample.write_text("# header\treason\n", encoding="utf-8")
        output = root / "out.tsv"
        with contextlib.redirect_stderr(io.StringIO()):
            status = run(root, root / "missing-build", sample, output, 3, 1)
        if status != 2:
            return fail("an empty sample did not fail with exit 2")
        if output.exists():
            return fail("a rejected sample wrote an output file")

    captured: dict = {}

    def failing_runner(command, **kwargs):
        captured["command"] = command
        captured["kwargs"] = kwargs
        return SimpleNamespace(returncode=1, stderr="warning: x\nerror: boom\n",
                               stdout="")

    try:
        compile_once("fakecxx", ["-std=c++23"], "core/bad.hpp", Path("."),
                     runner=failing_runner, clock=iter([1.0, 1.25]).__next__)
        return fail("a compiler failure was not raised")
    except MeasureError as error:
        if "core/bad.hpp: standalone include failed: error: boom" not in str(error):
            return fail(f"compiler failure diagnostic is wrong: {error}")
    if captured["command"] != ["fakecxx", "-std=c++23", "-fsyntax-only", "-x", "c++", "-"] or \
            captured["kwargs"].get("input") != "#include <nexigen/core/bad.hpp>\n" or \
            captured["kwargs"].get("timeout") != COMPILE_TIMEOUT_S:
        return fail("compile_once command/source/timeout is wrong")

    elapsed = compile_once("fakecxx", [], "a.hpp", Path("."),
                           runner=lambda *a, **k: SimpleNamespace(returncode=0, stderr="",
                                                                  stdout=""),
                           clock=iter([2.0, 2.5]).__next__)
    if elapsed != 500.0:
        return fail(f"compile_once duration is wrong: {elapsed}")

    print("measure-header-cost self-test: rotated interleaving, warmup discard, "
          "median/p95/max/spread, protocol/row schema, sample rejection and "
          "compiler-failure mapping checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir")
    parser.add_argument("--sample", default=DEFAULT_SAMPLE)
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--runs", type=int, default=RUNS,
                        help=f"measured interleaved rounds per header (default {RUNS})")
    parser.add_argument("--warmup", type=int, default=WARMUP,
                        help=f"discarded warmup compiles per header (default {WARMUP})")
    parser.add_argument("--self-test", action="store_true",
                        help="run compiler-free self-tests and exit")
    args = parser.parse_args()
    if args.self_test:
        return _self_test()
    if not args.build_dir:
        parser.error("--build-dir is required")
    root = Path(args.root).resolve()
    sample_path = Path(args.sample)
    if not sample_path.is_absolute():
        sample_path = root / sample_path
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    try:
        return run(root, Path(args.build_dir).resolve(), sample_path, output,
                   args.runs, args.warmup)
    except (MeasureError, subprocess.TimeoutExpired) as error:
        print(f"measure: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
