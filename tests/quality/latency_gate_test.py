#!/usr/bin/env python3
"""Scenario tests for cmake/check_latency.py (spec quality/latency)."""

from __future__ import annotations

import contextlib
import datetime as _dt
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_latency", REPO_ROOT / "cmake" / "check_latency.py")
latency = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(latency)

TODAY = _dt.datetime(2026, 12, 13, 12, 0, tzinfo=_dt.timezone.utc)


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.path = self.root / "latency.tsv"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def artifact(self, samples: int = 10_000, repeats: int = 5,
                 timestamp: _dt.datetime | None = None) -> str:
        stamp = (timestamp or TODAY).isoformat().replace("+00:00", "Z")
        lines = ["\t".join(latency.HEADER)]
        for index, scenario in enumerate(latency.SCENARIOS):
            lines.append(
                f"{scenario}\tlatency-1\t{samples}\t100\t110\t120\t130\t{repeats}\t"
                f"runner\t{index}\t{stamp}")
        return "\n".join(lines) + "\n"

    def write(self, text: str) -> None:
        self.path.write_text(text, encoding="utf-8")

    def run_gate(self, report: bool = False) -> tuple[int, str, str]:
        out = io.StringIO()
        err = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = latency.run(self.root, self.path, TODAY, report)
        return code, out.getvalue(), err.getvalue()

    def test_complete_artifact_passes(self) -> None:
        self.write(self.artifact())
        code, output, _error = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_missing_scenario_fails(self) -> None:
        text = "\n".join(self.artifact().splitlines()[:-1]) + "\n"
        self.write(text)
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("waitset_try_wait_drain has no row", output)

    def test_stale_timestamp_fails(self) -> None:
        self.write(self.artifact(timestamp=TODAY - _dt.timedelta(days=8)))
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick last_run", output)
        self.assertIn("older than seven days", output)

    def test_short_sample_count_fails(self) -> None:
        self.write(self.artifact(samples=9_999))
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick samples 9999", output)

    def test_short_repeat_count_fails(self) -> None:
        self.write(self.artifact(repeats=4))
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick repeats 4", output)

    def test_negative_value_fails(self) -> None:
        self.write(self.artifact().replace("\t100\t", "\t-5\t", 1))
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("negative", output)

    def test_bad_header_fails(self) -> None:
        self.write("scenario\tmethod\n" + self.artifact())
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("header differs", output)

    def test_method_mismatch_warns_but_passes(self) -> None:
        self.write(self.artifact().replace("\tlatency-1\t", "\tlatency-2\t", 1))
        code, output, error = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("method differs", error)

    def test_report_prints_p999_per_scenario(self) -> None:
        self.write(self.artifact())
        code, output, _error = self.run_gate(report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("latency report", output)
        for scenario in latency.SCENARIOS:
            self.assertIn(scenario, output)
        self.assertIn("p99.9 120 ns", output)


if __name__ == "__main__":
    unittest.main()
