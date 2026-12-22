#!/usr/bin/env python3
"""Scenario tests for `cmake/check_header_size.py` (spec quality/header-cost)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_header_size.py"
TODAY = "2026-12-22"
BUDGET_HEADER = "# header\tbudget\tdeadline\treason\n"
CLOSURE_HEADER = "# header\tbudget\tnote\n"


class HeaderSizeGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "include" / "nexigen").mkdir(parents=True)
        (self.root / "cmake").mkdir()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write_header(self, rel: str, lines: int) -> None:
        path = self.root / "include" / "nexigen" / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("// line\n" * lines, encoding="utf-8")

    def set_budget(self, rows: list[tuple[str, int, str, str]],
                   ceiling: int | None = None) -> None:
        text = BUDGET_HEADER
        if ceiling is not None:
            text += f"# ceiling\t{ceiling}\n"
        text += "".join(f"{header}\t{budget}\t{deadline}\t{reason}\n"
                        for header, budget, deadline, reason in rows)
        (self.root / "cmake" / "header-size-budget.tsv").write_text(text, encoding="utf-8")

    def set_closure_budget(self, headers: list[str]) -> None:
        text = CLOSURE_HEADER
        text += "".join(f"{header}\t50\tfixture\n" for header in headers)
        (self.root / "cmake" / "header-closure-budget.tsv").write_text(
            text, encoding="utf-8")

    def run_gate(self, *extra: str) -> tuple[int, str]:
        result = subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root),
             "--today", TODAY, *extra],
            capture_output=True, text=True, check=False, timeout=30)
        return result.returncode, result.stdout

    def test_pass_fixture_at_threshold_and_exact_budget(self) -> None:
        self.write_header("ok_at_threshold.hpp", 1000)
        self.write_header("listed.hpp", 1001)
        self.set_budget([("listed.hpp", 1001, "2027-03-31", "fixture debt")], ceiling=1)
        self.set_closure_budget(["listed.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("header-size: ok (1 budget row(s))", output)
        code, report = self.run_gate("--report")
        self.assertEqual(code, 0, report)
        self.assertIn("listed.hpp\t1001\t1001\t2027-03-31", report)

    def test_missing_row_for_oversized_header(self) -> None:
        self.write_header("oversized.hpp", 1001)
        self.set_budget([], ceiling=0)
        self.set_closure_budget([])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#Header over threshold needs a budget row
        self.assertIn("oversized.hpp: 1001 lines exceeds 1000 with no budget row", output)

    def test_growth_above_budget(self) -> None:
        self.write_header("grown.hpp", 1002)
        self.set_budget([("grown.hpp", 1001, "2027-03-31", "fixture debt")], ceiling=1)
        self.set_closure_budget(["grown.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#Header growth above budget fails
        self.assertIn("grown.hpp: 1002 lines exceeds budget 1001", output)

    def test_shrink_below_budget_needs_ceiling_lowering(self) -> None:
        self.write_header("shrunk.hpp", 1001)
        self.set_budget([("shrunk.hpp", 1002, "2027-03-31", "fixture debt")], ceiling=1)
        self.set_closure_budget(["shrunk.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#Shrinking below budget lowers the ceiling
        self.assertIn("shrunk.hpp: 1001 lines is below the recorded ceiling 1002; "
                      "lower the ceiling in the same change", output)

    def test_stale_or_expired_row_fails(self) -> None:
        self.write_header("stale.hpp", 1000)
        self.set_budget([("stale.hpp", 1157, "2027-03-31", "fixture debt")], ceiling=1)
        self.set_closure_budget(["stale.hpp"])
        stale_code, stale_output = self.run_gate()
        self.write_header("expired.hpp", 1001)
        self.set_budget([("expired.hpp", 1001, "2026-01-01", "fixture debt")], ceiling=1)
        self.set_closure_budget(["expired.hpp"])
        expired_code, expired_output = self.run_gate()
        # @scenario quality/header-cost#Stale or expired budget row fails
        self.assertIn("stale budget row for stale.hpp: 1000 lines is at or below 1000",
                      stale_output)
        self.assertIn("expired budget row for expired.hpp: deadline 2026-01-01 has passed",
                      expired_output)
        self.assertEqual(stale_code, 1, stale_output)
        self.assertEqual(expired_code, 1, expired_output)

    def test_row_count_above_ceiling_fails(self) -> None:
        self.write_header("first.hpp", 1001)
        self.write_header("second.hpp", 1001)
        self.set_budget([
            ("first.hpp", 1001, "2027-03-31", "fixture debt"),
            ("second.hpp", 1001, "2027-03-31", "fixture debt"),
        ], ceiling=1)
        self.set_closure_budget(["first.hpp", "second.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#New row above ceiling fails
        self.assertIn("2 row(s) do not match the # ceiling of 1", output)

    def test_missing_closure_budget_row(self) -> None:
        self.write_header("closed.hpp", 1001)
        self.set_budget([("closed.hpp", 1001, "2027-03-31", "fixture debt")], ceiling=1)
        self.set_closure_budget(["other.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#Size-budgeted header has a closure budget row
        self.assertIn("closed.hpp: no row in header-closure-budget.tsv", output)

    def test_malformed_registry_fails_closed(self) -> None:
        self.write_header("bad.hpp", 1001)
        self.set_budget([("bad.hpp", 1001, "not-a-date", "fixture debt")], ceiling=1)
        self.set_closure_budget(["bad.hpp"])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("deadline 'not-a-date' is not YYYY-MM-DD", output)


if __name__ == "__main__":
    unittest.main()
