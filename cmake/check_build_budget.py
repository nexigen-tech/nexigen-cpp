#!/usr/bin/env python3
"""Enforce the build budget: fan-in, surface, JSON reach and closure concentration.

`quality/foundational-headers.txt` exempts at most eight ubiquitous headers,
each with a reason. Every other public header under `include/nexigen/` must be
included by at most 150 maintained files.

`public_headers` counts the installed public headers: every header under
`include/nexigen/` that is not under a `detail/` directory. A count above the
recorded ceiling fails, and a count below it fails too until the ceiling is
lowered in the same change, so the installed surface is shrink-only.

The header-to-`.cpp` ratio is public non-`detail/`, non-shim headers divided by
`src/` + `tools/` translation units. A forwarding shim is compatibility surface,
not maintained API, so it does not count. The ratio is a **reference** metric:
it keeps the shrink-only ceiling but has no dated target, because reuse work
raises it while improving the tree and an empty `.cpp` lowers it without
changing the code.

Two causal metrics carry the dated targets (ADR 0030):

* `json_reach_share` is the percentage of public non-`detail/`, non-shim
  headers whose transitive project-include closure reaches the full
  `nlohmann/json.hpp` parser. Reaching only `nlohmann/json_fwd.hpp` does not
  count: the forward declaration is cheap.
* `header_closure_over_50` counts the public headers whose transitive
  project-include closure contains more than 50 headers.

A third metric carries the out-of-line JSON program (ADR 0032):

* `json_direct_carriers` counts the public non-`detail/`, non-shim headers that
  include `nlohmann/json.hpp` directly. It drops one per converted header, so a
  conversion wave is visible before the closure share steps.

Every enforced row is shrink-only: above the ceiling fails now, below it fails
until the ceiling is lowered in the same change, and a row with a target date
fails after that date while missing its target. `incremental_p95_ms` is
report-only: `measure_build_budget.py` writes it and the gate does not enforce
it.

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

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

import header_graph  # noqa: E402  (shared project-include graph)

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
# A closure above 50 project headers is the wide tail: the median public header
# reaches about 6, and the concentration that costs compile time starts here
# (ADR 0030).
CLOSURE_THRESHOLD = 50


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


def public_headers(graph: dict[str, list[tuple[str, str]]]) -> list[str]:
    """Installed public headers (under `nexigen/`), excluding `detail/`."""
    return [header for header in graph
            if header.startswith("nexigen/") and "/detail/" not in f"/{header}"]


def api_headers(root: Path, graph: dict[str, list[tuple[str, str]]]) -> list[str]:
    """Public non-`detail/`, non-shim headers, relative to `include/`."""
    return [header for header in public_headers(graph)
            if not _is_shim(root / "include" / header)]


def public_header_count(graph: dict[str, list[tuple[str, str]]]) -> int:
    return len(public_headers(graph))


def ratio(root: Path, graph: dict[str, list[tuple[str, str]]]) -> tuple[float, int, int]:
    headers = api_headers(root, graph)
    cpp = sum(1 for directory in ("src", "tools")
              for _ in (root / directory).rglob("*.cpp"))
    return (len(headers) / cpp if cpp else 0.0), len(headers), cpp


def json_reach_share(root: Path, graph: dict[str, list[tuple[str, str]]]) -> tuple[
        float, int, int]:
    """Share of public headers whose closure reaches `nlohmann/json.hpp`."""
    base = root / "include"
    carriers = {header for header in graph
                if header_graph.json_parser_includes(base, header)}
    headers = api_headers(root, graph)
    reaching = sum(1 for header in headers
                   if header in carriers or header_graph.closure(graph, header) & carriers)
    share = round(100.0 * reaching / len(headers), 1) if headers else 0.0
    return share, reaching, len(headers)


def json_direct_carriers(root: Path, graph: dict[str, list[tuple[str, str]]]) -> tuple[
        int, int]:
    """Count public headers that include `nlohmann/json.hpp` directly."""
    base = root / "include"
    headers = api_headers(root, graph)
    carriers = sum(1 for header in headers
                   if header_graph.json_parser_includes(base, header))
    return carriers, len(headers)


def closure_over(root: Path, graph: dict[str, list[tuple[str, str]]],
                 threshold: int) -> tuple[int, int]:
    """Count of public headers whose closure exceeds `threshold`."""
    headers = api_headers(root, graph)
    wide = sum(1 for header in headers
               if len(header_graph.closure(graph, header)) > threshold)
    return wide, len(headers)


def _number(value: float) -> str:
    return f"{value:g}"


def enforce_shrink_only(metric: str, value: float,
                        entry: tuple[float, float, str] | None, today: _dt.date,
                        label: str, value_text: str, errors: list[str],
                        tolerance: float) -> None:
    """Apply the ceiling, shrink-only and dated-target rules to one row."""
    if entry is None:
        errors.append(f"budget: no {metric} row")
        return
    ceiling, target, date_text = entry
    if value > ceiling + 1e-9:
        errors.append(f"budget: {label} {value_text} exceeds the recorded ceiling "
                      f"{_number(ceiling)}")
    elif value < ceiling - tolerance:
        errors.append(f"budget: {label} {value_text} is below the recorded ceiling "
                      f"{_number(ceiling)}; lower the ceiling in the same change")
    if date_text != "-" and _dt.date.fromisoformat(date_text) < today and \
            value > target + 1e-9:
        errors.append(f"budget: {label} {value_text} missed the {_number(target)} target "
                      f"dated {date_text}")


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

    graph = header_graph.load_graph(root / "include")
    public_count = public_header_count(graph)
    enforce_shrink_only("public_headers", float(public_count), budget.get("public_headers"),
                        today, "public header count", str(public_count), errors, 1e-9)

    value, headers, cpp = ratio(root, graph)
    enforce_shrink_only("header_ratio", value, budget.get("header_ratio"), today,
                        "header ratio", f"{value:.3f}", errors, 1e-3)

    share, reaching, surface = json_reach_share(root, graph)
    enforce_shrink_only("json_reach_share", share, budget.get("json_reach_share"), today,
                        "json reach share",
                        f"{share:.1f}% ({reaching} of {surface} public headers)",
                        errors, 1e-9)

    direct, direct_surface = json_direct_carriers(root, graph)
    enforce_shrink_only("json_direct_carriers", float(direct),
                        budget.get("json_direct_carriers"), today,
                        "json direct carriers",
                        f"{direct} of {direct_surface} public headers", errors, 1e-9)

    wide, _surface = closure_over(root, graph, CLOSURE_THRESHOLD)
    enforce_shrink_only("header_closure_over_50", float(wide),
                        budget.get("header_closure_over_50"), today,
                        f"headers with a closure over {CLOSURE_THRESHOLD}", str(wide),
                        errors, 1e-9)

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
    print(f"budget: fan-in <= {FAN_IN_CEILING}, {public_count} public header(s), "
          f"header ratio {value:.3f} ({headers} headers / {cpp} cpp), "
          f"json reach {share:.1f}% ({reaching} of {surface} headers), "
          f"json direct {direct} of {direct_surface} headers, "
          f"{wide} closure(s) over {CLOSURE_THRESHOLD}, "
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

        def write_budget(public: str, ratio: str) -> None:
            budget.write_text(BUDGET_COMMENT +
                              f"\npublic_headers\t{public}\n"
                              f"header_ratio\t{ratio}\n"
                              "json_reach_share\t0.0\t-\t-\n"
                              "json_direct_carriers\t0\t-\t-\n"
                              "header_closure_over_50\t0\t-\t-\n",
                              encoding="utf-8")

        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        write_budget("1\t-\t-", "0.001\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: fan-in above the ceiling passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\ninclude/nexigen/a.hpp\treason\n",
                                encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a header ratio above the ceiling passed")
            return 1
        (root / "include/nexigen/b.hpp").write_text("#pragma once\n", encoding="utf-8")
        write_budget("1\t-\t-", "1.0\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a public header above the ceiling passed")
            return 1
        (root / "include/nexigen/b.hpp").unlink()
        write_budget("1\t-\t-", "0.001\t-\t-")
        (root / "include/nexigen/a.hpp").unlink()
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a missing foundational header passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        write_budget("0\t-\t-", "0.001\t-\t-")
        if run(root, foundational, budget, today) != 0:
            print("self-test FAILED: a clean budget was rejected")
            return 1
        write_budget("1\t-\t-", "0.001\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale public-header ceiling passed")
            return 1
        write_budget("0\t-\t-", "0.1\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale ratio ceiling passed")
            return 1

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "include/nexigen/detail").mkdir(parents=True)
        (root / "src").mkdir()
        (root / "src/main.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
        (root / "include/nexigen/plain.hpp").write_text("#pragma once\n", encoding="utf-8")
        (root / "include/nexigen/carrier.hpp").write_text(
            "#pragma once\n#include <nlohmann/json.hpp>\n", encoding="utf-8")
        wide = ["#pragma once"]
        for index in range(51):
            (root / "include/nexigen/detail" / f"h{index}.hpp").write_text(
                "#pragma once\n", encoding="utf-8")
            wide.append(f"#include <nexigen/detail/h{index}.hpp>")
        (root / "include/nexigen/wide.hpp").write_text("\n".join(wide) + "\n",
                                                       encoding="utf-8")
        foundational = root / "foundational.txt"
        budget = root / "budget.tsv"
        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")

        def write_metrics(share: str, closure: str, ratio: str = "3.0\t-\t-",
                          direct: str = "1\t-\t-") -> None:
            budget.write_text(BUDGET_COMMENT +
                              "\npublic_headers\t3\t-\t-\n"
                              f"header_ratio\t{ratio}\n"
                              f"json_reach_share\t{share}\n"
                              f"json_direct_carriers\t{direct}\n"
                              f"header_closure_over_50\t{closure}\n",
                              encoding="utf-8")

        write_metrics("33.3\t40.0\t2027-06-30", "1\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 0:
            print("self-test FAILED: a measured share and closure count were rejected")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30", "1\t12\t2027-06-30",
                      direct="0\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a direct-carrier rise above the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30", "1\t12\t2027-06-30",
                      direct="2\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale direct-carrier ceiling passed")
            return 1
        write_metrics("30.0\t40.0\t2027-06-30", "1\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a json share above the ceiling passed")
            return 1
        write_metrics("40.0\t40.0\t2027-06-30", "1\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a json share below the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30", "0\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a closure count above the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30", "2\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a closure count below the ceiling passed")
            return 1
        write_metrics("33.3\t10.0\t2026-01-01", "1\t12\t2027-06-30")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a missed dated target passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30", "1\t12\t2027-06-30",
                      ratio="2.0\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a reference row above its ceiling passed")
            return 1
        print("budget self-test: fan-in, exempt header, missing header, public count, "
              "reference row, json share, direct carriers, closure count, monotonicity "
              "and dated targets checked")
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
