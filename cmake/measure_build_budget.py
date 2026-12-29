#!/usr/bin/env python3
"""Measure the incremental compile budget with Clang `-ftime-trace`.

A fixed sample of translation units is compiled `--warmup` times (default one)
with the durations discarded, then `--samples` measured rounds (default five)
are collected in rotated, interleaved translation-unit order. The p95 of the
measured `ExecuteCompiler` durations is written as the report-only
`incremental_p95_ms` row in `quality/build-budget.tsv`, preserving every other
row and comment. Per-unit sample counts, medians and spreads are printed so a
noisy run is visible. The sample and the command come from the build's
compilation database, so the measurement is repeatable.

Usage:
  measure_build_budget.py --build-dir <dir> [--root DIR] [--output PATH]
                          [--samples N] [--warmup N]
  measure_build_budget.py --self-test
"""

from __future__ import annotations

import argparse
import contextlib
import io
import json
import math
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Callable, Sequence
from types import SimpleNamespace

SAMPLE = (
    "src/exec/control/execution_dependency.cpp",
    "src/chrono/adjtimex_status.cpp",
    "src/core/log_level_json.cpp",
    "src/metrics/metric_daemon_config.cpp",
    "src/exec/instance/instance_lifecycle.cpp",
)
DEFAULT_OUTPUT = "quality/build-budget.tsv"
HEADER = "# metric\tvalue\ttarget\ttarget_date\tadr"
SAMPLES = 5
WARMUP = 1


class MeasureError(Exception):
    """The incremental measurement could not be collected."""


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


def rotated_order(items: Sequence[tuple[str, dict]], round_index: int) -> list[tuple[str, dict]]:
    """Item order for one measured round, rotated to break consecutive runs."""
    if not items:
        return []
    offset = round_index % len(items)
    return list(items[offset:]) + list(items[:offset])


def trace_duration(trace_path: Path) -> float:
    """Extract the ExecuteCompiler duration in milliseconds from a trace file."""
    if not trace_path.is_file():
        raise MeasureError(f"clang did not write {trace_path}")
    try:
        data = json.loads(trace_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise MeasureError(f"malformed trace JSON {trace_path}: {error}") from error
    events = data.get("traceEvents", []) if isinstance(data, dict) else None
    if not isinstance(events, list):
        raise MeasureError(f"malformed trace JSON {trace_path}: missing traceEvents list")
    for event in events:
        if not isinstance(event, dict) or event.get("name") != "ExecuteCompiler":
            continue
        if "dur" not in event:
            continue
        try:
            duration_us = float(event["dur"])
        except (TypeError, ValueError) as error:
            raise MeasureError(f"malformed ExecuteCompiler duration in {trace_path}") from error
        return duration_us / 1000.0
    raise MeasureError(f"no ExecuteCompiler event in {trace_path}")


def compile_one(entry: dict, output: Path,
                runner: Callable[..., object] | None = None) -> float:
    """Compile one sample TU and return its traced compiler duration in ms."""
    run = runner or subprocess.run
    run(command_for(entry, output), cwd=entry["directory"], check=True,
        stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    return trace_duration(output.with_suffix(".json"))


def collect_measurements(items: Sequence[tuple[str, dict]], rounds: int, warmup: int,
                         compile_item: Callable[[dict], float]) -> dict[str, list[float]]:
    """Discard warmups, then append traced durations in interleaved rotated rounds."""
    samples: dict[str, list[float]] = {label: [] for label, _entry in items}
    for _label, entry in items:
        for _ in range(max(0, warmup)):
            compile_item(entry)
    for round_index in range(max(1, rounds)):
        for label, entry in rotated_order(items, round_index):
            samples[label].append(compile_item(entry))
    return samples


def select_samples(root: Path, database: list[dict]) -> tuple[list[tuple[str, dict]], list[str]]:
    """Find the fixed sample TUs in the compilation database."""
    by_file = {os.path.realpath(entry["file"]): entry for entry in database}
    found: list[tuple[str, dict]] = []
    missing: list[str] = []
    for relative in SAMPLE:
        entry = by_file.get(os.path.realpath(root / relative))
        if entry is None:
            missing.append(relative)
        else:
            found.append((relative, entry))
    return found, missing


def update_output_text(text: str, p95: float) -> str:
    """Replace only the report-only incremental row in a five-column TSV."""
    rows: list[str] = []
    found = False
    for raw in text.splitlines():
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
    return "\n".join(rows) + "\n"


def _complete_measurement(root: Path, output: Path,
                          found: Sequence[tuple[str, dict]], samples: int,
                          warmup: int, compile_item: Callable[[dict], float]) -> int:
    measured = collect_measurements(found, samples, warmup, compile_item)
    durations: list[float] = []
    for relative, _entry in found:
        values = measured[relative]
        durations.extend(values)
        median = percentile(values, 0.5)
        print(f"measure: {relative}: {len(values)} sample(s), median {median:.1f} ms, "
              f"spread {spread_pct(values, median):.1f}%")
    if not durations:
        print("measure: no samples measured", file=sys.stderr)
        return 2
    p95 = percentile(durations, 0.95)
    output.parent.mkdir(parents=True, exist_ok=True)
    existing = output.read_text(encoding="utf-8") if output.is_file() else ""
    output.write_text(update_output_text(existing, p95), encoding="utf-8")
    print(f"measure: incremental p95 {p95:.1f} ms over {len(durations)} sample(s) -> {output}")
    return 0


def run(root: Path, build: Path, output: Path, samples: int, warmup: int,
        compile_item: Callable[[dict], float] | None = None) -> int:
    database_path = build / "compile_commands.json"
    try:
        database = json.loads(database_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"measure: cannot read {database_path}: {error}", file=sys.stderr)
        return 2
    found, missing = select_samples(root, database)
    for relative in missing:
        print(f"measure: sample not in the build: {relative}", file=sys.stderr)
    if not found:
        print("measure: no samples measured", file=sys.stderr)
        return 2
    if compile_item is not None:
        return _complete_measurement(root, output, found, samples, warmup, compile_item)
    with tempfile.TemporaryDirectory(prefix="nexigen-trace-") as directory:
        counter = 0

        def compile_with_temp(entry: dict) -> float:
            nonlocal counter
            counter += 1
            return compile_one(entry, Path(directory) / f"unit{counter}.o")

        return _complete_measurement(root, output, found, samples, warmup,
                                     compile_with_temp)


def self_test() -> int:
    def fail(message: str) -> int:
        print(f"self-test FAILED: {message}")
        return 1

    output = Path("/tmp/fixture/unit.o")
    entry = {"command": "clang++ -std=c++23 -I/inc -o unit.o -MF unit.d -MT target "
                         "-MD -c --coverage src/foo.cpp"}
    if command_for(entry, output) != [
        "clang++", "-std=c++23", "-I/inc", "src/foo.cpp",
        "-ftime-trace", "-c", "-o", str(output),
    ]:
        return fail(f"command_for is wrong: {command_for(entry, output)}")

    items = [("a.cpp", {"id": "a"}), ("b.cpp", {"id": "b"}), ("c.cpp", {"id": "c"})]
    calls: list[tuple[str, int]] = []
    counter = 0

    def fake_compile(item: dict) -> float:
        nonlocal counter
        counter += 1
        calls.append((item["id"], counter))
        return float(counter)

    measured = collect_measurements(items, 3, 1, fake_compile)
    expected_calls = [
        ("a", 1), ("b", 2), ("c", 3),
        ("a", 4), ("b", 5), ("c", 6),
        ("b", 7), ("c", 8), ("a", 9),
        ("c", 10), ("a", 11), ("b", 12),
    ]
    if calls != expected_calls:
        return fail(f"warmup/interleaving call order is wrong: {calls}")
    if measured != {"a.cpp": [4.0, 9.0, 11.0], "b.cpp": [5.0, 7.0, 12.0],
                    "c.cpp": [6.0, 8.0, 10.0]}:
        return fail(f"warmup durations leaked into samples: {measured}")
    if any(len(values) != 3 for values in measured.values()):
        return fail("per-unit sample counts are wrong")

    durations = [10.0, 20.0, 30.0, 40.0]
    median = percentile(durations, 0.5)
    if median != 20.0 or percentile(durations, 0.95) != 40.0:
        return fail("percentile formulas are wrong")
    if spread_pct(durations, median) != 150.0 or spread_pct([0.0, 0.0], 0.0) != 0.0:
        return fail("spread_pct formula is wrong")

    trace_text = json.dumps({"traceEvents": [
        {"name": "Other", "dur": 999},
        {"name": "ExecuteCompiler", "dur": 123456},
    ]})
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        trace = root / "unit.json"
        trace.write_text(trace_text, encoding="utf-8")
        if abs(trace_duration(trace) - 123.456) > 1e-9:
            return fail("trace extraction is wrong")
        malformed = root / "bad.json"
        malformed.write_text("{not json", encoding="utf-8")
        try:
            trace_duration(malformed)
            return fail("malformed trace JSON was accepted")
        except MeasureError:
            pass
        no_event = root / "no-event.json"
        no_event.write_text(json.dumps({"traceEvents": [{"name": "Other"}]}), encoding="utf-8")
        try:
            trace_duration(no_event)
            return fail("a trace without ExecuteCompiler was accepted")
        except MeasureError:
            pass
        try:
            trace_duration(root / "missing.json")
            return fail("a missing trace file was accepted")
        except MeasureError:
            pass

        trace.write_text(trace_text, encoding="utf-8")

        def fake_runner(command, **kwargs):
            captured_output = Path(command[-1])
            captured_output.with_suffix(".json").write_text(trace_text, encoding="utf-8")
            return SimpleNamespace(returncode=0)

        traced = compile_one({"directory": str(root), "command": "clang++ src/foo.cpp"},
                             root / "unit0.o", runner=fake_runner)
        if abs(traced - 123.456) > 1e-9:
            return fail(f"compile_one trace duration is wrong: {traced}")

        source_text = ("# metric\tvalue\ttarget\ttarget_date\tadr\n"
                       "public_headers\t567\t-\t-\t-\n"
                       "incremental_p95_ms\t1523.9\t-\t-\t-\n"
                       "json_direct_carriers\t8\t8\t-\t0059-compile-surface-wave3.md\n")
        updated = update_output_text(source_text, 222.2)
        expected_updated = ("# metric\tvalue\ttarget\ttarget_date\tadr\n"
                            "public_headers\t567\t-\t-\t-\n"
                            "incremental_p95_ms\t222.2\t-\t-\t-\n"
                            "json_direct_carriers\t8\t8\t-\t0059-compile-surface-wave3.md\n")
        if updated != expected_updated:
            return fail(f"incremental row replacement changed other rows: {updated!r}")
        if update_output_text("", 11.0) != HEADER + "\nincremental_p95_ms\t11.0\t-\t-\t-\n":
            return fail("missing output file did not get the header and incremental row")
        appended = update_output_text("public_headers\t567\t-\t-\t-\n", 33.3)
        if appended.splitlines()[0] != "public_headers\t567\t-\t-\t-" or \
                appended.splitlines()[1] != "incremental_p95_ms\t33.3\t-\t-\t-":
            return fail("a missing incremental row was not appended cleanly")

        for relative in SAMPLE:
            path = root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("", encoding="utf-8")
        database = [{"file": str(root / relative), "directory": str(root),
                     "command": "clang++ src.cpp"} for relative in SAMPLE[:2]]
        found, missing = select_samples(root, database)
        if [label for label, _entry in found] != list(SAMPLE[:2]) or \
                missing != list(SAMPLE[2:]):
            return fail(f"sample selection is wrong: found={found}, missing={missing}")

        build = root / "build"
        build.mkdir()
        (build / "compile_commands.json").write_text(json.dumps(database), encoding="utf-8")
        output_file = root / "build-budget.tsv"
        output_file.write_text(source_text, encoding="utf-8")
        with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
            status = run(root, build, output_file, 2, 1,
                         compile_item=lambda item: float(item["file"].endswith(".cpp")))
        if status != 0:
            return fail("a partially available sample did not measure the found TUs")
        if "incremental_p95_ms\t1.0\t-\t-\t-" not in output_file.read_text(encoding="utf-8"):
            return fail("the partial sample did not update the incremental row")

        (build / "compile_commands.json").write_text("[]", encoding="utf-8")
        with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
            status = run(root, build, output_file, 2, 1,
                         compile_item=lambda item: 1.0)
        if status != 2:
            return fail("an empty sample set did not fail with exit 2")

    print("measure-build-budget self-test: command_for, warmup/interleaving counts, "
          "trace extraction/errors, percentile/spread, row replacement/preservation "
          "and missing-sample behavior checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir")
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--samples", type=int, default=SAMPLES,
                        help=f"measured interleaved rounds per sample TU (default {SAMPLES})")
    parser.add_argument("--warmup", type=int, default=WARMUP,
                        help=f"discarded warmup compiles per sample TU (default {WARMUP})")
    parser.add_argument("--self-test", action="store_true",
                        help="run compiler-free self-tests and exit")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if not args.build_dir:
        parser.error("--build-dir is required")
    root = Path(args.root).resolve()
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    try:
        return run(root, Path(args.build_dir).resolve(), output,
                   args.samples, args.warmup)
    except (MeasureError, subprocess.CalledProcessError, OSError) as error:
        print(f"measure: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
