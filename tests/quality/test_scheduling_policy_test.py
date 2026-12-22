#!/usr/bin/env python3
"""Scenario tests for the CTest scheduling policy gate (ADR 0080)."""

from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_test_scheduling", REPO_ROOT / "cmake" / "check_test_scheduling.py")
gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gate)


def write_repo(root: Path, *, allow: str, tests_cmake: str,
               examples_cmake: str | None = None) -> None:
    (root / "quality").mkdir(parents=True)
    (root / "cmake").mkdir()
    (root / "tests").mkdir()
    (root / "examples").mkdir()
    (root / "quality" / "run-serial-allowlist.tsv").write_text(allow, encoding="utf-8")
    (root / "tests" / "CMakeLists.txt").write_text(tests_cmake, encoding="utf-8")
    (root / "examples" / "CMakeLists.txt").write_text(
        examples_cmake if examples_cmake is not None else
        "add_test(NAME ex_parallel COMMAND ex_parallel)\n"
        "set_tests_properties(ex_parallel PROPERTIES TIMEOUT 60\n"
        "  WORKING_DIRECTORY \"${CMAKE_BINARY_DIR}/examples/run/ex_parallel\")\n"
        "nexigen_test_mutual_exclusion(ex_parallel)\n",
        encoding="utf-8")
    (root / "cmake" / "TestScheduling.cmake").write_text(
        "function(nexigen_test_mutual_exclusion)\n"
        "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\")\n"
        "endfunction()\n"
        "function(nexigen_test_exclusive)\n"
        "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\" RUN_SERIAL TRUE)\n"
        "endfunction()\n", encoding="utf-8")


VALID_ALLOW = "# test\treason\n" "timing_test\tstrict latency gate\n"
VALID_TESTS = (
    "add_test(NAME timing_test COMMAND timing_test)\n"
    "nexigen_test_exclusive(timing_test)\n"
    "add_test(NAME functional_test COMMAND functional_test)\n"
    "nexigen_test_mutual_exclusion(functional_test)\n")


class SchedulingPolicyTest(unittest.TestCase):
    def test_repository_scheduling_policy_is_green(self) -> None:
        errors = gate.check(REPO_ROOT)
        self.assertEqual(errors, [])

    def test_exclusive_scheduling_is_allowlisted(self) -> None:
        # @scenario quality/definition-of-done#Exclusive scheduling is allowlisted
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "repo"
            root.mkdir()
            write_repo(root, allow=VALID_ALLOW, tests_cmake=VALID_TESTS)
            self.assertEqual(gate.check(root), [])

            raw = root / "tests" / "CMakeLists.txt"
            raw.write_text(
                VALID_TESTS +
                "add_test(NAME raw_test COMMAND raw_test)\n"
                "set_tests_properties(raw_test PROPERTIES RUN_SERIAL TRUE)\n",
                encoding="utf-8")
            errors = gate.check(root)
            self.assertTrue(any("raw_test" in error and "CMakeLists.txt" in error
                                for error in errors), errors)
            self.assertTrue(any("raw RUN_SERIAL" in error for error in errors), errors)

            raw.write_text(
                VALID_TESTS +
                "add_test(NAME unlisted_test COMMAND unlisted_test)\n"
                "nexigen_test_exclusive(unlisted_test)\n",
                encoding="utf-8")
            errors = gate.check(root)
            self.assertTrue(any("unlisted exclusive test unlisted_test" in error
                                for error in errors), errors)

            raw.write_text(VALID_TESTS, encoding="utf-8")
            (root / "quality" / "run-serial-allowlist.tsv").write_text(
                VALID_ALLOW + "stale_test\told reason\n", encoding="utf-8")
            errors = gate.check(root)
            self.assertTrue(any("stale allowlist row stale_test" in error
                                for error in errors), errors)

            (root / "quality" / "run-serial-allowlist.tsv").write_text(
                "# test\treason\ntiming_test\t\n", encoding="utf-8")
            errors = gate.check(root)
            self.assertTrue(any("non-empty reason" in error for error in errors), errors)

    def test_mutual_exclusion_does_not_block_unrelated_tests(self) -> None:
        # @scenario quality/definition-of-done#Mutual exclusion does not block unrelated tests
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "repo"
            root.mkdir()
            write_repo(root, allow=VALID_ALLOW, tests_cmake=VALID_TESTS)
            self.assertEqual(gate.check(root), [])
            helper = (root / "cmake" / "TestScheduling.cmake").read_text(encoding="utf-8")
            mutual = helper.split("function(nexigen_test_exclusive)", 1)[0]
            self.assertIn("RESOURCE_LOCK", mutual)
            self.assertNotIn("RUN_SERIAL", mutual)
            examples = (root / "examples" / "CMakeLists.txt").read_text(encoding="utf-8")
            self.assertIn("WORKING_DIRECTORY", examples)
            self.assertIn("nexigen_test_mutual_exclusion", examples)
            self.assertNotIn("nexigen_test_exclusive", examples)

    def test_parallel_suite_preserves_tests_and_timing_contracts(self) -> None:
        # @scenario quality/definition-of-done#Parallel suite preserves tests and timing contracts
        allow = gate.parse_allowlist(REPO_ROOT / gate.ALLOWLIST)
        required_timing = {
            "nexigen_logging_tests",
            "nexigen_metrics_tests",
            "nexigen_tracing_tests",
            "nexigen_diagnostics_tests",
            "nexigen_com_latency_tests",
            "nexigen_tracing_com_tests",
        }
        self.assertTrue(required_timing.issubset(allow), sorted(required_timing - set(allow)))
        errors = gate.check(REPO_ROOT)
        self.assertEqual(errors, [])


if __name__ == "__main__":
    unittest.main()
