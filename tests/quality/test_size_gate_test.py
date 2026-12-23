#!/usr/bin/env python3
"""Scenario tests for `cmake/check_test_size.py` (spec quality/code-structure)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_test_size.py"
SCENARIO_MAP = REPO_ROOT / "cmake" / "gen_scenario_map.py"
TODAY = "2026-12-23"
DEADLINE = "2027-03-31"
BUDGET_HEADER = "# file\tbudget\tdeadline\treason\n"
FIXTURE_ANNOTATION = "// @" + "scenario quality/code-structure#"


class TestSizeGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "tests").mkdir()
        (self.root / "cmake").mkdir()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write_source(self, rel: str, lines: int) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("// line\n" * lines, encoding="utf-8")

    def set_budget(self, rows: list[tuple[str, int, str, str]],
                   ceiling: int | None = None) -> None:
        text = BUDGET_HEADER
        if ceiling is not None:
            text += f"# ceiling\t{ceiling}\n"
        text += "".join(f"{file}\t{budget}\t{deadline}\t{reason}\n"
                        for file, budget, deadline, reason in rows)
        (self.root / "cmake" / "test-size-budget.tsv").write_text(text, encoding="utf-8")

    def run_gate(self, *extra: str) -> tuple[int, str]:
        result = subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root),
             "--today", TODAY, *extra],
            capture_output=True, text=True, check=False, timeout=30)
        return result.returncode, result.stdout + result.stderr

    def run_map(self, *extra: str) -> tuple[int, str]:
        result = subprocess.run(
            [sys.executable, str(SCENARIO_MAP), "--root", str(self.root), *extra],
            capture_output=True, text=True, check=False, timeout=30)
        return result.returncode, result.stdout + result.stderr

    def test_pass_fixture_at_threshold_and_exact_budget(self) -> None:
        self.write_source("tests/quality/at_threshold_test.cpp", 1500)
        self.write_source("tests/quality/listed_test.hpp", 1501)
        self.set_budget(
            [("tests/quality/listed_test.hpp", 1501, DEADLINE, "fixture debt")],
            ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("test-size: ok (1 budget row(s))", output)
        code, report = self.run_gate("--report")
        self.assertEqual(code, 0, report)
        self.assertIn("tests/quality/listed_test.hpp\t1501\t1501\t2027-03-31", report)

    def test_missing_row_for_oversized_test_source(self) -> None:
        self.write_source("tests/quality/oversized_test.cpp", 1501)
        self.write_source("tools/nexigen-logview/tests/logview_model_test.cpp", 1501)
        self.set_budget([], ceiling=0)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/code-structure#Test file over threshold needs a budget row
        self.assertIn("tests/quality/oversized_test.cpp: 1501 lines exceeds 1500 "
                      "with no budget row", output)
        self.assertIn("tools/nexigen-logview/tests/logview_model_test.cpp: 1501 lines "
                      "exceeds 1500 with no budget row", output)

    def test_growth_above_budget_fails(self) -> None:
        self.write_source("tests/quality/grown_test.cpp", 1501)
        self.set_budget(
            [("tests/quality/grown_test.cpp", 1501, DEADLINE, "fixture debt")],
            ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.write_source("tests/quality/grown_test.cpp", 1502)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/code-structure#Test file growth above budget fails
        self.assertIn("tests/quality/grown_test.cpp: 1502 lines exceeds budget 1501",
                      output)

    def test_shrink_below_budget_needs_ceiling_lowering(self) -> None:
        self.write_source("tests/quality/shrunk_test.cpp", 1501)
        self.set_budget(
            [("tests/quality/shrunk_test.cpp", 1600, DEADLINE, "fixture debt")],
            ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/code-structure#Shrinking below budget lowers the ceiling
        self.assertIn("tests/quality/shrunk_test.cpp: 1501 lines is below the recorded "
                      "ceiling 1600; lower the ceiling in the same change", output)
        self.set_budget(
            [("tests/quality/shrunk_test.cpp", 1501, DEADLINE, "fixture debt")],
            ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_stale_or_expired_row_fails(self) -> None:
        self.write_source("tests/quality/stale_test.cpp", 1500)
        self.set_budget(
            [("tests/quality/stale_test.cpp", 1501, DEADLINE, "fixture debt")],
            ceiling=1)
        stale_code, stale_output = self.run_gate()
        self.write_source("tests/quality/expired_test.cpp", 1501)
        self.set_budget(
            [("tests/quality/expired_test.cpp", 1501, "2026-01-01", "fixture debt")],
            ceiling=1)
        expired_code, expired_output = self.run_gate()
        # @scenario quality/code-structure#Stale or expired budget row fails
        self.assertIn("stale budget row for tests/quality/stale_test.cpp: 1500 lines "
                      "is at or below 1500", stale_output)
        self.assertIn("expired budget row for tests/quality/expired_test.cpp: deadline "
                      "2026-01-01 has passed", expired_output)
        self.assertEqual(stale_code, 1, stale_output)
        self.assertEqual(expired_code, 1, expired_output)

    def test_row_count_above_ceiling_fails(self) -> None:
        self.write_source("tests/quality/first_test.cpp", 1501)
        self.write_source("tests/quality/second_test.cpp", 1501)
        self.set_budget([
            ("tests/quality/first_test.cpp", 1501, DEADLINE, "fixture debt"),
            ("tests/quality/second_test.cpp", 1501, DEADLINE, "fixture debt"),
        ], ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/code-structure#New row above ceiling fails
        self.assertIn("2 row(s) exceed the # ceiling of 1", output)

    def test_split_preserves_registered_tests_and_scenario_bindings(self) -> None:
        spec = self.root / "openspec/specs/quality/code-structure/spec.md"
        spec.parent.mkdir(parents=True)
        spec.write_text(
            "# Spec\n\n"
            "### Requirement: Fixture split\n\n"
            "#### Scenario: Fixture scenario one\n\n"
            "#### Scenario: Fixture scenario two\n",
            encoding="utf-8")
        traceability = self.root / "quality/traceability.tsv"
        traceability.parent.mkdir(parents=True)
        traceability.write_text(
            "# capability\ttests\tnote\n"
            "quality/code-structure\tnexigen_demo_tests\tfixture\n",
            encoding="utf-8")
        (self.root / "quality/traceability-risk.tsv").write_text(
            "# capability\ttier\tfloor\treason\n"
            "quality/code-structure\tlow\t100.00\tfixture\n",
            encoding="utf-8")
        (self.root / "quality/ratchet.tsv").write_text(
            "# fixture ratchet\n"
            "traceability.scenario\t-\t100.00\t100.00\t-\tfixture\n",
            encoding="utf-8")
        cmake = self.root / "tests/CMakeLists.txt"
        original = self.root / "tests/demo_suite_test.cpp"
        original.write_text(
            FIXTURE_ANNOTATION + "Fixture scenario one\n"
            "int fixture_one() { return 1; }\n" + FIXTURE_ANNOTATION +
            "Fixture scenario two\n"
            "int fixture_two() { return 2; }\n",
            encoding="utf-8")
        cmake.write_text(
            "add_executable(nexigen_demo_tests demo_suite_test.cpp)\n"
            "add_test(NAME nexigen_demo_tests COMMAND nexigen_demo_tests)\n",
            encoding="utf-8")
        code, output = self.run_map()
        self.assertEqual(code, 0, output)
        map_path = self.root / "quality/scenario-map.tsv"
        before = sorted(line.split("\t")[:3]
                        for line in map_path.read_text(encoding="utf-8").splitlines()[1:])
        self.assertEqual(len(before), 2)

        original.unlink()
        (self.root / "tests/demo_split_a_test.cpp").write_text(
            FIXTURE_ANNOTATION + "Fixture scenario one\n"
            "int fixture_one() { return 1; }\n",
            encoding="utf-8")
        (self.root / "tests/demo_split_b_test.cpp").write_text(
            FIXTURE_ANNOTATION + "Fixture scenario two\n"
            "int fixture_two() { return 2; }\n",
            encoding="utf-8")
        cmake.write_text(
            "add_executable(nexigen_demo_tests demo_split_a_test.cpp "
            "demo_split_b_test.cpp)\n"
            "add_test(NAME nexigen_demo_tests COMMAND nexigen_demo_tests)\n",
            encoding="utf-8")
        code, output = self.run_map()
        self.assertEqual(code, 0, output)
        code, output = self.run_map("--check")
        # @scenario quality/code-structure#Split preserves registered tests and scenario bindings
        self.assertEqual(code, 0, output)
        self.assertIn("scenario: 2 bound scenario(s)", output)
        after = sorted(line.split("\t")[:3]
                       for line in map_path.read_text(encoding="utf-8").splitlines()[1:])
        self.assertEqual(before, after)
        self.assertTrue(all(row[2] == "nexigen_demo_tests" for row in after))

    def test_scope_and_malformed_registry(self) -> None:
        self.write_source("src/out_of_scope.cpp", 2000)
        self.write_source("tests/quality/out_of_scope.hpp", 1501)
        self.set_budget(
            [("src/out_of_scope.cpp", 2000, DEADLINE, "fixture debt")],
            ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("file path must be a relative .cpp/.hpp path under tests/ "
                      "or tools/*/tests/", output)
        self.set_budget([
            ("tests/quality/out_of_scope.hpp", 1501, DEADLINE, "fixture debt"),
            ("tests/quality/out_of_scope.hpp", 1501, DEADLINE, "fixture debt"),
            ("tests/quality/out_of_scope.hpp", 1501, "bad-date", "fixture debt"),
        ], ceiling=3)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("duplicate file tests/quality/out_of_scope.hpp", output)
        self.assertIn("deadline 'bad-date' is not YYYY-MM-DD", output)


if __name__ == "__main__":
    unittest.main()
