#!/usr/bin/env python3
"""Compiler-free calibration checks for committed measurement samples (ADR 0078).

Verifies that the fixed incremental build-budget sample paths and the
header-cost sample/artifact pair stay aligned with the repository without
invoking a compiler or reading a build tree.
"""

from __future__ import annotations

import datetime as _dt
import importlib.util
import math
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
BUILD_BUDGET_PATH = REPO_ROOT / "cmake" / "measure_build_budget.py"
HEADER_COST_PATH = REPO_ROOT / "cmake" / "measure_header_cost.py"
HEADER_SAMPLE_PATH = REPO_ROOT / "cmake" / "header-cost-sample.txt"
HEADER_COST_TSV = REPO_ROOT / "quality" / "header-cost.tsv"
HEADER_PREFIX = "include/nexigen/"


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


build_budget = _load("measure_build_budget", BUILD_BUDGET_PATH)
header_cost = _load("measure_header_cost", HEADER_COST_PATH)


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
            self.assertFalse((root / "build-release-com").exists())


if __name__ == "__main__":
    unittest.main()
