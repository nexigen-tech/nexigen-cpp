#!/usr/bin/env python3
"""Compiler-free calibration checks for committed measurement samples (ADR 0078/0137).

Verifies that the fixed incremental build-budget sample paths, the
header-cost sample/artifact pair and the tracked release-bar report stay
aligned with the repository without invoking a compiler or reading a build tree.
"""

from __future__ import annotations

import contextlib
import datetime as _dt
import importlib.util
import io
import math
import re
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
BUILD_BUDGET_PATH = REPO_ROOT / "cmake" / "measure_build_budget.py"
HEADER_COST_PATH = REPO_ROOT / "cmake" / "measure_header_cost.py"
RELEASE_BAR_PATH = REPO_ROOT / "cmake" / "release_bar.py"
HEADER_SAMPLE_PATH = REPO_ROOT / "cmake" / "header-cost-sample.txt"
HEADER_COST_TSV = REPO_ROOT / "quality" / "header-cost.tsv"
RELEASE_BAR_TSV = REPO_ROOT / "quality" / "release-bar.tsv"
RELEASE_BAR_HEADER = "# gate\tverdict\tdetail"
HEADER_PREFIX = "include/nexigen/"
_NUMBER = r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"
HEADER_COST_DETAIL_RE = re.compile(
    rf"^(?P<count>\d+) header\(s\): median (?P<median>{_NUMBER}) ms, "
    rf"p95 (?P<p95>{_NUMBER}) ms, worst spread (?P<spread>{_NUMBER})% on "
    rf"(?P<header>\S+)(?: \((?P<elapsed>{_NUMBER})s\))?$")


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


build_budget = _load("measure_build_budget", BUILD_BUDGET_PATH)
header_cost = _load("measure_header_cost", HEADER_COST_PATH)
release_bar = _load("release_bar", RELEASE_BAR_PATH)


def validate_build_samples(root: Path, samples: tuple[str, ...] | list[str]) -> list[str]:
    """Return errors for a fixed incremental sample path list."""
    errors: list[str] = []
    if len(samples) != 5:
        errors.append(f"expected 5 sample paths, got {len(samples)}")
    seen: set[str] = set()
    for relative in samples:
        if not relative or Path(relative).is_absolute():
            errors.append(f"invalid relative sample path: {relative!r}")
            continue
        if relative in seen:
            errors.append(f"duplicate sample path: {relative}")
        seen.add(relative)
        if not (root / relative).is_file():
            errors.append(f"missing sample path: {relative}")
    return errors


def validate_header_cost_pair(root: Path, sample_text: str,
                             artifact_text: str) -> list[str]:
    """Return errors for a header-cost sample/artifact pair."""
    errors: list[str] = []
    headers, sample_errors = header_cost.parse_sample(sample_text)
    errors.extend(sample_errors)
    seen: set[str] = set()
    for header in headers:
        if header in seen:
            errors.append(f"duplicate sampled header: {header}")
        seen.add(header)
        if not (root / HEADER_PREFIX / header).is_file():
            errors.append(f"missing sampled header: {HEADER_PREFIX}{header}")
    lines = artifact_text.splitlines()
    if not lines:
        return errors + ["header-cost artifact is empty"]
    protocol = "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5"
    if lines[0] != protocol:
        errors.append(f"bad protocol line: {lines[0]!r}")
    if len(lines) < 2 or lines[1] != header_cost.HEADER:
        errors.append("bad header-cost TSV header")
        return errors
    rows: list[list[str]] = []
    for number, line in enumerate(lines[2:], start=3):
        if not line or line.startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) != 9:
            errors.append(f"line {number}: expected 9 columns, got {len(cells)}")
            continue
        rows.append(cells)
        try:
            median = float(cells[1])
            p95 = float(cells[2])
            maximum = float(cells[3])
            spread = float(cells[8])
            runs = int(cells[7])
        except ValueError as error:
            errors.append(f"line {number}: malformed numeric field: {error}")
            continue
        if not all(math.isfinite(value) and value >= 0
                   for value in (median, p95, maximum, spread)):
            errors.append(f"line {number}: timings must be finite and non-negative")
        if runs < 1:
            errors.append(f"line {number}: runs must be >= 1")
        try:
            _dt.date.fromisoformat(cells[6])
        except ValueError:
            errors.append(f"line {number}: invalid date {cells[6]!r}")
    artifact_headers = [row[0] for row in rows]
    if artifact_headers != headers:
        errors.append(
            "sample headers differ from artifact data rows: "
            f"sample={headers} artifact={artifact_headers}")
    return errors


def canonical_release_gates(root: Path) -> list[str]:
    """Return canonical release-bar gate names without running a gate."""
    return [name for name, _spec, _skip in release_bar.gates(root, True)]


def validate_release_bar(root: Path, report_text: str,
                         sample_text: str) -> list[str]:
    """Return errors for the tracked release-bar report schema and sample."""
    errors: list[str] = []
    lines = report_text.splitlines()
    if not lines:
        return ["release-bar report is empty"]
    if lines[0] != RELEASE_BAR_HEADER:
        errors.append(f"bad release-bar header: {lines[0]!r}")
    expected = canonical_release_gates(root)
    rows: list[tuple[int, list[str]]] = []
    for number, line in enumerate(lines[1:], start=2):
        cells = line.split("\t")
        if len(cells) != 3:
            errors.append(
                f"release-bar line {number}: expected 3 columns, got {len(cells)}")
            continue
        rows.append((number, cells))
    names = [cells[0] for _number, cells in rows]
    seen: set[str] = set()
    duplicates = False
    missing = False
    unexpected = False
    for number, cells in rows:
        name, verdict, _detail = cells
        if name in seen:
            duplicates = True
            errors.append(f"release-bar line {number}: duplicate gate {name}")
        seen.add(name)
        if name not in expected:
            unexpected = True
            errors.append(f"release-bar line {number}: unexpected gate {name}")
        if verdict not in ("PASS", "SKIP"):
            errors.append(
                f"release-bar line {number}: gate {name} verdict {verdict!r} "
                "must be PASS or SKIP")
    for gate in expected:
        if gate not in seen:
            missing = True
            errors.append(f"release-bar: missing gate {gate}")
    if not (duplicates or missing or unexpected) and names != expected:
        errors.append(
            "release-bar: gate order differs from release_bar.py::gates() order: "
            f"expected {expected}, got {names}")
    headers, sample_errors = header_cost.parse_sample(sample_text)
    for error in sample_errors:
        errors.append(f"header-cost sample: {error}")
    header_rows = [(number, cells) for number, cells in rows
                   if cells[0] == "header-cost"]
    if not header_rows:
        errors.append("release-bar: missing header-cost row")
        return errors
    if len(header_rows) > 1:
        errors.append(
            f"release-bar: expected one header-cost row, got {len(header_rows)}")
    number, cells = header_rows[0]
    _name, verdict, detail = cells
    if verdict != "PASS":
        errors.append(
            f"release-bar line {number}: header-cost verdict {verdict!r} must be PASS")
    count_match = re.match(r"^(\d+) header\(s\):", detail)
    if count_match is None:
        errors.append(
            f"release-bar line {number}: malformed header-cost detail {detail!r}")
        return errors
    count = int(count_match.group(1))
    if count != len(headers):
        errors.append(
            f"release-bar line {number}: header-cost sample count {count} != "
            f"expected {len(headers)}")
    match = HEADER_COST_DETAIL_RE.fullmatch(detail)
    if match is None:
        errors.append(
            f"release-bar line {number}: malformed header-cost detail {detail!r}")
        return errors
    for field in ("median", "p95", "spread"):
        try:
            value = float(match.group(field))
        except ValueError:
            errors.append(
                f"release-bar line {number}: non-numeric header-cost {field}")
            continue
        if not math.isfinite(value) or value < 0.0:
            errors.append(
                f"release-bar line {number}: header-cost {field} must be "
                "finite and non-negative")
    return errors


class MeasurementCalibrationTest(unittest.TestCase):
    def test_build_budget_sample_paths_exist(self) -> None:
        # @scenario quality/header-cost#Build-budget sample paths exist
        errors = validate_build_samples(REPO_ROOT, build_budget.SAMPLE)
        self.assertEqual(errors, [])
        self.assertEqual(len(build_budget.SAMPLE), 5)
        self.assertEqual(len(set(build_budget.SAMPLE)), 5)

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "present.cpp").write_text("", encoding="utf-8")
            missing = validate_build_samples(
                root, ("present.cpp", "missing_one.cpp", "missing_two.cpp",
                       "missing_three.cpp", "present.cpp"))
            self.assertTrue(any("duplicate sample path: present.cpp" in error
                                for error in missing), missing)
            self.assertTrue(any("missing sample path: missing_one.cpp" in error
                                for error in missing), missing)

    def test_header_cost_sample_matches_recorded_artifact(self) -> None:
        # @scenario quality/header-cost#Header-cost sample matches the recorded artifact
        sample_text = HEADER_SAMPLE_PATH.read_text(encoding="utf-8")
        artifact_text = HEADER_COST_TSV.read_text(encoding="utf-8")
        errors = validate_header_cost_pair(REPO_ROOT, sample_text, artifact_text)
        self.assertEqual(errors, [])
        headers, sample_errors = header_cost.parse_sample(sample_text)
        self.assertEqual(sample_errors, [])
        self.assertTrue(headers)
        self.assertEqual(len(headers), len(set(headers)))
        for header in headers:
            self.assertTrue((REPO_ROOT / HEADER_PREFIX / header).is_file(), header)
        rows = [line.split("\t") for line in artifact_text.splitlines()[2:]
                if line and not line.startswith("#")]
        self.assertEqual([row[0] for row in rows], headers)
        for row in rows:
            self.assertEqual(len(row), 9)
            self.assertGreaterEqual(int(row[7]), 1)
            for value in (float(row[1]), float(row[2]), float(row[3]), float(row[8])):
                self.assertTrue(math.isfinite(value) and value >= 0.0, row)
        report_text = RELEASE_BAR_TSV.read_text(encoding="utf-8")
        self.assertEqual(validate_release_bar(REPO_ROOT, report_text, sample_text), [])
        self.assertEqual(
            canonical_release_gates(REPO_ROOT),
            ["coverage", "measurement", "flake", "static-depth", "fuzzing",
             "mutation", "latency", "traceability", "safety", "maintainability",
             "header-cost", "supply-chain"])
        report_lines = report_text.splitlines()

        def with_line(gate: str, replacement: str) -> str:
            return "\n".join(
                replacement if line.split("\t", 1)[0] == gate else line
                for line in report_lines) + "\n"

        stale = with_line(
            "header-cost", "header-cost\tPASS\t30 header(s): median 475 ms, p95 4078 ms")
        stale_errors = validate_release_bar(REPO_ROOT, stale, sample_text)
        self.assertTrue(any("30" in error and "48" in error and "expected" in error
                            for error in stale_errors), stale_errors)
        self.assertTrue(any("malformed header-cost detail" in error
                            for error in stale_errors), stale_errors)
        missing = "\n".join(
            line for line in report_lines if not line.startswith("measurement\t")) + "\n"
        self.assertTrue(any("missing gate measurement" in error for error in
                            validate_release_bar(REPO_ROOT, missing, sample_text)))
        extra = "\n".join(report_lines + ["extra\tPASS\t0.0s"]) + "\n"
        self.assertTrue(any("unexpected gate extra" in error for error in
                            validate_release_bar(REPO_ROOT, extra, sample_text)))
        duplicate_lines = list(report_lines)
        duplicate_lines.insert(
            next(i for i, line in enumerate(duplicate_lines)
                 if line.startswith("safety\t")),
            next(line for line in duplicate_lines if line.startswith("safety\t")))
        self.assertTrue(any("duplicate gate safety" in error for error in
                            validate_release_bar(REPO_ROOT,
                                                 "\n".join(duplicate_lines) + "\n",
                                                 sample_text)))
        reordered = list(report_lines)
        first = next(i for i, line in enumerate(reordered)
                     if line.startswith("measurement\t"))
        second = next(i for i, line in enumerate(reordered)
                      if line.startswith("flake\t"))
        reordered[first], reordered[second] = reordered[second], reordered[first]
        self.assertTrue(any("gate order differs" in error for error in
                            validate_release_bar(REPO_ROOT,
                                                 "\n".join(reordered) + "\n",
                                                 sample_text)))
        malformed = with_line("safety", "safety\tPASS")
        self.assertTrue(any("expected 3 columns" in error for error in
                            validate_release_bar(REPO_ROOT, malformed, sample_text)))
        failed = with_line("maintainability", "maintainability\tFAIL\tboom")
        self.assertTrue(any("FAIL" in error for error in
                            validate_release_bar(REPO_ROOT, failed, sample_text)))
        wrong_count = with_line(
            "header-cost",
            "header-cost\tPASS\t47 header(s): median 1 ms, p95 1 ms, "
            "worst spread 1.0% on core/a.hpp")
        self.assertTrue(any("47" in error and "48" in error for error in
                            validate_release_bar(REPO_ROOT, wrong_count, sample_text)))
        bad_detail = with_line("header-cost", "header-cost\tPASS\t48 header(s): bogus")
        self.assertTrue(any("malformed header-cost detail" in error for error in
                            validate_release_bar(REPO_ROOT, bad_detail, sample_text)))
        skipped_cost = with_line(
            "header-cost", "header-cost\tSKIP\tbuild-release-com absent")
        self.assertTrue(any("header-cost verdict 'SKIP' must be PASS" in error
                            for error in validate_release_bar(
                                REPO_ROOT, skipped_cost, sample_text)))
        bad_header = "# gate\tverdict\n" + "\n".join(report_lines[1:]) + "\n"
        self.assertTrue(any("bad release-bar header" in error for error in
                            validate_release_bar(REPO_ROOT, bad_header, sample_text)))

    def test_release_bar_twelve_green_and_one_red_gate(self) -> None:
        names = canonical_release_gates(REPO_ROOT)

        def gate(name: str, passed: bool):
            return (name, lambda _root: (passed, "ok" if passed else "boom"), None)

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            report = root / "release-bar.tsv"
            gates = [gate(name, True) for name in names]
            with mock.patch.object(release_bar, "gates", return_value=gates), \
                    contextlib.redirect_stdout(io.StringIO()):
                code = release_bar.run(root, report, True, False)
            rows = [line.split("\t") for line in
                    report.read_text(encoding="utf-8").splitlines()[1:]]
            # @scenario quality/definition-of-done#All gates green
            self.assertEqual(code, 0)
            self.assertEqual([row[0] for row in rows], names)
            self.assertEqual(len(rows), 12)
            self.assertTrue(all(row[1] == "PASS" for row in rows), rows)
            # @scenario quality/definition-of-done#Safety gate green
            self.assertIn(["safety", "PASS"],
                          [[row[0], row[1]] for row in rows])

            failed = [gate(name, name != "safety") for name in names]
            with mock.patch.object(release_bar, "gates", return_value=failed), \
                    contextlib.redirect_stdout(io.StringIO()) as captured:
                code = release_bar.run(root, report, True, False)
            rows = [line.split("\t") for line in
                    report.read_text(encoding="utf-8").splitlines()[1:]]
            failed_row = next(row for row in rows if row[0] == "safety")
            # @scenario quality/definition-of-done#One gate red
            self.assertEqual(code, 1)
            self.assertEqual(failed_row[1], "FAIL")
            self.assertIn("boom", failed_row[2])
            self.assertIn("release-bar: safety", captured.getvalue())
            # @scenario quality/definition-of-done#Safety gate red
            self.assertNotIn("0 fail", captured.getvalue())
            self.assertIn("safety	FAIL", report.read_text(encoding="utf-8"))

    def test_calibration_check_is_compiler_free(self) -> None:
        # @scenario quality/header-cost#Calibration check stays compiler-free
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "src").mkdir()
            (root / "src" / "one.cpp").write_text("", encoding="utf-8")
            # No build tree, compile_commands.json or compiler is present.
            self.assertFalse((root / "compile_commands.json").exists())
            with mock.patch.object(subprocess, "run",
                                   side_effect=AssertionError("compiler invoked")):
                self.assertEqual(
                    validate_build_samples(root, ("src/one.cpp", "src/missing.cpp",
                                                  "src/missing2.cpp", "src/missing3.cpp",
                                                  "src/missing4.cpp")),
                    ["missing sample path: src/missing.cpp",
                     "missing sample path: src/missing2.cpp",
                     "missing sample path: src/missing3.cpp",
                     "missing sample path: src/missing4.cpp"])

            header = root / HEADER_PREFIX / "core" / "sample.hpp"
            header.parent.mkdir(parents=True)
            header.write_text("#pragma once\n", encoding="utf-8")
            sample = "# header\treason\ncore/sample.hpp\treason\ncore/sample.hpp\tdup\n"
            artifact = (
                "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5\n"
                + header_cost.HEADER + "\n"
                "core/sample.hpp\t1.0\t1.0\t1.0\t/usr/bin/c++\t-std=c++23\t"
                "2026-12-20\t5\t0.0\n")
            with mock.patch.object(subprocess, "run",
                                   side_effect=AssertionError("compiler invoked")):
                errors = validate_header_cost_pair(root, sample, artifact)
            self.assertTrue(any("listed twice" in error for error in errors), errors)
            valid_sample = "# header\treason\ncore/sample.hpp\treason\n"
            empty_artifact = (
                "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5\n"
                + header_cost.HEADER + "\n")
            with mock.patch.object(subprocess, "run",
                                   side_effect=AssertionError("compiler invoked")):
                errors = validate_header_cost_pair(root, valid_sample, empty_artifact)
            self.assertTrue(any("sample headers differ" in error for error in errors), errors)
            report_text = RELEASE_BAR_TSV.read_text(encoding="utf-8")
            real_sample = HEADER_SAMPLE_PATH.read_text(encoding="utf-8")
            with mock.patch.object(subprocess, "run",
                                   side_effect=AssertionError("compiler invoked")):
                self.assertEqual(
                    validate_release_bar(REPO_ROOT, report_text, real_sample), [])
            self.assertFalse((root / "build-release-com").exists())


if __name__ == "__main__":
    unittest.main()
