#!/usr/bin/env python3
"""Aggregate GCC gcov JSON output for the nexigen coverage target.

Only the library and tool sources (include/, src/, tools/) are scored; tests,
examples and system headers are ignored. Coverage is line coverage: a source
line counts as covered when it was executed by at least one object file.

Usage:
  coverage_report.py --clean-only --build-dir <dir>
  coverage_report.py --build-dir <dir> --source-dir <dir> [--gcov gcov]
                     [--fail-under 85]
"""

from __future__ import annotations

import argparse
import gzip
import glob
import json
import os
import subprocess
import sys
import tempfile
from collections import defaultdict


def clean_counters(build_dir: str) -> int:
    removed = 0
    for path in glob.glob(os.path.join(build_dir, "**", "*.gcda"), recursive=True):
        try:
            os.remove(path)
            removed += 1
        except OSError:
            pass
    return removed


def collect_line_counts(build_dir: str, source_dir: str, gcov: str) -> dict:
    source_dir = os.path.realpath(source_dir) + os.sep
    gcda_files = sorted(glob.glob(os.path.join(build_dir, "**", "*.gcda"), recursive=True))
    if not gcda_files:
        raise SystemExit("coverage: no .gcda files found; build and run the unit tests first")

    counts: dict[tuple[str, int], int] = {}
    with tempfile.TemporaryDirectory(prefix="nexigen-gcov-") as root:
        for index, gcda in enumerate(gcda_files):
            work = os.path.join(root, f"obj{index:04d}")
            os.makedirs(work, exist_ok=True)
            try:
                subprocess.run(
                    [gcov, "-j", "-o", os.path.dirname(gcda), gcda],
                    cwd=work,
                    check=True,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            except (OSError, subprocess.CalledProcessError) as error:
                raise SystemExit(f"coverage: gcov failed for {gcda}: {error}") from error

            for report in glob.glob(os.path.join(work, "**", "*.gcov.json.gz"), recursive=True):
                with gzip.open(report, "rt", encoding="utf-8") as handle:
                    data = json.load(handle)
                for source in data.get("files", []):
                    name = os.path.realpath(source.get("file", ""))
                    if not name.startswith(source_dir):
                        continue
                    rel = name[len(source_dir):]
                    if not (
                        rel.startswith("include/")
                        or rel.startswith("src/")
                        or rel.startswith("tools/")
                    ):
                        continue
                    for entry in source.get("lines", []):
                        key = (name, int(entry.get("line_number", 0)))
                        count = int(entry.get("count", 0))
                        if count > counts.get(key, -1):
                            counts[key] = count
    return counts


def summarize(counts: dict, source_dir: str) -> tuple[int, int, dict[str, list[int]]]:
    source_dir = os.path.realpath(source_dir)
    def module_of(path: str) -> str:
        rel = os.path.realpath(path)[len(source_dir) + 1:]
        parts = rel.split(os.sep)
        if len(parts) >= 3 and parts[0] == "include" and parts[1] == "nexigen":
            return parts[2]
        if len(parts) >= 2 and parts[0] == "src":
            return parts[1]
        if len(parts) >= 2 and parts[0] == "tools":
            return "tools"
        return "other"

    totals: dict[str, list[int]] = defaultdict(lambda: [0, 0])
    for (path, _), count in counts.items():
        bucket = module_of(path)
        totals[bucket][0] += 1
        if count > 0:
            totals[bucket][1] += 1

    preferred = [
        "core",
        "chrono",
        "logging",
        "metrics",
        "tracing",
        "diagnostics",
        "app",
        "exec",
        "hub",
        "tools",
    ]
    modules = [module for module in preferred if module in totals]
    modules += sorted(
        module for module in totals if module not in preferred and module != "other"
    )
    if "other" in totals:
        modules.append("other")

    def percent(hit: int, total: int) -> float:
        return 100.0 * hit / total if total else 0.0

    print("\nnexigen coverage (line, unit tests only)\n")
    print(f"{'module':14} {'covered':>8} {'total':>8} {'%':>8}")
    print("-" * 42)
    overall_hit = overall_total = 0
    for module in modules:
        if module not in totals:
            continue
        total, hit = totals[module][0], totals[module][1]
        if total == 0:
            continue
        overall_hit += hit
        overall_total += total
        print(f"{module:14} {hit:8d} {total:8d} {percent(hit, total):7.1f}%")
    print("-" * 42)
    print(f"{'TOTAL':14} {overall_hit:8d} {overall_total:8d} "
          f"{percent(overall_hit, overall_total):7.1f}%\n")
    return overall_hit, overall_total, totals


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--source-dir", default=os.getcwd())
    parser.add_argument("--gcov", default="gcov")
    parser.add_argument("--clean-only", action="store_true")
    parser.add_argument("--fail-under", type=float, default=0.0)
    parser.add_argument(
        "--module-fail-under",
        action="append",
        default=[],
        metavar="MODULE=PERCENT",
        help="fail when one module's line coverage is below PERCENT "
             "(repeatable, for example exec=90)",
    )
    parser.add_argument(
        "--file-fail-under",
        action="append",
        default=[],
        metavar="PATH=PERCENT",
        help="fail when one source file's line coverage is below PERCENT "
             "(repeatable, path relative to --source-dir)",
    )
    args = parser.parse_args()
    build_dir = os.path.realpath(args.build_dir)

    if args.clean_only:
        removed = clean_counters(build_dir)
        print(f"coverage: removed {removed} .gcda counter file(s)")
        return 0

    module_gates: list[tuple[str, float]] = []
    for entry in args.module_fail_under:
        name, separator, value = entry.partition("=")
        if not separator or not name or not value:
            raise SystemExit(
                f"coverage: invalid --module-fail-under '{entry}' "
                "(expected MODULE=PERCENT)")
        try:
            module_gates.append((name, float(value)))
        except ValueError as error:
            raise SystemExit(
                f"coverage: invalid percentage in --module-fail-under '{entry}'"
            ) from error

    file_gates: list[tuple[str, float]] = []
    for entry in args.file_fail_under:
        name, separator, value = entry.rpartition("=")
        if not separator or not name or not value:
            raise SystemExit(
                f"coverage: invalid --file-fail-under '{entry}' "
                "(expected PATH=PERCENT)")
        try:
            file_gates.append((name, float(value)))
        except ValueError as error:
            raise SystemExit(
                f"coverage: invalid percentage in --file-fail-under '{entry}'"
            ) from error

    counts = collect_line_counts(build_dir, args.source_dir, args.gcov)
    hit, total, modules = summarize(counts, args.source_dir)
    failed = False
    # The report prints one decimal, so a value that displays as the floor must
    # not fail it: allow half of the displayed unit (0.05 percentage points).
    tolerance = 0.05
    if args.fail_under > 0.0:
        coverage = 100.0 * hit / total if total else 0.0
        if coverage + tolerance < args.fail_under:
            print(f"coverage: {coverage:.1f}% is below the required {args.fail_under:.1f}%")
            failed = True
    for name, threshold in module_gates:
        values = modules.get(name)
        if values is None or values[0] == 0:
            print(f"coverage: module '{name}' is missing from the report")
            failed = True
            continue
        module_total, module_hit = values[0], values[1]
        coverage = 100.0 * module_hit / module_total
        if coverage + tolerance < threshold:
            print(f"coverage: module '{name}' is {coverage:.1f}%, "
                  f"below the required {threshold:.1f}%")
            failed = True
    for path, threshold in file_gates:
        absolute = os.path.realpath(os.path.join(args.source_dir, path))
        lines = [(key, count) for key, count in counts.items() if key[0] == absolute]
        if not lines:
            print(f"coverage: file '{path}' is missing from the report")
            failed = True
            continue
        file_hit = sum(1 for _, count in lines if count > 0)
        file_total = len(lines)
        coverage = 100.0 * file_hit / file_total
        if coverage + tolerance < threshold:
            print(f"coverage: file '{path}' is {coverage:.1f}%, "
                  f"below the required {threshold:.1f}%")
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
