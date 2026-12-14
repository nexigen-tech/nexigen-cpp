#!/usr/bin/env python3
"""Run clang-tidy over the configured translation units and enforce a baseline.

The analyzer is pinned. `cmake/tidy-toolchain.txt` records the package, the exact
version to install and the exact `--version` string the gate must observe; a
different `clang-tidy` fails before any translation unit is analyzed (ambiguity
in the tool is the same defect as ambiguity in the baseline).

A new finding fails the gate. The accepted debt lives in
`cmake/tidy-baseline.tsv` as counted `(path, check)` rows with a deadline and a
check-family reason. The baseline is shrink-only: more findings than accepted
fails as a new finding, fewer fails as a stale row, and a row with no finding at
all must be deleted. Only `--write-baseline` edits the file, and it prints the
totals it wrote.

Baseline grammar
----------------
```
# path	check	count	deadline	reason
include/nexigen/core/example.hpp	bugprone-use-after-move	3	2027-03-31	bugprone-review; ADR 0041
```
`path` is repository-relative, `check` is the clang-tidy check name without the
`,warnings-as-errors` suffix, `count` is the number of accepted findings of that
check in that file, `deadline` is an ISO date and `reason` names the check family
(`analyzer`, `bugprone`, `performance`, `security`, `other`), the review rule and
the decision record. Findings are counted by `(path, line, check)` site, so line
drift does not change acceptance and the same header finding reported by many
translation units counts once.

Toolchain grammar
-----------------
```
# package	version	expected_version_string
clang-tidy	19.1.0.1	LLVM version 19.1.0
```

Precompiled headers
-------------------
The pinned analyzer is a vanilla LLVM build, so a precompiled header written by
a distro compiler is unreadable even at the same version: the PCH records the
compiler's branch, which a distro patches and the wheel does not. The gate drops
`-include-pch` from a copy of the compilation database in a temporary directory
and keeps CMake's `-include <cmake_pch.hxx>`, so every translation unit is
analyzed with identical preprocessed input and the analysis does not depend on
the compiler that built the tree.

Usage
-----
  check_tidy.py --build-dir <dir> [--baseline PATH] [--toolchain PATH]
                [--clang-tidy PATH] [--scope src|all] [--jobs N]
                [--write-baseline] [--self-test]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import datetime as _dt
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

DEFAULT_BASELINE = "cmake/tidy-baseline.tsv"
DEFAULT_TOOLCHAIN = "cmake/tidy-toolchain.txt"
DEFAULT_DEADLINE = "2027-03-31"
BASELINE_HEADER = ["# path", "check", "count", "deadline", "reason"]
TOOLCHAIN_HEADER = ["# package", "version", "expected_version_string"]
FAMILY_REASONS = {
    "analyzer": "analyzer-review; ADR 0041",
    "bugprone": "bugprone-review; ADR 0041",
    "performance": "performance-review; ADR 0041",
    "security": "security-review; ADR 0041",
    "other": "other-review; ADR 0041",
}
DIAGNOSTIC = re.compile(
    r"^(?P<path>[^:\n]+):(?P<line>\d+):(?P<column>\d+): "
    r"(?P<severity>warning|error): (?P<message>.*?) "
    r"\[(?P<check>[^\]]+)\]$")
DATE = re.compile(r"\d{4}-\d{2}-\d{2}")
VERSION = re.compile(r"(?:LLVM )?version (\d+\.\d+\.\d+)")


def check_name(raw: str) -> str:
    return raw.split(",")[0].strip()


def family_reason(check: str) -> str:
    """Map a check name to its review reason (design D4)."""
    if check.startswith("clang-analyzer-security") or check.startswith("cert-"):
        return FAMILY_REASONS["security"]
    for prefix, family in (("clang-analyzer-", "analyzer"), ("bugprone-", "bugprone"),
                           ("performance-", "performance")):
        if check.startswith(prefix):
            return FAMILY_REASONS[family]
    return FAMILY_REASONS["other"]


def load_toolchain(text: str) -> tuple[dict[str, tuple[str, str]], list[str]]:
    """Parse `package<TAB>version<TAB>expected_version_string` rows."""
    packages: dict[str, tuple[str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.split("\t") == TOOLCHAIN_HEADER
            continue
        if raw != raw.rstrip():
            errors.append(f"toolchain:{number}: trailing whitespace")
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"toolchain:{number}: expected 3 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        package, version, expected = (cell.strip() for cell in cells)
        if not package or not version or not expected:
            errors.append(f"toolchain:{number}: package, version and "
                          "expected_version_string are required")
            continue
        if package in packages:
            errors.append(f"toolchain:{number}: duplicate package {package}")
            continue
        packages[package] = (version, expected)
    if not header_seen:
        errors.append("toolchain: missing the package/version/expected_version_string "
                      "header")
    if "clang-tidy" not in packages and header_seen:
        errors.append("toolchain: no clang-tidy row")
    return packages, errors


def parse_version(output: str) -> str | None:
    match = VERSION.search(output)
    return match.group(1) if match else None


def version_problem(output: str, packages: dict[str, tuple[str, str]]) -> list[str]:
    """Reject an analyzer whose version differs from the recorded pin."""
    version, expected = packages["clang-tidy"]
    actual = parse_version(output)
    wanted = parse_version(expected)
    if wanted is None:
        return [f"tidy: toolchain: expected_version_string '{expected}' names no version"]
    if actual == wanted:
        return []
    reported = next((line.strip() for line in output.splitlines() if parse_version(line)),
                    output.strip()[:120])
    return [
        f"tidy: analyzer version mismatch: clang-tidy reports '{reported}', "
        f"{DEFAULT_TOOLCHAIN} expects '{expected}'",
        f"tidy: install the pinned analyzer: python3 -m venv .venv-tidy && "
        f".venv-tidy/bin/pip install clang-tidy=={version}",
    ]


def load_entries(text: str) -> tuple[dict[tuple[str, str], tuple[int, str, str]], list[str]]:
    """Parse `path<TAB>check<TAB>count<TAB>deadline<TAB>reason` rows."""
    entries: dict[tuple[str, str], tuple[int, str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.split("\t") == BASELINE_HEADER
            continue
        if raw != raw.rstrip():
            errors.append(f"baseline:{number}: trailing whitespace")
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(f"baseline:{number}: expected 5 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        path, check, count_text, deadline_text, reason = cells
        try:
            count = int(count_text)
        except ValueError:
            errors.append(f"baseline:{number}: count '{count_text}' is not an integer")
            continue
        if count <= 0:
            errors.append(f"baseline:{number}: count {count} is not positive")
            continue
        if not DATE.fullmatch(deadline_text):
            errors.append(f"baseline:{number}: deadline '{deadline_text}' is not an ISO date")
            continue
        try:
            _dt.date.fromisoformat(deadline_text)
        except ValueError:
            errors.append(f"baseline:{number}: deadline '{deadline_text}' is not a real date")
            continue
        if not path.strip() or not check.strip():
            errors.append(f"baseline:{number}: path and check are required")
            continue
        if reason not in FAMILY_REASONS.values():
            errors.append(f"baseline:{number}: unknown reason family '{reason}'; expected one "
                          f"of {', '.join(sorted(FAMILY_REASONS.values()))}")
            continue
        if reason != family_reason(check):
            errors.append(f"baseline:{number}: reason '{reason}' does not match the check "
                          f"family of {check} (expected '{family_reason(check)}')")
            continue
        key = (path, check)
        if key in entries:
            errors.append(f"baseline:{number}: duplicate row {path} {check}")
            continue
        entries[key] = (count, deadline_text, reason)
    if not header_seen:
        errors.append("baseline: missing the path/check/count/deadline/reason header")
    return entries, errors


def parse_findings(root: Path, output: str) -> list[tuple[str, int, str]]:
    findings: list[tuple[str, int, str]] = []
    for line in output.splitlines():
        match = DIAGNOSTIC.match(line)
        if match is None:
            continue
        path = os.path.realpath(match.group("path"))
        try:
            relative = Path(path).relative_to(root).as_posix()
        except ValueError:
            relative = match.group("path")
        findings.append((relative, int(match.group("line")), check_name(match.group("check"))))
    return findings


def group_findings(findings: list[tuple[str, int, str]]) -> dict[tuple[str, str], int]:
    """Count distinct `(path, line, check)` sites per `(path, check)` row.

    clang-tidy reports one header finding once per including translation unit;
    counting the diagnostic occurrences would make the debt depend on the number
    of TUs, not on the code.
    """
    grouped: dict[tuple[str, str], int] = {}
    for path, _line, check in set(findings):
        key = (path, check)
        grouped[key] = grouped.get(key, 0) + 1
    return grouped


def compare(accepted: dict[tuple[str, str], tuple[int, str, str]],
            observed: dict[tuple[str, str], int],
            today: _dt.date) -> tuple[list[str], list[str], list[str]]:
    """Implement design D3: growth fails, shortfall fails, a missing row is stale."""
    errors: list[str] = []
    growth: list[tuple[int, str]] = []
    stale: list[tuple[int, str]] = []
    for key, (count, deadline, _reason) in accepted.items():
        actual = observed.get(key, 0)
        if _dt.date.fromisoformat(deadline) < today:
            errors.append(f"tidy: expired row {key[0]} {key[1]} (deadline {deadline})")
        if actual > count:
            message = f"tidy: new finding {key[0]} {key[1]} ({actual} observed, {count} accepted)"
            errors.append(message)
            growth.append((actual - count, message))
        elif actual < count:
            advice = "delete the row" if actual == 0 else "shrink or delete the row"
            message = (f"tidy: stale row {key[0]} {key[1]} ({actual} observed, "
                       f"{count} accepted); {advice}")
            errors.append(message)
            stale.append((count - actual, message))
    for key in sorted(set(observed) - set(accepted)):
        errors.append(f"tidy: new finding {key[0]} {key[1]} "
                      f"({observed[key]} observed, 0 accepted)")
        growth.append((observed[key], errors[-1]))
    growth.sort(reverse=True)
    stale.sort(reverse=True)
    return errors, [message for _n, message in growth[:5]], [message for _n, message in stale[:5]]


def strip_pch_tokens(tokens: list[str]) -> tuple[list[str], bool]:
    """Drop the `-include-pch <file>` pair, keeping the sibling `-include <hxx>`."""
    kept: list[str] = []
    changed = False
    index = 0
    while index < len(tokens):
        if tokens[index] == "-Xclang" and index + 1 < len(tokens) \
                and tokens[index + 1] == "-include-pch":
            step = 4 if index + 2 < len(tokens) and tokens[index + 2] == "-Xclang" else 2
            index += step
            changed = True
            continue
        if tokens[index] == "-include-pch":
            index += 2
            changed = True
            continue
        kept.append(tokens[index])
        index += 1
    return kept, changed


def prepare_database(build_dir: Path, scratch: Path) -> tuple[Path, int]:
    """Return a database directory whose PCH references are parsed from source.

    The analyzer is pinned to a vanilla LLVM build (`cmake/tidy-toolchain.txt`);
    a precompiled header carries the branch of whichever compiler built it, so a
    distro clang PCH is unreadable even at the same version. CMake already keeps
    the PCH source (`cmake_pch.hxx`) next to the binary and passes it with
    `-include`, so dropping `-include-pch` analyzes identical preprocessed input
    without depending on the compiler that built the tree.
    """
    database = build_dir / "compile_commands.json"
    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"tidy: cannot read {database}: {error}") from error
    normalized: list[dict] = []
    changed = 0
    for entry in entries:
        entry = dict(entry)
        if isinstance(entry.get("arguments"), list):
            tokens, changed_here = strip_pch_tokens(entry["arguments"])
            if changed_here:
                entry["arguments"] = tokens
                changed += 1
        elif isinstance(entry.get("command"), str):
            command, changed_here = strip_pch_tokens(shlex.split(entry["command"]))
            if changed_here:
                entry["command"] = shlex.join(command)
                changed += 1
        normalized.append(entry)
    if not changed:
        return build_dir, 0
    scratch.mkdir(parents=True, exist_ok=True)
    (scratch / "compile_commands.json").write_text(json.dumps(normalized), encoding="utf-8")
    return scratch, changed


def select_files(root: Path, database: Path, scope: str) -> list[dict]:
    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"tidy: cannot read {database}: {error}") from error
    prefixes = ("src/",) if scope == "src" else ("src/", "tests/", "tools/")
    selected: list[dict] = []
    seen: set[str] = set()
    for entry in entries:
        name = os.path.realpath(entry.get("file", ""))
        if name in seen:
            continue
        try:
            relative = Path(name).relative_to(root).as_posix()
        except ValueError:
            continue
        if not relative.startswith(prefixes):
            continue
        seen.add(name)
        selected.append(entry)
    return selected


def run_one(entry: dict, database_dir: Path, binary: str) -> tuple[str, str]:
    try:
        result = subprocess.run(
            [binary, "-p", str(database_dir), "--quiet", entry["file"]],
            cwd=entry["directory"], capture_output=True, text=True, timeout=900)
    except (OSError, subprocess.TimeoutExpired) as error:
        return entry["file"], f"error: {error}"
    return entry["file"], result.stdout + result.stderr


class GateError(Exception):
    """A configuration or toolchain failure that stops the gate before analysis."""


def check_analyzer(binary: str, toolchain_path: Path) -> dict[str, tuple[str, str]]:
    try:
        text = toolchain_path.read_text(encoding="utf-8")
    except OSError as error:
        raise GateError(f"tidy: cannot read {toolchain_path}: {error}") from error
    packages, errors = load_toolchain(text)
    if errors:
        raise GateError("\n".join(errors))
    try:
        result = subprocess.run([binary, "--version"], capture_output=True, text=True,
                                timeout=60)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise GateError(f"tidy: cannot run {binary} --version: {error}") from error
    problems = version_problem(result.stdout + result.stderr, packages)
    if problems:
        raise GateError("\n".join(problems))
    return packages


def write_baseline(path: Path, observed: dict[tuple[str, str], int]) -> tuple[int, int]:
    lines = ["\t".join(BASELINE_HEADER)]
    findings = 0
    for (file_path, check), count in sorted(observed.items()):
        lines.append("\t".join((file_path, check, str(count), DEFAULT_DEADLINE,
                                family_reason(check))))
        findings += count
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return len(observed), findings


def run(root: Path, build_dir: Path, baseline_path: Path, toolchain_path: Path,
        scope: str, jobs: int, binary: str, write: bool = False) -> int:
    try:
        check_analyzer(binary, toolchain_path)
    except GateError as error:
        for line in str(error).splitlines():
            print(line)
        return 1

    selected = select_files(root, build_dir / "compile_commands.json", scope)
    if not selected:
        print(f"tidy: no translation units for scope {scope}", file=sys.stderr)
        return 2

    accepted: dict[tuple[str, str], tuple[int, str, str]] = {}
    if not write and baseline_path.is_file():
        accepted, baseline_errors = load_entries(baseline_path.read_text(encoding="utf-8"))
        if baseline_errors:
            for message in baseline_errors:
                print(message)
            return 1

    findings: list[tuple[str, int, str]] = []
    failures: list[str] = []
    with tempfile.TemporaryDirectory(prefix="tidy-db-") as scratch:
        database_dir, normalized = prepare_database(build_dir, Path(scratch))
        if normalized:
            print(f"tidy: parsed {normalized} precompiled header(s) from source "
                  "(the pinned analyzer rejects compiler-built PCHs)")
        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as executor:
            for path, output in executor.map(
                    lambda e: run_one(e, database_dir, binary), selected):
                parsed = parse_findings(root, output)
                findings.extend(parsed)
                if not parsed and any("error:" in line for line in output.splitlines()):
                    failures.append(f"tidy: {path} failed to analyze:\n{output[-2000:]}")
    observed = group_findings(findings)

    if write:
        rows, total = write_baseline(baseline_path, observed)
        print(f"tidy: wrote {rows} row(s) / {total} finding(s) to {baseline_path}")
        return 0

    if failures:
        for message in failures:
            print(message)
        print(f"tidy: {len(failures)} translation unit(s) failed to analyze")
        return 1

    errors, largest_growth, largest_stale = compare(accepted, observed, _dt.date.today())
    if errors:
        for message in errors:
            print(message)
        if largest_growth:
            print("tidy: largest growth rows:")
            for message in largest_growth:
                print(f"  {message}")
        if largest_stale:
            print("tidy: largest stale rows:")
            for message in largest_stale:
                print(f"  {message}")
        print(f"tidy: {len(errors)} violation(s)")
        return 1

    accepted_findings = sum(count for count, _deadline, _reason in accepted.values())
    print(f"tidy: {len(selected)} translation unit(s), {sum(observed.values())} finding(s), "
          f"{len(accepted)} accepted row(s), {accepted_findings} accepted finding(s)")
    return 0


# --- self-test -------------------------------------------------------------

def self_test() -> int:
    def fail(message: str) -> int:
        print(f"self-test FAILED: {message}")
        return 1

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)

        # Toolchain grammar (task 2.1).
        toolchain_text = ("# package\tversion\texpected_version_string\n"
                          "clang-tidy\t19.1.0.1\tLLVM version 19.1.0\n")
        packages, errors = load_toolchain(toolchain_text)
        if errors or packages != {"clang-tidy": ("19.1.0.1", "LLVM version 19.1.0")}:
            return fail(f"valid toolchain produced {errors} / {packages}")
        _packages, errors = load_toolchain(toolchain_text.replace("19.1.0.1\t", "19.1.0.1\tx\t"))
        if not any("expected 3 tab-separated fields" in error for error in errors):
            return fail(f"unknown field count accepted: {errors}")
        _packages, errors = load_toolchain("# package\tversion\texpected_version_string\n")
        if not any("no clang-tidy row" in error for error in errors):
            return fail(f"missing pin row accepted: {errors}")
        _packages, errors = load_toolchain("# package\tversion\nclang-tidy\t19\t19\n")
        if not any("header" in error for error in errors):
            return fail(f"short header accepted: {errors}")

        # Version parsing and comparison (task 3.3).
        pinned = ("LLVM (http://llvm.org/):\n  LLVM version 19.1.0\n  Optimized build.\n")
        newer = ("Ubuntu LLVM version 21.1.8\n  Optimized build.\n")
        if parse_version(pinned) != "19.1.0" or parse_version(newer) != "21.1.8":
            return fail("version parsing")
        if version_problem(pinned, packages):
            return fail(f"pinned analyzer rejected: {version_problem(pinned, packages)}")
        problems = version_problem(newer, packages)
        if not problems or "21.1.8" not in problems[0] or "19.1.0" not in problems[0]:
            return fail(f"mismatch not reported with both versions: {problems}")
        if not any("pip install clang-tidy==19.1.0.1" in problem for problem in problems):
            return fail(f"mismatch names no install command: {problems}")

        # Baseline grammar (task 3.1).
        good = ("# path\tcheck\tcount\tdeadline\treason\n"
                "include/nexigen/core/a.hpp\tbugprone-use-after-move\t3\t2027-01-31\t"
                "bugprone-review; ADR 0041\n")
        entries, errors = load_entries(good)
        if errors or entries != {("include/nexigen/core/a.hpp", "bugprone-use-after-move"):
                                  (3, "2027-01-31", "bugprone-review; ADR 0041")}:
            return fail(f"valid baseline produced {errors} / {entries}")
        rejected = {
            "non-positive count": good.replace("\t3\t", "\t0\t"),
            "not an integer": good.replace("\t3\t", "\tx\t"),
            "duplicate row": good + good.splitlines()[1] + "\n",
            "unknown reason family": good.replace("bugprone-review; ADR 0041",
                                                  "accepted at the release-bar introduction"),
            "malformed deadline": good.replace("2027-01-31", "2027-1-31"),
            "trailing whitespace": good.replace("ADR 0041\n", "ADR 0041 \n"),
            "wrong reason family": good.replace("bugprone-use-after-move", "performance-enum-size"),
        }
        for label, text in rejected.items():
            _entries, errors = load_entries(text)
            if not errors:
                return fail(f"{label} accepted")
        if not any("duplicate row" in error
                   for error in load_entries(rejected["duplicate row"])[1]):
            return fail("duplicate row not named")

        # Grouping and matching (task 3.2).
        accepted = {("a.hpp", "bugprone-use-after-move"): (3, "2027-01-31", "x")}
        same = {("a.hpp", "bugprone-use-after-move"): 3}
        errors, _growth, _stale = compare(accepted, same, _dt.date(2026, 12, 14))
        if any("expired" in error for error in errors):
            return fail("unexpired row reported expired")
        grouped = group_findings([("a.hpp", 1, "bugprone-use-after-move"),
                                  ("a.hpp", 1, "bugprone-use-after-move"),
                                  ("a.hpp", 2, "bugprone-use-after-move")])
        if grouped != {("a.hpp", "bugprone-use-after-move"): 2}:
            return fail(f"line sites not deduplicated: {grouped}")
        growth = {("a.hpp", "bugprone-use-after-move"): 4}
        errors, _growth, _stale = compare(accepted, growth, _dt.date(2026, 12, 14))
        if not any("new finding a.hpp bugprone-use-after-move (4 observed, 3 accepted)"
                   in error for error in errors):
            return fail(f"growth not reported with both counts: {errors}")
        shortfall = {("a.hpp", "bugprone-use-after-move"): 2}
        errors, _growth, _stale = compare(accepted, shortfall, _dt.date(2026, 12, 14))
        if not any("stale row a.hpp bugprone-use-after-move (2 observed, 3 accepted)"
                   in error for error in errors):
            return fail(f"shortfall not reported as stale: {errors}")
        errors, _growth, _stale = compare(accepted, {}, _dt.date(2026, 12, 14))
        if not any("stale row a.hpp bugprone-use-after-move (0 observed, 3 accepted); "
                   "delete the row" in error for error in errors):
            return fail(f"absent row not reported as stale: {errors}")
        expired = {("a.hpp", "bugprone-use-after-move"): (3, "2026-01-01", "x")}
        errors, _growth, _stale = compare(expired, same, _dt.date(2026, 12, 14))
        if not any("expired row a.hpp bugprone-use-after-move (deadline 2026-01-01)"
                   in error for error in errors):
            return fail(f"expired row not reported: {errors}")

        # Diagnostics parsing and counted write (tasks 3.4/4.1 ranges).
        sample = (f"{root}/include/nexigen/core/a.hpp:42:5: error: moved value "
                  "[bugprone-use-after-move,-warnings-as-errors]\n")
        if parse_findings(root, sample) != [("include/nexigen/core/a.hpp", 42,
                                             "bugprone-use-after-move")]:
            return fail(f"diagnostic parsing produced {parse_findings(root, sample)}")
        if family_reason("clang-analyzer-security.insecureAPI.strcpy") != \
                FAMILY_REASONS["security"]:
            return fail("security family must win over the clang-analyzer prefix")
        if family_reason("performance-enum-size") != FAMILY_REASONS["performance"]:
            return fail("performance family")
        if family_reason("cert-err33-c") != FAMILY_REASONS["security"]:
            return fail("cert family")
        if family_reason("portability-avoid-pragma-once") != FAMILY_REASONS["other"]:
            return fail("other family")
        baseline_file = root / "written.tsv"
        rows, total = write_baseline(baseline_file, {("b.hpp", "bugprone-use-after-move"): 2,
                                                     ("a.hpp", "performance-enum-size"): 1})
        written = baseline_file.read_text(encoding="utf-8")
        if (rows, total) != (2, 3) or "2\t2027-03-31\tbugprone-review; ADR 0041" not in written:
            return fail(f"write mode wrote {rows} rows / {total} findings:\n{written}")
        if written.splitlines()[1] != ("a.hpp\tperformance-enum-size\t1\t2027-03-31\t"
                                       "performance-review; ADR 0041"):
            return fail(f"write mode not sorted by (path, check):\n{written}")

        # PCH normalization (design addendum: the pinned analyzer rejects
        # compiler-built PCHs).
        tokens = shlex.split("clang++ -std=c++23 -Xclang -include-pch -Xclang /b/p.pch "
                             "-Xclang -include -Xclang /b/cmake_pch.hxx -c a.cpp")
        kept, changed = strip_pch_tokens(tokens)
        if not changed or "-include-pch" in kept or "/b/p.pch" in kept:
            return fail(f"pch tokens not removed: {kept}")
        if kept[-2:] != ["-c", "a.cpp"] or "/b/cmake_pch.hxx" not in kept:
            return fail(f"pch strip damaged the command: {kept}")
        plain = ["clang++", "-std=c++23", "-c", "a.cpp"]
        kept, changed = strip_pch_tokens(plain)
        if changed or kept != plain:
            return fail("command without a PCH changed")
        database_dir = root / "db"
        database_dir.mkdir()
        (database_dir / "compile_commands.json").write_text(json.dumps([
            {"directory": str(root), "file": str(root / "a.cpp"),
             "command": "clang++ -Xclang -include-pch -Xclang /x.pch -c a.cpp"}]),
            encoding="utf-8")
        analysis_dir, normalized = prepare_database(database_dir, root / "scratch")
        if normalized != 1 or analysis_dir == database_dir:
            return fail("PCH database not normalized")
        rewritten = json.loads((analysis_dir / "compile_commands.json").read_text())
        if "-include-pch" in rewritten[0]["command"]:
            return fail(f"normalized database still names a PCH: {rewritten[0]['command']}")
        plain_dir = root / "plain-db"
        plain_dir.mkdir()
        (plain_dir / "compile_commands.json").write_text(json.dumps([
            {"directory": str(root), "file": str(root / "a.cpp"),
             "command": "clang++ -c a.cpp"}]), encoding="utf-8")
        analysis_dir, normalized = prepare_database(plain_dir, root / "scratch2")
        if normalized or analysis_dir != plain_dir:
            return fail("a PCH-free database was rewritten")

    print("tidy self-test: toolchain, version, grammar, matching, families, PCH and "
          "write checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--build-dir", default=None)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--toolchain", default=DEFAULT_TOOLCHAIN)
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--scope", choices=("src", "all"), default="src")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--write-baseline", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if not args.build_dir:
        parser.error("--build-dir is required")
    root = Path(args.root).resolve()

    def resolve(path_text: str) -> Path:
        path = Path(path_text)
        return path if path.is_absolute() else root / path

    return run(root, Path(args.build_dir).resolve(), resolve(args.baseline),
               resolve(args.toolchain), args.scope, args.jobs, args.clang_tidy,
               args.write_baseline)


if __name__ == "__main__":
    sys.exit(main())
