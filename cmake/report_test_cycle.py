#!/usr/bin/env python3
"""Report-only wall-time budget comparison for test cycles.

The budget manifest (`quality/test-cycle-budget.tsv`) records ceilings for the
eight canonical test-matrix cells and the two canonical coverage tiers. This
helper is deliberately report-only: an overrun is printed as a warning and
the process still exits 0. It is never wired into a failing gate, release bar,
matrix exit status or `scripts/run-quality-gates.sh`.

Budget grammar
--------------
* the first non-empty line is exactly
  ``# scope<TAB>budget_s<TAB>target_date<TAB>adr``;
* every later non-empty row has exactly four tab-separated fields with no
  surrounding whitespace;
* ``scope`` is one of the eight matrix cells (``debug-nocom`` .. ``asan-com``)
  or one of the coverage tiers (``coverage``, ``coverage-com``); every scope
  appears exactly once;
* ``budget_s`` is a positive integer;
* ``target_date`` is ``-`` or an ISO ``YYYY-MM-DD`` date;
* ``adr`` is ``-`` or an existing file under ``docs/adr/``.

Exit codes
----------
  0  report printed (including any ``OVER`` warnings or missing observations)
  1  internal self-test failure
  2  malformed budget or bad command-line usage

Usage
-----
  report_test_cycle.py [--root DIR] [--budget PATH]
                       [--matrix-summary PATH] [--coverage-log PATH]
                       [--coverage-com-log PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import io
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HEADER = "# scope\tbudget_s\ttarget_date\tadr"
MATRIX_SCOPES = (
    "debug-nocom",
    "debug-com",
    "release-nocom",
    "release-com",
    "tsan-nocom",
    "tsan-com",
    "asan-nocom",
    "asan-com",
)
COVERAGE_SCOPES = ("coverage", "coverage-com")
ALL_SCOPES = MATRIX_SCOPES + COVERAGE_SCOPES
POSITIVE_INT = re.compile(r"[1-9][0-9]*")
ISO_DATE = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}")
ADR_NAME = re.compile(r"[0-9]{4}-[a-z0-9][a-z0-9-]*\.md")
DEFAULT_BUDGET = "quality/test-cycle-budget.tsv"
DEFAULT_MATRIX = "build-matrix/test-matrix-summary.tsv"
DEFAULT_COVERAGE_LOG = "build-coverage/validate-coverage.log"
DEFAULT_COVERAGE_COM_LOG = "build-coverage-com/validate-coverage-com.log"
TOTAL_TIME_PATTERN = re.compile(
    r"Total Test time \(real\)\s*=\s*([0-9]+(?:\.[0-9]+)?)\s*sec")


class BudgetError(ValueError):
    """Malformed budget manifest or usage."""


def _valid_date(text: str) -> bool:
    if text == "-":
        return True
    if not ISO_DATE.fullmatch(text):
        return False
    try:
        _dt.date.fromisoformat(text)
    except ValueError:
        return False
    return True


def parse_budget(path: Path, root: Path) -> dict[str, dict[str, object]]:
    """Parse and strictly validate the budget manifest."""
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise BudgetError(f"{path}: cannot read budget manifest: {error.strerror}") from error
    lines = text.splitlines()
    header_index = next((i for i, line in enumerate(lines) if line != ""), None)
    if header_index is None:
        raise BudgetError(f"{path}: empty budget manifest")
    if lines[header_index] != HEADER:
        raise BudgetError(f"{path}:{header_index + 1}: header must be exactly {HEADER!r}")
    rows: dict[str, dict[str, object]] = {}
    for offset, line in enumerate(lines[header_index + 1:], start=header_index + 2):
        if line == "":
            continue
        if line.startswith("#"):
            raise BudgetError(f"{path}:{offset}: unexpected comment line")
        fields = line.split("\t")
        if len(fields) != 4:
            raise BudgetError(
                f"{path}:{offset}: expected 4 tab-separated fields, got {len(fields)}")
        if any(field != field.strip() for field in fields):
            raise BudgetError(f"{path}:{offset}: fields must not have surrounding whitespace")
        scope, budget_text, target_date, adr = fields
        if scope not in ALL_SCOPES:
            raise BudgetError(f"{path}:{offset}: unknown scope {scope!r}")
        if scope in rows:
            raise BudgetError(f"{path}:{offset}: duplicate scope {scope!r}")
        if not POSITIVE_INT.fullmatch(budget_text) or int(budget_text) <= 0:
            raise BudgetError(
                f"{path}:{offset}: budget_s must be a positive integer, got {budget_text!r}")
        if not _valid_date(target_date):
            raise BudgetError(
                f"{path}:{offset}: target_date must be '-' or ISO YYYY-MM-DD, got {target_date!r}")
        if adr != "-":
            if not ADR_NAME.fullmatch(adr):
                raise BudgetError(f"{path}:{offset}: invalid ADR file name {adr!r}")
            adr_path = root / "docs" / "adr" / adr
            if not adr_path.is_file():
                raise BudgetError(f"{path}:{offset}: ADR does not exist: docs/adr/{adr}")
        rows[scope] = {
            "budget_s": int(budget_text),
            "target_date": target_date,
            "adr": adr,
            "line": offset,
        }
    missing = [scope for scope in ALL_SCOPES if scope not in rows]
    if missing:
        raise BudgetError(f"{path}: missing budget rows for scopes: {', '.join(missing)}")
    return rows


def parse_matrix_summary(path: Path) -> dict[str, float]:
    """Read `config`/`wall_s` rows from the matrix summary if present."""
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return {}
    header: list[str] | None = None
    rows: dict[str, float] = {}
    for line in lines:
        if line.strip() == "":
            continue
        if line.startswith("#"):
            if header is None:
                header = [field.strip() for field in line.lstrip("#").strip().split("\t")]
            continue
        if header is None:
            continue
        fields = line.split("\t")
        if "config" not in header or "wall_s" not in header:
            continue
        config_index = header.index("config")
        wall_index = header.index("wall_s")
        if max(config_index, wall_index) >= len(fields):
            continue
        scope = fields[config_index].strip()
        if scope not in MATRIX_SCOPES:
            continue
        try:
            value = float(fields[wall_index].strip())
        except ValueError:
            continue
        if value >= 0.0:
            rows[scope] = value
    return rows


def parse_coverage_log(path: Path) -> float | None:
    """Read the last `Total Test time (real) = N sec` from a coverage log."""
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    matches = TOTAL_TIME_PATTERN.findall(text)
    if not matches:
        return None
    return float(matches[-1])


def collect_observations(args: argparse.Namespace, root: Path) -> dict[str, float | None]:
    def resolve(value: str | None, default: str) -> Path:
        if value is None:
            return root / default
        return Path(value)

    matrix = parse_matrix_summary(resolve(args.matrix_summary, DEFAULT_MATRIX))
    observations: dict[str, float | None] = {}
    for scope in MATRIX_SCOPES:
        observations[scope] = matrix.get(scope)
    observations["coverage"] = parse_coverage_log(
        resolve(args.coverage_log, DEFAULT_COVERAGE_LOG))
    observations["coverage-com"] = parse_coverage_log(
        resolve(args.coverage_com_log, DEFAULT_COVERAGE_COM_LOG))
    return observations


def run_report(args: argparse.Namespace, output: io.TextIOBase) -> int:
    root = Path(args.root)
    budget_path = Path(args.budget) if args.budget is not None else root / DEFAULT_BUDGET
    try:
        budgets = parse_budget(budget_path, root)
    except BudgetError as error:
        print(f"report_test_cycle: malformed budget: {error}", file=sys.stderr)
        return 2
    observations = collect_observations(args, root)
    print("scope\tmeasured_s\tbudget_s\tstatus", file=output)
    overruns: list[str] = []
    for scope in ALL_SCOPES:
        budget = int(budgets[scope]["budget_s"])
        measured = observations.get(scope)
        if measured is None:
            print(f"{scope}\tunknown\t{budget}\tSKIP", file=output)
            continue
        if measured > budget:
            status = "OVER"
            overruns.append(scope)
        else:
            status = "within"
        print(f"{scope}\t{measured:.2f}\t{budget}\t{status}", file=output)
    for scope in overruns:
        budget = int(budgets[scope]["budget_s"])
        measured = observations[scope]
        assert measured is not None
        print(
            f"WARNING: report-only wall-time budget exceeded for {scope}: "
            f"measured {measured:.2f}s > budget {budget}s "
            f"(report-only; exit status remains 0)",
            file=output,
        )
    return 0


def _write_valid_budget(path: Path, overrides: dict[str, str] | None = None) -> None:
    lines = [HEADER]
    for index, scope in enumerate(ALL_SCOPES):
        budget = "100" if index < 8 else "200"
        if overrides and scope in overrides:
            budget = overrides[scope]
        lines.append(f"{scope}\t{budget}\t-\t0068-test-cycle-performance.md")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def _write_observations(root: Path, matrix_rows: list[str],
                        coverage: str | None, coverage_com: str | None) -> None:
    summary = root / "build-matrix" / "test-matrix-summary.tsv"
    summary.parent.mkdir(parents=True, exist_ok=True)
    summary.write_text(
        "# config\tcom\tbuild_type\tconfigure\tbuild\tctest\ttests_total\t"
        "tests_passed\ttests_failed\ttests_skipped\twall_s\tresult\n"
        + "\n".join(matrix_rows) + "\n",
        encoding="utf-8",
    )
    if coverage is not None:
        log = root / "build-coverage" / "validate-coverage.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(f"Total Test time (real) = {coverage} sec\n", encoding="utf-8")
    if coverage_com is not None:
        log = root / "build-coverage-com" / "validate-coverage.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(f"Total Test time (real) = {coverage_com} sec\n", encoding="utf-8")


def _run_cli(arguments: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(Path(__file__).resolve()), *arguments],
        capture_output=True,
        text=True,
        timeout=30,
    )


def self_test() -> int:
    checks = 0
    failures = 0

    def check(condition: bool, label: str) -> None:
        nonlocal checks, failures
        checks += 1
        if not condition:
            failures += 1
            print(f"SELF-TEST FAIL: {label}", file=sys.stderr)

    with tempfile.TemporaryDirectory(prefix="nexigen-test-cycle-") as temporary:
        root = Path(temporary)
        (root / "docs" / "adr").mkdir(parents=True)
        (root / "docs" / "adr" / "0068-test-cycle-performance.md").write_text(
            "# ADR 0068\n", encoding="utf-8")
        budget_path = root / "quality" / "test-cycle-budget.tsv"
        budget_path.parent.mkdir(parents=True)
        _write_valid_budget(budget_path)

        parsed = parse_budget(budget_path, root)
        check(set(parsed) == set(ALL_SCOPES), "valid budget parses all known scopes")
        check(all(int(parsed[scope]["budget_s"]) > 0 for scope in ALL_SCOPES),
              "valid budget keeps positive budgets")

        matrix_rows = [
            "debug-nocom\tOFF\tDebug\tPASS\tPASS\tPASS\t1\t1\t0\t0\t10\tPASS",
            "debug-com\tON\tDebug\tPASS\tPASS\tPASS\t1\t1\t0\t0\t150\tPASS",
            "release-nocom\tOFF\tRelease\tPASS\tPASS\tPASS\t1\t1\t0\t0\t20\tPASS",
            "release-com\tON\tRelease\tPASS\tPASS\tPASS\t1\t1\t0\t0\t30\tPASS",
            "tsan-nocom\tOFF\tRelWithDebInfo\tPASS\tPASS\tPASS\t1\t1\t0\t0\t40\tPASS",
            "tsan-com\tON\tRelWithDebInfo\tPASS\tPASS\tPASS\t1\t1\t0\t0\t50\tPASS",
            "asan-nocom\tOFF\tDebug\tPASS\tPASS\tPASS\t1\t1\t0\t0\t60\tPASS",
            "asan-com\tON\tDebug\tPASS\tPASS\tPASS\t1\t1\t0\t0\t70\tPASS",
        ]
        _write_observations(root, matrix_rows, "250.00", None)

        report = _run_cli(["--root", str(root)])
        check(report.returncode == 0, "overrun report exits 0")
        check("scope\tmeasured_s\tbudget_s\tstatus" in report.stdout,
              "report prints the table header")
        check("debug-nocom\t10.00\t100\twithin" in report.stdout,
              "within row is reported")
        check("debug-com\t150.00\t100\tOVER" in report.stdout,
              "overrun row is reported with measured and budget")
        check("WARNING: report-only wall-time budget exceeded for debug-com" in report.stdout,
              "overrun warns report-only")
        check("coverage\t250.00\t200\tOVER" in report.stdout,
              "coverage tier overrun is reported")
        check("coverage-com\tunknown\t200\tSKIP" in report.stdout,
              "missing coverage observation prints unknown and SKIP")

        missing_files = _run_cli([
            "--root", str(root),
            "--matrix-summary", str(root / "absent.tsv"),
            "--coverage-log", str(root / "absent.log"),
            "--coverage-com-log", str(root / "absent2.log"),
        ])
        check(missing_files.returncode == 0, "missing observation files keep exit 0")
        check(missing_files.stdout.count("\tSKIP") == 10,
              "missing observations all print SKIP")

        empty_root = root / "empty"
        empty_root.mkdir()
        (empty_root / "quality").mkdir()
        (empty_root / "docs" / "adr").mkdir(parents=True)
        (empty_root / "docs" / "adr" / "0068-test-cycle-performance.md").write_text(
            "# ADR 0068\n", encoding="utf-8")
        (empty_root / "quality" / "test-cycle-budget.tsv").write_text(
            budget_path.read_text(encoding="utf-8"), encoding="utf-8")
        empty_report = _run_cli(["--root", str(empty_root)])
        check(empty_report.returncode == 0, "no build artifacts keep exit 0")
        check("unknown\t" in empty_report.stdout and "SKIP" in empty_report.stdout,
              "no build artifacts print unknown/SKIP")

        bad_cases: list[tuple[str, str]] = [
            ("bad header", "# scope\tbudget_s\ttarget_date\tnote\n"),
            ("unknown scope", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t", "mystery-cell\t", 1)),
            ("duplicate scope", budget_path.read_text(encoding="utf-8") + (
                "debug-nocom\t101\t-\t0068-test-cycle-performance.md\n")),
            ("zero budget", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t", "debug-nocom\t0\t", 1)),
            ("negative budget", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t", "debug-nocom\t-1\t", 1)),
            ("non-numeric budget", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t", "debug-nocom\tten\t", 1)),
            ("bad date", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t-\t", "debug-nocom\t100\t2026-13-40\t", 1)),
            ("missing ADR", budget_path.read_text(encoding="utf-8").replace(
                "0068-test-cycle-performance.md", "9999-absent.md", 1)),
            ("missing field", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t-\t0068-test-cycle-performance.md",
                "debug-nocom\t100\t-", 1)),
            ("whitespace around field", budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t", "debug-nocom\t 100\t", 1)),
            ("missing scope", "\n".join(
                line for line in budget_path.read_text(encoding="utf-8").splitlines()
                if not line.startswith("release-com\t")) + "\n"),
        ]
        for label, content in bad_cases:
            invalid_path = root / "quality" / "invalid.tsv"
            invalid_path.write_text(content, encoding="utf-8")
            try:
                parse_budget(invalid_path, root)
                check(False, f"malformed budget rejected: {label}")
            except BudgetError:
                check(True, f"malformed budget rejected: {label}")
        invalid_path = root / "quality" / "invalid.tsv"
        invalid_path.write_text(
            budget_path.read_text(encoding="utf-8").replace(
                "debug-nocom\t100\t", "debug-nocom\t0\t", 1),
            encoding="utf-8")
        malformed = _run_cli(["--root", str(root), "--budget", str(invalid_path)])
        check(malformed.returncode == 2, "malformed budget exits 2")
        check("malformed budget" in malformed.stderr, "malformed budget names the error")

        missing_budget = _run_cli([
            "--root", str(root), "--budget", str(root / "absent-budget.tsv")])
        check(missing_budget.returncode == 2, "missing budget file exits 2")

        usage = _run_cli(["--definitely-not-an-option"])
        check(usage.returncode == 2, "bad usage exits 2")

    if failures:
        print(f"report_test_cycle self-test: {failures}/{checks} checks failed",
              file=sys.stderr)
        return 1
    print(f"report_test_cycle self-test: ok ({checks} checks)")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Report-only wall-time budget comparison for test cycles.")
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--budget", default=None,
                        help=f"budget manifest (default: <root>/{DEFAULT_BUDGET})")
    parser.add_argument("--matrix-summary", default=None,
                        help=f"matrix summary (default: <root>/{DEFAULT_MATRIX})")
    parser.add_argument("--coverage-log", default=None,
                        help=f"coverage log (default: <root>/{DEFAULT_COVERAGE_LOG})")
    parser.add_argument("--coverage-com-log", default=None,
                        help=f"coverage-com log (default: <root>/{DEFAULT_COVERAGE_COM_LOG})")
    parser.add_argument("--self-test", action="store_true",
                        help="run the compiler-free self-test on temporary fixtures")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.self_test:
        return self_test()
    return run_report(args, sys.stdout)


if __name__ == "__main__":
    sys.exit(main())
