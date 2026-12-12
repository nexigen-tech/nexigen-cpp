#!/usr/bin/env python3
"""Enforce the build budget: public-header fan-in and the header/cpp ratio.

`quality/foundational-headers.txt` exempts at most eight ubiquitous headers,
each with a reason. Every other public header under `include/nexigen/` must be
included by at most 150 maintained files.

`public_headers` counts the installed public headers: every header under
`include/nexigen/` that is not under a `detail/` directory. A count above the
recorded ceiling fails, and a count below it fails too until the ceiling is
lowered in the same change, so the installed surface is shrink-only.

The header-to-`.cpp` ratio is public non-`detail/`, non-shim headers divided by
`src/` + `tools/` translation units. A forwarding shim is compatibility surface,
not maintained API, so it does not count. `quality/build-budget.tsv` records the current
ceiling and the 1.4 target with its date; a value above the recorded ceiling
fails now, and a value above 1.4 after the target date fails.

Usage:
  check_build_budget.py [--root DIR] [--foundational PATH] [--budget PATH]
                        [--today YYYY-MM-DD] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_FOUNDATIONAL = "quality/foundational-headers.txt"
DEFAULT_BUDGET = "quality/build-budget.tsv"
FAN_IN_CEILING = 150
FOUNDATIONAL_CAP = 8
ROOT_CMAKE_LINE_CEILING = 400
INCLUDE = re.compile(r'#\s*include\s*[<"]([^>"]+)[>"]')
SOURCE_SUFFIXES = (".hpp", ".cpp", ".h", ".cc")
SCAN_DIRS = ("include", "src", "tests", "tools")
HEADER_COMMENT = "# header\treason"
BUDGET_COMMENT = "# metric\tvalue\ttarget\ttarget_date"


def parse_foundational(text: str) -> tuple[dict[str, str], list[str]]:
    entries: dict[str, str] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == HEADER_COMMENT
            continue
        cells = raw.split("\t")
        if len(cells) != 2:
            errors.append(f"budget:{number}: expected 2 tab-separated fields, got {len(cells)}")
            continue
        header, reason = (cell.strip() for cell in cells)
        if not header or not reason:
            errors.append(f"budget:{number}: header and reason are required")
            continue
        entries[header] = reason
    if not header_seen:
        errors.append("budget: missing the '# header<TAB>reason' header")
    if len(entries) > FOUNDATIONAL_CAP:
        errors.append(f"budget: {len(entries)} foundational headers exceed the cap "
                      f"{FOUNDATIONAL_CAP}")
    return entries, errors


def parse_budget(text: str) -> tuple[dict[str, tuple[float, float, str]], list[str]]:
    entries: dict[str, tuple[float, float, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == BUDGET_COMMENT
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"budget:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        metric, value_text, target_text, date_text = (cell.strip() for cell in cells)
        try:
            value = float(value_text)
        except ValueError:
            if value_text == "-":
                entries[metric] = (float("nan"), float("nan"), date_text)
                continue
            errors.append(f"budget:{number}: value '{value_text}' is not a number")
            continue
        try:
            target = float(target_text)
        except ValueError:
            if target_text != "-":
                errors.append(f"budget:{number}: target '{target_text}' is not a number")
                continue
            target = float("nan")
        if date_text != "-":
            try:
                _dt.date.fromisoformat(date_text)
            except ValueError:
                errors.append(f"budget:{number}: target_date '{date_text}' is not an ISO date")
                continue
        entries[metric] = (value, target, date_text)
    if not header_seen:
        errors.append("budget: missing the metric/value/target/target_date header")
    return entries, errors


def fan_in(root: Path) -> tuple[dict[str, int], list[str]]:
    includers: dict[str, set[str]] = {}
    for directory in SCAN_DIRS:
        base = root / directory
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            for match in INCLUDE.finditer(text):
                target = match.group(1)
                if target.startswith("nexigen/"):
                    includers.setdefault("include/" + target, set()).add(path.as_posix())
    public = {path.relative_to(root).as_posix()
              for path in (root / "include/nexigen").rglob("*.hpp")}
    counts = {header: len(files - {header}) for header, files in includers.items()
              if header in public}
    for header in public:
        counts.setdefault(header, 0)
    return counts, []


def _is_shim(path: Path) -> bool:
    try:
        with path.open(encoding="utf-8", errors="ignore") as stream:
            return stream.readline().startswith("// nexigen-shim:")
    except OSError:
        return False


def public_header_count(root: Path) -> int:
    return sum(1 for path in (root / "include/nexigen").rglob("*.hpp")
               if "/detail/" not in path.as_posix())


def ratio(root: Path) -> tuple[float, int, int]:
    headers = [path for path in (root / "include/nexigen").rglob("*.hpp")
               if "/detail/" not in path.as_posix() and not _is_shim(path)]
    cpp = sum(1 for directory in ("src", "tools")
              for _ in (root / directory).rglob("*.cpp"))
    return (len(headers) / cpp if cpp else 0.0), len(headers), cpp


def run(root: Path, foundational_path: Path, budget_path: Path, today: _dt.date) -> int:
    foundational, errors = parse_foundational(foundational_path.read_text(encoding="utf-8")) \
        if foundational_path.is_file() else ({}, [])
    errors = list(errors)
    budget, budget_errors = parse_budget(budget_path.read_text(encoding="utf-8")) \
        if budget_path.is_file() else ({}, [])
    errors.extend(budget_errors)
    for header, reason in foundational.items():
        if not (root / header).is_file():
            errors.append(f"budget: foundational header is missing: {header}")
        if not reason:
            errors.append(f"budget: foundational header has no reason: {header}")

    counts, _ = fan_in(root)
    exempt = set(foundational)
    for header, count in sorted(counts.items(), key=lambda item: (-item[1], item[0])):
        if header in exempt:
            continue
        if count > FAN_IN_CEILING:
            errors.append(f"budget: {header} is included by {count} files "
                          f"(ceiling {FAN_IN_CEILING})")

    public_headers = public_header_count(root)
    public_entry = budget.get("public_headers")
    if public_entry is None:
        errors.append("budget: no public_headers row")
    else:
        ceiling = public_entry[0]
        if not (public_headers <= ceiling + 1e-9):
            errors.append(f"budget: public header count {public_headers} exceeds the "
                          f"recorded ceiling {int(ceiling)}")
        elif public_headers < ceiling - 1e-9:
            errors.append(f"budget: public header count {public_headers} is below the "
                          f"recorded ceiling {int(ceiling)}; lower the ceiling in the "
                          f"same change")

    value, headers, cpp = ratio(root)
    entry = budget.get("header_ratio")
    if entry is None:
        errors.append("budget: no header_ratio row")
    else:
        ceiling, target, date_text = entry
        if not (value <= ceiling + 1e-9):
            errors.append(f"budget: header ratio {value:.3f} exceeds the recorded ceiling "
                          f"{ceiling:.3f}")
        elif value < ceiling - 1e-3:
            errors.append(f"budget: header ratio {value:.3f} is below the recorded ceiling "
                          f"{ceiling:.3f}; lower the ceiling in the same change")
        if date_text != "-" and _dt.date.fromisoformat(date_text) < today and \
                value > target + 1e-9:
            errors.append(f"budget: header ratio {value:.3f} missed the {target:.3f} target "
                          f"dated {date_text}")

    root_cmake = root / "CMakeLists.txt"
    root_lines = (len(root_cmake.read_text(encoding="utf-8").splitlines())
                  if root_cmake.is_file() else 0)
    if root_cmake.is_file() and root_lines > ROOT_CMAKE_LINE_CEILING:
        errors.append(f"budget: root CMakeLists.txt is {root_lines} lines "
                      f"(ceiling {ROOT_CMAKE_LINE_CEILING})")

    if errors:
        for message in errors:
            print(message)
        print(f"budget: {len(errors)} violation(s)")
        return 1
    print(f"budget: fan-in <= {FAN_IN_CEILING}, {public_headers} public header(s), "
          f"header ratio {value:.3f} ({headers} headers / {cpp} cpp), "
          f"root CMakeLists.txt {root_lines} lines, "
          f"{len(foundational)} foundational header(s)")
    return 0


def self_test() -> int:
    today = _dt.date(2026, 12, 8)
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "include/nexigen").mkdir(parents=True)
        (root / "src").mkdir()
        (root / "include/nexigen/a.hpp").write_text("#pragma once\n", encoding="utf-8")
        for index in range(151):
            (root / "src" / f"f{index}.cpp").write_text(
                '#include <nexigen/a.hpp>\n', encoding="utf-8")
        foundational = root / "foundational.txt"
        budget = root / "budget.tsv"
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t1\t-\t-\n"
                          "header_ratio\t0.001\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: fan-in above the ceiling passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\ninclude/nexigen/a.hpp\treason\n",
                                encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a high header ratio passed")
            return 1
        (root / "include/nexigen/b.hpp").write_text("#pragma once\n", encoding="utf-8")
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t1\t-\t-\n"
                          "header_ratio\t1.0\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a public header above the ceiling passed")
            return 1
        (root / "include/nexigen/b.hpp").unlink()
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t1\t-\t-\n"
                          "header_ratio\t0.001\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        (root / "include/nexigen/a.hpp").unlink()
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a missing foundational header passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t0\t-\t-\n"
                          "header_ratio\t0.001\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        if run(root, foundational, budget, today) != 0:
            print("self-test FAILED: a clean budget was rejected")
            return 1
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t1\t-\t-\n"
                          "header_ratio\t0.001\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale public-header ceiling passed")
            return 1
        budget.write_text(BUDGET_COMMENT +
                          "\npublic_headers\t0\t-\t-\n"
                          "header_ratio\t0.1\t1.4\t2027-03-31\n",
                          encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale ratio ceiling passed")
            return 1
        print("budget self-test: fan-in, exempt header, missing header, public count, "
              "ratio and stale ceilings checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--foundational", default=DEFAULT_FOUNDATIONAL)
    parser.add_argument("--budget", default=DEFAULT_BUDGET)
    parser.add_argument("--today", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    foundational = Path(args.foundational)
    if not foundational.is_absolute():
        foundational = root / foundational
    budget = Path(args.budget)
    if not budget.is_absolute():
        budget = root / budget
    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, foundational, budget, today)


if __name__ == "__main__":
    sys.exit(main())
