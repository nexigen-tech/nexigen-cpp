#!/usr/bin/env python3
"""Aggregate GCC gcov JSON output for the nexigen coverage target.

The denominator is the *built* source set: every source that
`compile_commands.json` compiles under `include/`, `src/` or `tools/`, plus
every header gcov reported for one of those translation units. A compiled file
that executed no line is scored as 0 % instead of disappearing from the report
(change quality-9-5, design D2).

Files that cannot be scored are declared in `cmake/coverage-exclusions.tsv`
with a mandatory reason; every run prints the excluded file count, line count
and share of the built source set. `--require-exclusion` turns "a built file
was skipped without a declaration" into a failure instead of a warning.

Coverage is line coverage (a line counts when any object executed it) plus
branch coverage when gcov emitted branch data.

Usage:
  coverage_report.py --clean-only --build-dir <dir>
  coverage_report.py --build-dir <dir> --source-dir <dir> [--gcov gcov]
                     [--compile-commands <dir>/compile_commands.json]
                     [--exclusions <dir>/cmake/coverage-exclusions.tsv]
                     [--require-exclusion]
                     [--fail-under 92] [--module-fail-under exec=82]
                     [--file-fail-under path=99] [--branch-fail-under core=85]
"""

from __future__ import annotations

import argparse
import contextlib
import fnmatch
import gzip
import glob
import io
import json
import os
import re
import subprocess
import sys
import tempfile
from collections import defaultdict

SCORED_PREFIXES = ("include/", "src/", "tools/")
SOURCE_SUFFIXES = (".cpp", ".cc", ".cxx", ".c")
# Tool entry points that only link the vendor-driver scaffold. They need vendor
# hardware that CI lacks, so they are scored as their own bucket with a dated
# floor instead of dragging the coverable `tools` target (change
# raise-tools-coverage; `canvbus` and `canmon` are software-only and stay in
# `tools`).
HARDWARE_TOOLS = ("nexigen-canrx-hw", "nexigen-cantx-hw")
# Shared glue included only by the hardware CAN entry points above; it belongs
# to the same deferred bucket (change raise-aggregate-coverage).
HARDWARE_TOOL_FILES = ("tools/detail/can_tool_common.hpp", "tools/detail/can_hw_tool.hpp")
# The report prints one decimal, so a value that displays as the floor must not
# fail it: allow half of the displayed unit (0.05 percentage points).
TOLERANCE = 0.05


def clean_counters(build_dir: str) -> int:
    removed = 0
    for path in glob.glob(os.path.join(build_dir, "**", "*.gcda"), recursive=True):
        try:
            os.remove(path)
            removed += 1
        except OSError:
            pass
    return removed


def load_compile_commands(path: str, source_dir: str,
                          scored_only: bool = True) -> set[str]:
    """Return the real paths of sources the build compiles.

    With `scored_only` the result is limited to include/, src/ and tools/;
    otherwise every source the current configuration compiles is returned, so
    a stale object from an earlier configuration can be recognised.
    """
    try:
        with open(path, "r", encoding="utf-8") as handle:
            entries = json.load(handle)
    except OSError:
        return set()
    sources: set[str] = set()
    prefix = os.path.realpath(source_dir) + os.sep
    for entry in entries:
        candidate = entry.get("file", "")
        if not candidate.lower().endswith(SOURCE_SUFFIXES):
            continue
        name = os.path.realpath(candidate)
        if not name.startswith(prefix):
            continue
        rel = name[len(prefix):]
        if not scored_only or rel.startswith(SCORED_PREFIXES):
            sources.add(name)
    return sources


def collect_line_counts(gcov: str, build_dir: str, source_dir: str,
                        compiled: set[str] | None = None) -> tuple[
        dict[tuple[str, int], int], dict[tuple[str, int, int], int], set[str]]:
    """Run gcov over every compiled object and merge its counts.

    gcov is driven by the `.gcno` note file: when the matching `.gcda` counter
    is absent gcov assumes "not executed", which is exactly the honest zero the
    report needs. Returns (line counts, branch counts, files seen).
    """
    source_dir = os.path.realpath(source_dir) + os.sep
    notes = sorted(glob.glob(os.path.join(build_dir, "**", "*.gcno"), recursive=True))
    if not notes:
        raise SystemExit(
            "coverage: no .gcno files found; build the instrumented tree first")

    counts: dict[tuple[str, int], int] = {}
    branches: dict[tuple[str, int, int], int] = {}
    seen: set[str] = set()
    with tempfile.TemporaryDirectory(prefix="nexigen-gcov-") as root:
        for index, note in enumerate(notes):
            work = os.path.join(root, f"obj{index:04d}")
            os.makedirs(work, exist_ok=True)
            try:
                subprocess.run(
                    [gcov, "-j", "-b", "-o", note, note],
                    cwd=work,
                    check=True,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            except (OSError, subprocess.CalledProcessError) as error:
                raise SystemExit(f"coverage: gcov failed for {note}: {error}") from error

            for report in glob.glob(os.path.join(work, "**", "*.gcov.json.gz"), recursive=True):
                with gzip.open(report, "rt", encoding="utf-8") as handle:
                    data = json.load(handle)
                if compiled is not None:
                    sources = {os.path.realpath(source.get("file", ""))
                               for source in data.get("files", [])}
                    if sources.isdisjoint(compiled):
                        # A stale .gcno from an earlier configuration that the
                        # current compilation database does not build.
                        continue
                for source in data.get("files", []):
                    name = os.path.realpath(source.get("file", ""))
                    if not name.startswith(source_dir):
                        continue
                    rel = name[len(source_dir):]
                    if not rel.startswith(SCORED_PREFIXES):
                        continue
                    seen.add(name)
                    for entry in source.get("lines", []):
                        line = int(entry.get("line_number", 0))
                        count = int(entry.get("count", 0))
                        key = (name, line)
                        if count > counts.get(key, -1):
                            counts[key] = count
                        for index, branch in enumerate(entry.get("branches", [])):
                            branch_key = (name, line, index)
                            branch_count = int(branch.get("count", 0))
                            if branch_count > branches.get(branch_key, -1):
                                branches[branch_key] = branch_count
    return counts, branches, seen


def parse_exclusions(text: str) -> tuple[list[tuple[str, str]], list[str]]:
    """Parse the exclusion table; return (entries, errors)."""
    entries: list[tuple[str, str]] = []
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen and "path-glob" in raw:
                header_seen = True
            elif not header_seen:
                errors.append(
                    f"exclusions:{number}: first comment must be '# path-glob<TAB>reason'")
            continue
        if raw != raw.rstrip():
            errors.append(f"exclusions:{number}: trailing whitespace is not allowed")
            continue
        cells = raw.split("\t")
        if len(cells) != 2:
            errors.append(
                f"exclusions:{number}: expected 2 tab-separated fields, got {len(cells)}")
            continue
        pattern, reason = cells
        if not pattern or not reason:
            errors.append(f"exclusions:{number}: both the glob and the reason are required")
            continue
        entries.append((pattern, reason))
    if not header_seen:
        errors.append("exclusions: missing the '# path-glob<TAB>reason' header")
    return entries, errors


def excluded_paths(built: set[str], entries: list[tuple[str, str]],
                   source_dir: str) -> dict[str, str]:
    """Return real path -> reason for every built file matched by a glob."""
    prefix = os.path.realpath(source_dir) + os.sep
    matches: dict[str, str] = {}
    for path in built:
        rel = path[len(prefix):]
        for pattern, reason in entries:
            if fnmatch.fnmatchcase(rel, pattern):
                matches[path] = reason
                break
    return matches


def missing_compiled(compiled: set[str], seen: set[str],
                     excluded: dict[str, str]) -> list[str]:
    """Compiled sources that produced no gcov data and are not declared."""
    return sorted(path for path in compiled if path not in seen and path not in excluded)


def is_test_source(path: str, source_dir: str) -> bool:
    """Return whether a built source is a test-only tool translation unit.

    Only paths under `tools/` are candidates. A `tests` path segment or a
    basename stem ending in `_test`/`_tests` marks a test-only file; product
    tool sources (`main.cpp`, `model/*.cpp`, ...) stay in the scored set.
    """
    root = os.path.realpath(source_dir)
    name = os.path.realpath(path)
    try:
        rel = os.path.relpath(name, root)
    except ValueError:
        return False
    rel = rel.replace(os.sep, "/")
    if rel == ".." or rel.startswith("../"):
        return False
    parts = rel.split("/")
    if not parts or parts[0] != "tools":
        return False
    if any(part == "tests" for part in parts):
        return True
    stem = os.path.splitext(parts[-1])[0]
    return stem.endswith("_test") or stem.endswith("_tests")


def test_only_paths(counts: dict, branches: dict,
                    source_dir: str) -> set[str]:
    """Return every test-only tool path present in gcov line/branch counts."""
    paths = {path for path, _ in counts}
    paths |= {path for path, _line, _index in branches}
    return {path for path in paths if is_test_source(path, source_dir)}


def summarize(counts: dict, branches: dict, source_dir: str) -> tuple[
        int, int, int, int, dict[str, list[int]], dict[str, list[int]]]:
    source_dir = os.path.realpath(source_dir)

    def module_of(path: str) -> str:
        rel = os.path.realpath(path)[len(source_dir) + 1:]
        parts = rel.split(os.sep)
        if len(parts) >= 3 and parts[0] == "include" and parts[1] == "nexigen":
            return parts[2]
        if len(parts) >= 2 and parts[0] == "src":
            return parts[1]
        if len(parts) >= 2 and parts[0] == "tools":
            if rel in HARDWARE_TOOL_FILES:
                return "tools-hw"
            # Hardware-dependent CAN entry points are their own bucket: they
            # only link the vendor driver scaffold, so CI cannot execute them
            # and they must not lower the coverable `tools` target.
            if parts[1] in HARDWARE_TOOLS:
                return "tools-hw"
            if parts[1] in ("nexigen-canview", "nexigen-logview", "nexigen-videoview"):
                return parts[1].removeprefix("nexigen-")
            return "tools"
        return "other"

    totals: dict[str, list[int]] = defaultdict(lambda: [0, 0])
    line_totals: dict[str, list[int]] = defaultdict(lambda: [0, 0])
    for (path, _), count in counts.items():
        bucket = module_of(path)
        totals[bucket][0] += 1
        if count > 0:
            totals[bucket][1] += 1
    for (path, _line, _index), count in branches.items():
        bucket = module_of(path)
        line_totals[bucket][0] += 1
        if count > 0:
            line_totals[bucket][1] += 1

    preferred = [
        "core",
        "chrono",
        "logging",
        "metrics",
        "tracing",
        "diagnostics",
        "app",
        "exec",
        "com",
        "phm",
        "sm",
        "canview",
        "logview",
        "videoview",
        "tools",
        "tools-hw",
    ]
    modules = [module for module in preferred if module in totals]
    modules += sorted(
        module for module in totals if module not in preferred and module != "other"
    )
    if "other" in totals:
        modules.append("other")

    def percent(hit: int, total: int) -> float:
        return 100.0 * hit / total if total else 0.0

    has_branches = any(values[0] for values in line_totals.values())
    print("\nnexigen coverage (line, compiled source set)\n")
    if has_branches:
        print(f"{'module':14} {'covered':>8} {'total':>8} {'%':>8} "
              f"{'br-hit':>8} {'br-tot':>8} {'br-%':>8}")
        print("-" * 70)
    else:
        print(f"{'module':14} {'covered':>8} {'total':>8} {'%':>8}")
        print("-" * 42)
    overall_hit = overall_total = 0
    overall_branch_hit = overall_branch_total = 0
    for module in modules:
        if module not in totals:
            continue
        total, hit = totals[module][0], totals[module][1]
        if total == 0:
            continue
        overall_hit += hit
        overall_total += total
        branch_total, branch_hit = line_totals.get(module, (0, 0))
        overall_branch_hit += branch_hit
        overall_branch_total += branch_total
        if has_branches:
            print(f"{module:14} {hit:8d} {total:8d} {percent(hit, total):7.1f}% "
                  f"{branch_hit:8d} {branch_total:8d} "
                  f"{percent(branch_hit, branch_total):7.1f}%")
        else:
            print(f"{module:14} {hit:8d} {total:8d} {percent(hit, total):7.1f}%")
    if has_branches:
        print("-" * 70)
        print(f"{'TOTAL':14} {overall_hit:8d} {overall_total:8d} "
              f"{percent(overall_hit, overall_total):7.1f}% "
              f"{overall_branch_hit:8d} {overall_branch_total:8d} "
              f"{percent(overall_branch_hit, overall_branch_total):7.1f}%\n")
    else:
        print("-" * 42)
        print(f"{'TOTAL':14} {overall_hit:8d} {overall_total:8d} "
              f"{percent(overall_hit, overall_total):7.1f}%\n")

    return (overall_hit, overall_total, overall_branch_hit, overall_branch_total,
            totals, line_totals)


def report_exclusions(counts: dict, branches: dict, compiled: set[str],
                      seen: set[str], exclusions: list[tuple[str, str]],
                      source_dir: str) -> int:
    """Print the declared exclusions; return their executable line count."""
    source_dir = os.path.realpath(source_dir)
    prefix = source_dir + os.sep
    built = {path for path, _ in counts}
    built |= {path for path, _line, _index in branches}
    built |= compiled | seen
    matches = excluded_paths(built, exclusions, source_dir)
    excluded_lines = sum(1 for path, _line in counts if path in matches)
    denominator = sum(1 for _ in counts) + excluded_lines
    share = 100.0 * excluded_lines / denominator if denominator else 0.0
    print(f"excluded: {len(matches)} file(s), {excluded_lines} line(s) "
          f"({share:.1f}% of the built source set)")
    per_pattern: dict[str, list[int]] = defaultdict(lambda: [0, 0])
    reasons = dict(exclusions)
    for path in matches:
        rel = path[len(prefix):]
        pattern = next(pattern for pattern, _ in exclusions
                       if fnmatch.fnmatchcase(rel, pattern))
        per_pattern[pattern][0] += 1
        per_pattern[pattern][1] += sum(
            1 for (count_path, _line) in counts if count_path == path)
    for pattern, _reason in exclusions:
        files, lines = per_pattern.get(pattern, (0, 0))
        print(f"  {pattern}: {files} file(s), {lines} line(s) - {reasons[pattern]}")
    return excluded_lines


def _parse_gates(entries: list[str], option: str,
                 path_like: bool) -> list[tuple[str, float]]:
    gates: list[tuple[str, float]] = []
    for entry in entries:
        if path_like:
            name, separator, value = entry.rpartition("=")
        else:
            name, separator, value = entry.partition("=")
        if not separator or not name or not value:
            raise SystemExit(
                f"coverage: invalid {option} '{entry}' (expected NAME=PERCENT)")
        try:
            gates.append((name, float(value)))
        except ValueError as error:
            raise SystemExit(
                f"coverage: invalid percentage in {option} '{entry}'") from error
    return gates


def evaluate(args: argparse.Namespace, hit: int, total: int,
             branch_hit: int, branch_total: int,
             modules: dict[str, list[int]], branch_modules: dict[str, list[int]],
             module_gates: list[tuple[str, float]],
             file_gates: list[tuple[str, float]],
             branch_gates: list[tuple[str, float]],
             counts: dict) -> bool:
    failed = False
    if args.fail_under > 0.0:
        coverage = 100.0 * hit / total if total else 0.0
        if coverage + TOLERANCE < args.fail_under:
            print(f"coverage: {coverage:.1f}% is below the required {args.fail_under:.1f}%")
            failed = True
    for name, threshold in module_gates:
        values = modules.get(name)
        if values is None or values[0] == 0:
            print(f"coverage: module '{name}' is missing from the report")
            failed = True
            continue
        coverage = 100.0 * values[1] / values[0]
        if coverage + TOLERANCE < threshold:
            print(f"coverage: module '{name}' is {coverage:.1f}%, "
                  f"below the required {threshold:.1f}%")
            failed = True
    for name, threshold in branch_gates:
        values = branch_modules.get(name)
        if values is None or values[0] == 0:
            print(f"coverage: module '{name}' has no branch data; "
                  f"the declared branch floor {threshold:.1f}% cannot be met")
            failed = True
            continue
        coverage = 100.0 * values[1] / values[0]
        if coverage + TOLERANCE < threshold:
            print(f"coverage: module '{name}' branch coverage is {coverage:.1f}%, "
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
        if coverage + TOLERANCE < threshold:
            print(f"coverage: file '{path}' is {coverage:.1f}%, "
                  f"below the required {threshold:.1f}%")
            failed = True
    return failed


def run_report(args: argparse.Namespace) -> int:
    build_dir = os.path.realpath(args.build_dir)
    source_dir = os.path.realpath(args.source_dir)
    compile_commands = args.compile_commands or os.path.join(build_dir, "compile_commands.json")
    exclusions_path = args.exclusions or os.path.join(source_dir, "cmake", "coverage-exclusions.tsv")

    module_gates = _parse_gates(args.module_fail_under, "--module-fail-under", False)
    file_gates = _parse_gates(args.file_fail_under, "--file-fail-under", True)
    branch_gates = _parse_gates(args.branch_fail_under, "--branch-fail-under", False)

    exclusions: list[tuple[str, str]] = []
    try:
        exclusions_text = open(exclusions_path, "r", encoding="utf-8").read()
    except OSError as error:
        if args.require_exclusion:
            raise SystemExit(
                f"coverage: cannot read the exclusion table {exclusions_path}: {error}")
        print(f"coverage: warning: no exclusion table at {exclusions_path}")
    else:
        exclusions, exclusion_errors = parse_exclusions(exclusions_text)
        if exclusion_errors:
            for message in exclusion_errors:
                print(message)
            raise SystemExit("coverage: the exclusion table is invalid")

    compiled = load_compile_commands(compile_commands, source_dir)
    all_compiled = load_compile_commands(compile_commands, source_dir, scored_only=False)
    if not compiled and args.require_exclusion:
        raise SystemExit(
            f"coverage: cannot read a compiled source set from {compile_commands}; "
            "--require-exclusion needs the compilation database")

    counts, branches, seen = collect_line_counts(args.gcov, build_dir, source_dir, all_compiled)
    test_only = test_only_paths(counts, branches, source_dir)
    product_compiled = {path for path in compiled
                        if not is_test_source(path, source_dir)}
    excluded = excluded_paths(compiled | seen, exclusions, source_dir)
    if args.require_exclusion:
        missing = missing_compiled(product_compiled, seen, excluded)
        if missing:
            for path in missing:
                rel = path[len(source_dir) + 1:]
                print(f"coverage: compiled source '{rel}' has no gcov data and no "
                      "declaration in cmake/coverage-exclusions.tsv")
            print(f"coverage: {len(missing)} built file(s) would silently leave the denominator")
            return 1
    else:
        for path in missing_compiled(product_compiled, seen, excluded):
            rel = path[len(source_dir) + 1:]
            print(f"coverage: warning: compiled source '{rel}' produced no gcov data")

    scored = {key: count for key, count in counts.items()
              if key[0] not in excluded and key[0] not in test_only}
    scored_branches = {key: count for key, count in branches.items()
                       if key[0] not in excluded and key[0] not in test_only}
    (hit, total, branch_hit, branch_total, modules, branch_modules) = summarize(
        scored, scored_branches, source_dir)
    report_exclusions(counts, branches, compiled, seen, exclusions, source_dir)
    test_only_lines = sum(1 for path, _line in counts if path in test_only)
    built_lines = len(counts)
    share = 100.0 * test_only_lines / built_lines if built_lines else 0.0
    print(f"test-only: {len(test_only)} file(s), {test_only_lines} line(s) "
          f"({share:.1f}% of the built source set)")
    failed = evaluate(args, hit, total, branch_hit, branch_total, modules,
                      branch_modules, module_gates, file_gates, branch_gates,
                      scored)
    return 1 if failed else 0


# --- self-test -------------------------------------------------------------

_FAKE_GCOV = """#!/usr/bin/env python3
import gzip, json, os, sys
note = sys.argv[-1]
name = os.path.basename(note).removesuffix(".gcno")
cases = os.environ.get("FAKE_GCOV_CASES")
if cases:
    data = {"files": json.loads(cases)[os.path.basename(note)]}
else:
    source = os.environ["FAKE_GCOV_SOURCE"]
    data = {"files": [{"file": source, "lines": [
        {"line_number": 1, "count": 3, "branches": [
            {"count": 2, "fallthrough": True, "throw": False},
            {"count": 0, "fallthrough": False, "throw": False}]},
        {"line_number": 2, "count": 0, "branches": []}]}]}
with gzip.open(f"{name}.gcov.json.gz", "wt", encoding="utf-8") as handle:
    json.dump(data, handle)
"""


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = os.path.realpath(directory)
        source_dir = os.path.join(root, "tree")
        build_dir = os.path.join(root, "build")
        ojb = os.path.join(build_dir, "obj")
        os.makedirs(source_dir)
        os.makedirs(ojb)
        source = os.path.join(source_dir, "src", "core", "thing.cpp")
        os.makedirs(os.path.dirname(source))
        with open(source, "w", encoding="utf-8") as handle:
            handle.write("int thing() { return 1; }\n")
        note = os.path.join(ojb, "thing.gcno")
        open(note, "w", encoding="utf-8").close()

        fake = os.path.join(root, "gcov")
        with open(fake, "w", encoding="utf-8") as handle:
            handle.write(_FAKE_GCOV)
        os.chmod(fake, 0o755)
        os.environ["FAKE_GCOV_SOURCE"] = source

        exclusions = (
            "# path-glob\treason\n"
            "src/core/declared.cpp\tnot reachable from a test\n"
        )
        entries, errors = parse_exclusions(exclusions)
        if errors or len(entries) != 1:
            print(f"self-test FAILED: exclusion fixture produced {errors}")
            return 1

        test_source_cases = {
            "tools/x/tests/y.cpp": True,
            "tools/x/tests/nested/helper.hpp": True,
            "tools/x/model/foo_test.cpp": True,
            "tools/nexigen-logview/ui/logview_ui_tests.cpp": True,
            "tools/x/main.cpp": False,
            "tools/x/model/foo.cpp": False,
            "src/core/foo_test.cpp": False,
        }
        for rel_path, expected in test_source_cases.items():
            actual = is_test_source(os.path.join(source_dir, rel_path), source_dir)
            if actual != expected:
                print(f"self-test FAILED: is_test_source({rel_path}) = {actual}")
                return 1

        counts, branches, seen = collect_line_counts(fake, build_dir, source_dir, {source})
        # @scenario quality/coverage#An unexecuted file scores zero
        if counts.get((source, 1)) != 3 or counts.get((source, 2)) != 0:
            print(f"self-test FAILED: unexecuted line was not scored as zero: {counts}")
            return 1
        if branches.get((source, 1, 1)) != 0:
            print(f"self-test FAILED: branch counts were not collected: {branches}")
            return 1

        compiled = {source,
                    os.path.join(source_dir, "src", "core", "declared.cpp"),
                    os.path.join(source_dir, "src", "core", "missing.cpp")}
        only_thing = {source, os.path.join(source_dir, "src", "core", "missing.cpp")}
        missing = missing_compiled(only_thing, seen, {})
        if [os.path.basename(path) for path in missing] != ["missing.cpp"]:
            print(f"self-test FAILED: missing-file fixture was not detected: {missing}")
            return 1

        declared = excluded_paths(compiled, entries, source_dir)
        if sorted(os.path.basename(path) for path in declared) != ["declared.cpp"]:
            print(f"self-test FAILED: exclusion fixture did not match: {declared}")
            return 1
        remaining = missing_compiled(compiled, seen, declared)
        if [os.path.basename(path) for path in remaining] != ["missing.cpp"]:
            print(f"self-test FAILED: an excluded file still counted as missing: {remaining}")
            return 1

        # Compile-command join: only include/src/tools sources enter the denominator.
        database = os.path.join(build_dir, "compile_commands.json")
        with open(database, "w", encoding="utf-8") as handle:
            json.dump([
                {"file": source},
                {"file": os.path.join(source_dir, "tests", "ignored.cpp")},
            ], handle)
        os.makedirs(os.path.join(source_dir, "tests"))
        loaded = load_compile_commands(database, source_dir)
        if loaded != {source}:
            print(f"self-test FAILED: compile-command join kept the wrong set: {loaded}")
            return 1

        # CLI level: a compiled file without gcov data fails the run.
        argv = argparse.Namespace(
            build_dir=build_dir,
            source_dir=source_dir,
            gcov=fake,
            compile_commands=database,
            exclusions=os.path.join(source_dir, "cmake", "coverage-exclusions.tsv"),
            require_exclusion=True,
            clean_only=False,
            fail_under=0.0,
            module_fail_under=[],
            file_fail_under=[],
            branch_fail_under=[],
        )
        os.makedirs(os.path.dirname(argv.exclusions))
        with open(argv.exclusions, "w", encoding="utf-8") as handle:
            handle.write(exclusions)
        with open(database, "w", encoding="utf-8") as handle:
            json.dump([{"file": source},
                       {"file": os.path.join(source_dir, "src", "core", "missing.cpp")}],
                      handle)
        # @scenario quality/coverage#An undeclared exclusion is rejected
        if run_report(argv) != 1:
            print("self-test FAILED: a synthetic missing-file fixture did not fail the run")
            return 1

        # Floor failure paths: aggregate and module floors must exit non-zero
        # and name the offending gate/module.
        with open(database, "w", encoding="utf-8") as handle:
            json.dump([{"file": source}], handle)
        argv.require_exclusion = True
        argv.fail_under = 95.0
        argv.module_fail_under = []
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            aggregate_rc = run_report(argv)
        aggregate_out = captured.getvalue()
        # @scenario quality/coverage#Aggregate below its floor fails
        if aggregate_rc != 1 or (
                "coverage: 50.0% is below the required 95.0%" not in aggregate_out):
            print("self-test FAILED: aggregate floor failure was not reported")
            print(aggregate_out)
            return 1

        argv.fail_under = 0.0
        argv.module_fail_under = ["core=95.0"]
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            module_rc = run_report(argv)
        module_out = captured.getvalue()
        # @scenario quality/coverage#Coverage gate fails a regression
        if module_rc != 1 or (
                "coverage: module 'core' is 50.0%, below the required 95.0%"
                not in module_out):
            print("self-test FAILED: module floor failure was not reported")
            print(module_out)
            return 1

        # Test-only tool sources: lines/branches leave the scored totals and
        # get their own summary, while product headers covered by a test object
        # stay scored and a compiled test source without gcov data is not a
        # missing product file.
        product_header = os.path.join(source_dir, "include", "nexigen", "core", "thing.hpp")
        test_file = os.path.join(source_dir, "tools", "x", "tests", "y.cpp")
        missing_test = os.path.join(source_dir, "tools", "x", "tests", "missing_test.cpp")
        os.makedirs(os.path.dirname(product_header), exist_ok=True)
        os.makedirs(os.path.dirname(test_file), exist_ok=True)
        with open(product_header, "w", encoding="utf-8") as handle:
            handle.write("// product header\nint header() { return 1; }\n")
        with open(test_file, "w", encoding="utf-8") as handle:
            handle.write("int test_only() { return 1; }\n")
        second_note = os.path.join(ojb, "test.gcno")
        open(second_note, "w", encoding="utf-8").close()
        os.environ["FAKE_GCOV_CASES"] = json.dumps({
            "thing.gcno": [{
                "file": source,
                "lines": [
                    {"line_number": 1, "count": 3, "branches": []},
                    {"line_number": 2, "count": 0, "branches": []},
                ],
            }],
            "test.gcno": [
                {
                    "file": product_header,
                    "lines": [
                        {"line_number": 1, "count": 4, "branches": []},
                        {"line_number": 2, "count": 0, "branches": []},
                    ],
                },
                {
                    "file": test_file,
                    "lines": [
                        {"line_number": 1, "count": 5, "branches": [
                            {"count": 3, "fallthrough": True, "throw": False},
                            {"count": 0, "fallthrough": False, "throw": False}]},
                        {"line_number": 2, "count": 5, "branches": []},
                        {"line_number": 3, "count": 5, "branches": []},
                        {"line_number": 4, "count": 5, "branches": []},
                    ],
                },
            ],
        })
        with open(database, "w", encoding="utf-8") as handle:
            json.dump([
                {"file": source},
                {"file": product_header},
                {"file": test_file},
                {"file": missing_test},
            ], handle)
        argv.require_exclusion = True
        argv.fail_under = 0.0
        argv.module_fail_under = []
        held_argv = argparse.Namespace(**vars(argv))
        captured = io.StringIO()
        try:
            with contextlib.redirect_stdout(captured):
                test_only_rc = run_report(held_argv)
        finally:
            os.environ.pop("FAKE_GCOV_CASES", None)
        test_only_out = captured.getvalue()
        if test_only_rc != 0:
            print("self-test FAILED: test-only fixture failed the report")
            print(test_only_out)
            return 1
        # @scenario quality/coverage#Tool-colocated tests are reported separately
        if "test-only: 1 file(s), 4 line(s)" not in test_only_out:
            print("self-test FAILED: test-only summary missing or wrong")
            print(test_only_out)
            return 1
        # @scenario quality/coverage#Product floors remain product-only
        if not re.search(r"^core\s+2\s+4\s+50\.0%", test_only_out, re.MULTILINE):
            print("self-test FAILED: test-only lines/branches leaked into product totals")
            print(test_only_out)
            return 1
        if re.search(r"^tools\s", test_only_out, re.MULTILINE):
            print("self-test FAILED: test-only tool bucket stayed in the module table")
            print(test_only_out)
            return 1

        print("coverage self-test: unexecuted zero, branches, exclusions, "
              "missing-file fixture, test-only classification and floor gates checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", required=False, default=None)
    parser.add_argument("--source-dir", default=os.getcwd())
    parser.add_argument("--gcov", default="gcov")
    parser.add_argument("--compile-commands", default=None)
    parser.add_argument("--exclusions", default=None)
    parser.add_argument("--require-exclusion", action="store_true")
    parser.add_argument("--clean-only", action="store_true")
    parser.add_argument("--self-test", action="store_true")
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
        "--branch-fail-under",
        action="append",
        default=[],
        metavar="MODULE=PERCENT",
        help="fail when one module's branch coverage is below PERCENT",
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
    if args.self_test:
        return self_test()
    if not args.build_dir:
        parser.error("--build-dir is required")
    if args.clean_only:
        removed = clean_counters(os.path.realpath(args.build_dir))
        print(f"coverage: removed {removed} .gcda counter file(s)")
        return 0
    return run_report(args)


if __name__ == "__main__":
    sys.exit(main())
