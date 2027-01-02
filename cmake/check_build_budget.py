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

Every row carries an optional `adr` cell naming an existing decision record
under `docs/adr/` that mentions the metric. The gate compares the current file
with the committed baseline (`HEAD` by default, or `--baseline PATH` /
`--git-ref REF`) and rejects a ceiling or target increase, or a target-date
removal or extension, without a valid row ADR (ADR 0049). A value increase for
an enforced metric must also name the new value in that ADR. A legacy
four-column baseline is accepted as `adr="-"`, and an absent baseline is
treated as empty.

Usage:
  check_build_budget.py [--root DIR] [--foundational PATH] [--budget PATH]
                        [--baseline PATH] [--git-ref REF]
                        [--today YYYY-MM-DD] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import subprocess
import sys
import tempfile
from pathlib import Path

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

import header_graph  # noqa: E402  (shared project-include graph)

DEFAULT_FOUNDATIONAL = "quality/foundational-headers.txt"
DEFAULT_BUDGET = "quality/build-budget.tsv"
DEFAULT_GIT_REF = "HEAD"
ADR_DIR = "docs/adr"
FAN_IN_CEILING = 150
FOUNDATIONAL_CAP = 8
ROOT_CMAKE_LINE_CEILING = 400
INCLUDE = re.compile(r'#\s*include\s*[<"]([^>"]+)[>"]')
SOURCE_SUFFIXES = (".hpp", ".cpp", ".h", ".cc")
SCAN_DIRS = ("include", "src", "tests", "tools")
HEADER_COMMENT = "# header\treason"
BUDGET_COMMENT = "# metric\tvalue\ttarget\ttarget_date\tadr"
LEGACY_BUDGET_COMMENT = "# metric\tvalue\ttarget\ttarget_date"
ADR_PATTERN = re.compile(r"[0-9]{4}-[a-z0-9][a-z0-9-]*\.md")
ENFORCED_METRICS = (
    "public_headers",
    "header_ratio",
    "json_reach_share",
    "json_direct_carriers",
    "header_closure_over_50",
)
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


def parse_budget(text: str, root: Path, *,
                 legacy: bool = False) -> tuple[
        dict[str, tuple[float, float, str, str]], list[str]]:
    entries: dict[str, tuple[float, float, str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                stripped = raw.strip()
                if stripped == BUDGET_COMMENT or (
                        legacy and stripped == LEGACY_BUDGET_COMMENT):
                    header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) == 5:
            metric, value_text, target_text, date_text, adr = (
                cell.strip() for cell in cells)
        elif legacy and len(cells) == 4:
            metric, value_text, target_text, date_text = (
                cell.strip() for cell in cells)
            adr = "-"
        else:
            errors.append(f"budget:{number}: expected 5 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        try:
            value = float(value_text)
        except ValueError:
            if value_text == "-":
                value = float("nan")
            else:
                errors.append(f"budget:{number}: value '{value_text}' is not a number")
                continue
        try:
            target = float(target_text)
        except ValueError:
            if target_text == "-":
                target = float("nan")
            else:
                errors.append(f"budget:{number}: target '{target_text}' is not a number")
                continue
        if date_text != "-":
            try:
                _dt.date.fromisoformat(date_text)
            except ValueError:
                errors.append(f"budget:{number}: target_date '{date_text}' is not an ISO date")
                continue
        if adr != "-":
            if not ADR_PATTERN.fullmatch(adr):
                errors.append(
                    f"budget:{number}: adr '{adr}' is not a docs/adr file name")
                continue
            adr_path = root / ADR_DIR / adr
            if not adr_path.is_file():
                errors.append(
                    f"budget:{number}: adr file is missing: {ADR_DIR}/{adr}")
                continue
            if metric not in adr_path.read_text(encoding="utf-8"):
                errors.append(
                    f"budget:{number}: {ADR_DIR}/{adr} does not mention metric "
                    f"'{metric}'")
                continue
        entries[metric] = (value, target, date_text, adr)
    if not header_seen:
        errors.append("budget: missing the metric/value/target/target_date/adr header")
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
                        entry: tuple[float, float, str, str] | None, today: _dt.date,
                        label: str, value_text: str, errors: list[str],
                        tolerance: float) -> None:
    """Apply the ceiling, shrink-only and dated-target rules to one row."""
    if entry is None:
        errors.append(f"budget: no {metric} row")
        return
    ceiling, target, date_text, _adr = entry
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


def _tolerance(metric: str) -> float:
    return 1e-3 if metric == "header_ratio" else 1e-9


def _mentions_value(text: str, value: float) -> bool:
    """Whether `text` contains `_number(value)` as a number-bounded token."""
    token = re.escape(_number(value))
    return re.search(rf"(?<![\d.]){token}(?!\d|\.\d)", text) is not None


def _value_increase_errors(root: Path, metric: str, old_value: float,
                           new_value: float, adr: str) -> list[str]:
    """Require an ADR naming the metric and the new value for a value raise."""
    old_text = _number(old_value)
    new_text = _number(new_value)
    if adr == "-":
        return [
            f"budget: {metric}: value relaxed from {old_text} to {new_text} "
            "without an ADR"]
    prefix = (f"budget: {metric}: value relaxed from {old_text} to {new_text}; "
              f"ADR {adr}")
    if not ADR_PATTERN.fullmatch(adr):
        return [f"{prefix} is not a docs/adr file name"]
    adr_path = root / ADR_DIR / adr
    if not adr_path.is_file():
        return [f"{prefix} does not exist"]
    text = adr_path.read_text(encoding="utf-8")
    if metric not in text:
        return [f"{prefix} does not mention metric '{metric}'"]
    if not _mentions_value(text, new_value):
        return [f"{prefix} does not name the new value {new_text}"]
    return []


def compare_baseline(current: dict[str, tuple[float, float, str, str]],
                     baseline: dict[str, tuple[float, float, str, str]],
                     root: Path) -> list[str]:
    """Reject relaxations relative to the committed baseline without a row ADR."""
    errors: list[str] = []
    for metric in ENFORCED_METRICS:
        old = baseline.get(metric)
        new = current.get(metric)
        if old is None or new is None:
            continue
        old_value, old_target, old_date, _old_adr = old
        new_value, new_target, new_date, new_adr = new
        tolerance = _tolerance(metric)
        if new_value > old_value + tolerance:
            errors.extend(_value_increase_errors(
                root, metric, old_value, new_value, new_adr))
        if new_adr != "-":
            continue
        if new_target > old_target + tolerance:
            errors.append(
                f"budget: {metric}: target relaxed from {_number(old_target)} to "
                f"{_number(new_target)} without an ADR")
        if old_date != "-" and (new_date == "-" or new_date > old_date):
            new_desc = "- (removed)" if new_date == "-" else new_date
            errors.append(
                f"budget: {metric}: target_date relaxed from {old_date} to "
                f"{new_desc} without an ADR")
    return errors


def load_baseline(root: Path, baseline_path: str | None, git_ref: str,
                  budget_path: Path) -> dict[str, tuple[float, float, str, str]]:
    """Load the baseline rows; an absent or malformed baseline is empty."""
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError:
            return {}
    else:
        try:
            relative = budget_path.relative_to(root)
        except ValueError:
            relative = Path(DEFAULT_BUDGET)
        result = subprocess.run(
            ["git", "-C", str(root), "show", f"{git_ref}:{relative.as_posix()}"],
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            return {}
        text = result.stdout
    rows, errors = parse_budget(text, root, legacy=True)
    return {} if errors else rows


def run(root: Path, foundational_path: Path, budget_path: Path, today: _dt.date,
        baseline_path: str | None = None, git_ref: str = DEFAULT_GIT_REF) -> int:
    foundational, errors = parse_foundational(foundational_path.read_text(encoding="utf-8")) \
        if foundational_path.is_file() else ({}, [])
    errors = list(errors)
    budget, budget_errors = parse_budget(budget_path.read_text(encoding="utf-8"), root) \
        if budget_path.is_file() else ({}, [])
    errors.extend(budget_errors)
    if not budget_errors and budget_path.is_file():
        baseline = load_baseline(root, baseline_path, git_ref, budget_path)
        errors.extend(compare_baseline(budget, baseline, root))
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
                        today, "public_headers", str(public_count), errors, 1e-9)

    value, headers, cpp = ratio(root, graph)
    ratio_text = f"{value:.4f}".rstrip("0").rstrip(".")
    enforce_shrink_only("header_ratio", value, budget.get("header_ratio"), today,
                        "header ratio",
                        f"{ratio_text} ({headers} headers / {cpp} cpp)",
                        errors, 1e-3)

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
          f"header ratio {ratio_text} ({headers} headers / {cpp} cpp), "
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
                              "json_reach_share\t0.0\t-\t-\t-\n"
                              "json_direct_carriers\t0\t-\t-\t-\n"
                              "header_closure_over_50\t0\t-\t-\t-\n",
                              encoding="utf-8")

        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        write_budget("1\t-\t-\t-", "0.001\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: fan-in above the ceiling passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\ninclude/nexigen/a.hpp\treason\n",
                                encoding="utf-8")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a header ratio above the ceiling passed")
            return 1
        (root / "include/nexigen/b.hpp").write_text("#pragma once\n", encoding="utf-8")
        write_budget("1\t-\t-\t-", "1.0\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a public header above the ceiling passed")
            return 1
        (root / "include/nexigen/b.hpp").unlink()
        write_budget("1\t-\t-\t-", "0.001\t-\t-\t-")
        (root / "include/nexigen/a.hpp").unlink()
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a missing foundational header passed")
            return 1
        foundational.write_text(HEADER_COMMENT + "\n", encoding="utf-8")
        write_budget("0\t-\t-\t-", "0.001\t-\t-\t-")
        if run(root, foundational, budget, today) != 0:
            print("self-test FAILED: a clean budget was rejected")
            return 1
        write_budget("1\t-\t-\t-", "0.001\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale public-header ceiling passed")
            return 1
        write_budget("0\t-\t-\t-", "0.1\t-\t-\t-")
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

        def write_metrics(share: str, closure: str,
                          ratio: str = "3.0\t-\t-\t-",
                          direct: str = "1\t-\t-\t-") -> None:
            budget.write_text(BUDGET_COMMENT +
                              "\npublic_headers\t3\t-\t-\t-\n"
                              f"header_ratio\t{ratio}\n"
                              f"json_reach_share\t{share}\n"
                              f"json_direct_carriers\t{direct}\n"
                              f"header_closure_over_50\t{closure}\n",
                              encoding="utf-8")

        write_metrics("33.3\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 0:
            print("self-test FAILED: a measured share and closure count were rejected")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-",
                      direct="0\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a direct-carrier rise above the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-",
                      direct="2\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a stale direct-carrier ceiling passed")
            return 1
        write_metrics("30.0\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a json share above the ceiling passed")
            return 1
        write_metrics("40.0\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a json share below the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30\t-", "0\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a closure count above the ceiling passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30\t-", "2\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a closure count below the ceiling passed")
            return 1
        write_metrics("33.3\t10.0\t2026-01-01\t-", "1\t12\t2027-06-30\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a missed dated target passed")
            return 1
        write_metrics("33.3\t40.0\t2027-06-30\t-", "1\t12\t2027-06-30\t-",
                      ratio="2.0\t-\t-\t-")
        if run(root, foundational, budget, today) != 1:
            print("self-test FAILED: a reference row above its ceiling passed")
            return 1

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / ADR_DIR).mkdir(parents=True)
        (root / ADR_DIR / "0049-budget.md").write_text(
            "# ADR 0049\n\nRaises public_headers to 568 with a recorded decision.\n",
            encoding="utf-8")
        (root / ADR_DIR / "0049-metric-only.md").write_text(
            "# ADR 0049\n\nRaises public_headers without naming the new value.\n",
            encoding="utf-8")
        (root / ADR_DIR / "0049-other.md").write_text(
            "# ADR 0049\n\nUnrelated decision text.\n", encoding="utf-8")
        base_rows = {
            "public_headers": "567\t-\t-\t-",
            "header_ratio": "1.485\t-\t-\t-",
            "json_reach_share": "9.3\t10.9\t-\t-",
            "json_direct_carriers": "16\t16\t-\t-",
            "header_closure_over_50": "6\t6\t2027-03-31\t-",
            "incremental_p95_ms": "1523.9\t-\t-\t-",
        }

        def budget_text(overrides: dict[str, str] | None = None,
                        header: str = BUDGET_COMMENT) -> str:
            rows = dict(base_rows)
            if overrides:
                rows.update(overrides)
            return header + "\n" + "".join(
                f"{metric}\t{row}\n" for metric, row in rows.items())

        clean, errors = parse_budget(budget_text(), root)
        if errors or len(clean) != 6:
            print(f"self-test FAILED: clean five-column budget rejected: {errors}")
            return 1
        legacy = LEGACY_BUDGET_COMMENT + "\n" + "".join(
            f"{metric}\t{row.rsplit(chr(9), 1)[0]}\n"
            for metric, row in base_rows.items())
        legacy_rows, legacy_errors = parse_budget(legacy, root, legacy=True)
        if legacy_errors or legacy_rows.get("public_headers", ("", "", "", ""))[3] != "-":
            print(f"self-test FAILED: legacy four-column baseline rejected: "
                  f"{legacy_errors}")
            return 1
        _bad_rows, bad_errors = parse_budget(legacy, root)
        if not bad_errors:
            print("self-test FAILED: four-column current budget accepted")
            return 1
        _bad_header, header_errors = parse_budget(
            budget_text(header=LEGACY_BUDGET_COMMENT), root)
        if not any("missing the metric" in error for error in header_errors):
            print(f"self-test FAILED: malformed header accepted: {header_errors}")
            return 1
        _bad_fields, field_errors = parse_budget(
            budget_text({"public_headers": "567\t-"}), root)
        if not any("expected 5 tab-separated fields" in error
                   for error in field_errors):
            print(f"self-test FAILED: malformed field count accepted: {field_errors}")
            return 1

        missing_adr, missing_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t0099-missing.md"}), root)
        if not any("adr file is missing" in error for error in missing_errors):
            print(f"self-test FAILED: missing ADR accepted: {missing_errors}")
            return 1
        _other, other_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t0049-other.md"}), root)
        if not any("does not mention metric 'public_headers'" in error
                   for error in other_errors):
            print(f"self-test FAILED: non-mentioning ADR accepted: {other_errors}")
            return 1
        _invalid, invalid_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\tbad.md"}), root)
        if not any("is not a docs/adr file name" in error
                   for error in invalid_errors):
            print(f"self-test FAILED: invalid ADR name accepted: {invalid_errors}")
            return 1

        baseline_rows, baseline_errors = parse_budget(legacy, root, legacy=True)
        if baseline_errors:
            print(f"self-test FAILED: baseline fixture rejected: {baseline_errors}")
            return 1
        if compare_baseline(clean, baseline_rows, root):
            print("self-test FAILED: unchanged budget rejected against baseline")
            return 1

        raised, raised_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t-"}), root)
        if raised_errors:
            print(f"self-test FAILED: raised fixture rejected by parser: {raised_errors}")
            return 1
        relax = compare_baseline(raised, baseline_rows, root)
        if not any("public_headers" in error and "567" in error and "568" in error
                   and "without an ADR" in error for error in relax):
            print(f"self-test FAILED: silent ceiling increase accepted: {relax}")
            return 1

        decided, decided_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t0049-budget.md"}), root)
        if decided_errors:
            print(f"self-test FAILED: valid ADR row rejected: {decided_errors}")
            return 1
        if compare_baseline(decided, baseline_rows, root):
            print("self-test FAILED: ADR-backed ceiling increase rejected")
            return 1

        metric_only, metric_only_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t0049-metric-only.md"}), root)
        if metric_only_errors:
            print(f"self-test FAILED: metric-only ADR row rejected by parser: "
                  f"{metric_only_errors}")
            return 1
        metric_only_relax = compare_baseline(metric_only, baseline_rows, root)
        if not any("public_headers" in error and "567" in error and "568" in error
                   and "0049-metric-only.md" in error and "new value 568" in error
                   for error in metric_only_relax):
            print(f"self-test FAILED: metric-only ADR accepted for a value raise: "
                  f"{metric_only_relax}")
            return 1
        (root / ADR_DIR / "0049-embedded.md").write_text(
            "# ADR 0049\n\nRaises public_headers to 1568 with a recorded decision.\n",
            encoding="utf-8")
        embedded, embedded_errors = parse_budget(
            budget_text({"public_headers": "568\t-\t-\t0049-embedded.md"}), root)
        if embedded_errors:
            print(f"self-test FAILED: embedded-value ADR row rejected by parser: "
                  f"{embedded_errors}")
            return 1
        if not any("public_headers" in error and "0049-embedded.md" in error
                   and "new value 568" in error
                   for error in compare_baseline(embedded, baseline_rows, root)):
            print("self-test FAILED: embedded-number ADR accepted as the new value")
            return 1
        lowered, lowered_errors = parse_budget(
            budget_text({"header_ratio": "1.484\t-\t-\t-"}), root)
        if lowered_errors or compare_baseline(lowered, baseline_rows, root):
            print("self-test FAILED: lowered header_ratio rejected")
            return 1
        raised_ratio, ratio_errors = parse_budget(
            budget_text({"header_ratio": "1.487\t-\t-\t-"}), root)
        if ratio_errors or not compare_baseline(raised_ratio, baseline_rows, root):
            print("self-test FAILED: raised header_ratio accepted")
            return 1

        target_up, target_errors = parse_budget(
            budget_text({"json_reach_share": "9.3\t11.0\t-\t-"}), root)
        if target_errors or not any(
                "target relaxed" in error and "10.9" in error and "11" in error
                for error in compare_baseline(target_up, baseline_rows, root)):
            print("self-test FAILED: silent target increase accepted")
            return 1
        target_down, target_down_errors = parse_budget(
            budget_text({"json_reach_share": "9.3\t10.0\t-\t-"}), root)
        if target_down_errors or compare_baseline(target_down, baseline_rows, root):
            print("self-test FAILED: tightened target rejected")
            return 1
        date_removed, date_removed_errors = parse_budget(
            budget_text({"header_closure_over_50": "6\t6\t-\t-"}), root)
        if date_removed_errors or not any(
                "target_date relaxed" in error and "2027-03-31" in error
                and "removed" in error
                for error in compare_baseline(date_removed, baseline_rows, root)):
            print("self-test FAILED: removed target date accepted")
            return 1
        date_extended, date_ext_errors = parse_budget(
            budget_text({"header_closure_over_50": "6\t6\t2027-04-01\t-"}), root)
        if date_ext_errors or not any(
                "2027-03-31" in error and "2027-04-01" in error
                for error in compare_baseline(date_extended, baseline_rows, root)):
            print("self-test FAILED: extended target date accepted")
            return 1
        date_shortened, date_short_errors = parse_budget(
            budget_text({"header_closure_over_50": "6\t6\t2027-03-30\t-"}), root)
        if date_short_errors or compare_baseline(date_shortened, baseline_rows, root):
            print("self-test FAILED: shortened target date rejected")
            return 1
        report_only, report_errors = parse_budget(
            budget_text({"incremental_p95_ms": "2500.0\t-\t-\t-"}), root)
        if report_errors or compare_baseline(report_only, baseline_rows, root):
            print("self-test FAILED: report-only incremental_p95_ms change rejected")
            return 1

        budget_path = root / DEFAULT_BUDGET
        budget_path.parent.mkdir(parents=True)
        budget_path.write_text(budget_text(), encoding="utf-8")
        baseline_path = root / "baseline.tsv"
        baseline_path.write_text(legacy, encoding="utf-8")
        loaded = load_baseline(root, "baseline.tsv", "HEAD", budget_path)
        if loaded.get("public_headers", ("", "", "", ""))[0] != 567.0:
            print(f"self-test FAILED: explicit baseline did not load: {loaded}")
            return 1
        if load_baseline(root, "missing.tsv", "HEAD", budget_path):
            print("self-test FAILED: absent baseline path was not empty")
            return 1
        if load_baseline(root, None, "HEAD", budget_path):
            print("self-test FAILED: default non-git baseline was not empty")
            return 1

        repo = root / "repo"
        (repo / "quality").mkdir(parents=True)
        git_budget = repo / DEFAULT_BUDGET
        git_budget.write_text(legacy, encoding="utf-8")
        subprocess.run(["git", "-C", str(repo), "init", "-q"],
                       check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["git", "-C", str(repo), "add", DEFAULT_BUDGET],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["git", "-C", str(repo), "-c", "user.email=test@example.com",
                        "-c", "user.name=test", "commit", "-q", "-m", "baseline"],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        git_loaded = load_baseline(repo, None, "HEAD", git_budget)
        if git_loaded.get("header_ratio", ("", "", "", ""))[0] != 1.485:
            print(f"self-test FAILED: git-show baseline did not load: {git_loaded}")
            return 1

        print("budget self-test: fan-in, exempt header, missing header, public count, "
              "reference row, json share, direct carriers, closure count, monotonicity, "
              "dated targets, five/legacy baseline parsing, ADR-backed relaxations, "
              "value-named ADR raises, missing/non-mentioning ADRs, report-only rows "
              "and baseline loading checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--foundational", default=DEFAULT_FOUNDATIONAL)
    parser.add_argument("--budget", default=DEFAULT_BUDGET)
    parser.add_argument(
        "--baseline",
        default=None,
        help="compare against this budget file instead of the git baseline",
    )
    parser.add_argument(
        "--git-ref",
        default=DEFAULT_GIT_REF,
        help=f"revision that holds the accepted budget baseline (default: {DEFAULT_GIT_REF})",
    )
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
    return run(root, foundational, budget, today, args.baseline, args.git_ref)


if __name__ == "__main__":
    sys.exit(main())
