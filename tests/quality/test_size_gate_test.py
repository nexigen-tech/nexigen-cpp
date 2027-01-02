#!/usr/bin/env python3
"""Scenario tests for `cmake/check_test_size.py` (spec quality/code-structure)."""

from __future__ import annotations

import os
import re
import shutil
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


class CodeStructureClosureTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def run_complexity(
            self, *args: str, lizard_lines: str = "", lizard_exit: int = 0,
            include_fake_lizard: bool = True) -> tuple[int, str, list[str]]:
        bin_dir = self.root / "bin"
        bin_dir.mkdir(exist_ok=True)
        args_file = self.root / "lizard_args.txt"
        out_file = self.root / "lizard_out.txt"
        out_file.write_text(lizard_lines, encoding="utf-8")
        site = f'print("fake")\n'
        (bin_dir / "lizard").write_text(
            "#!/usr/bin/env bash\n"
            f"printf '%s\\n' \"$@\" > {args_file!s}\n"
            f"cat {out_file!s}\n"
            f"exit {lizard_exit}\n",
            encoding="utf-8")
        (bin_dir / "lizard").chmod(0o755)
        env = dict(os.environ)
        env["PATH"] = (f"{bin_dir}:/usr/bin:/bin"
                       if include_fake_lizard else "/nonexistent")
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_complexity.py"), *args],
            cwd=self.root, capture_output=True, text=True, check=False,
            timeout=30, env=env)
        recorded = (args_file.read_text(encoding="utf-8").splitlines()
                    if args_file.is_file() else [])
        return result.returncode, result.stdout + result.stderr, recorded

    # @scenario quality/code-structure#A violating function fails the check
    def test_violating_function_fails_and_names_file_line_function(self) -> None:
        line = "src/complex.cpp:42: warning: overloaded(int) has 17 CCN and 4 params"
        code, output, _ = self.run_complexity("--threshold", "15", "src",
                                              lizard_lines=line + "\n", lizard_exit=1)
        self.assertEqual(code, 1, output)
        self.assertIn("Complexity gate FAILED", output)
        self.assertIn("src/complex.cpp:42: warning: overloaded(int) has 17 CCN", output)

    # @scenario quality/code-structure#Daemon entry points are in scope
    def test_daemon_entry_points_in_tools_are_scanned(self) -> None:
        line = "tools/nexigen-logd/main.cpp:7: warning: main has 16 CCN and 2 params"
        code, output, recorded = self.run_complexity(
            lizard_lines=line + "\n", lizard_exit=1)
        self.assertEqual(code, 1, output)
        self.assertIn("tools/nexigen-logd/main.cpp:7", output)
        self.assertIn("tools", recorded)

    # @scenario quality/code-structure#alignas pseudo-functions are not reported
    def test_alignas_pseudo_functions_are_filtered(self) -> None:
        lines = (
            "include/demo.hpp:3: warning: alignas has 25 CCN and 4 params\n"
            "include/demo.hpp:4: warning: alignas(64) has 12 CCN and 1 params\n")
        code, output, _ = self.run_complexity(
            "--threshold", "15", "include", lizard_lines=lines, lizard_exit=1)
        self.assertEqual(code, 0, output)
        self.assertIn("Complexity gate passed", output)
        self.assertIn("2 alignas warning(s) filtered", output)

    # @scenario quality/code-structure#Examples are excluded
    def test_examples_are_excluded_from_default_scan(self) -> None:
        code, output, recorded = self.run_complexity()
        self.assertEqual(code, 0, output)
        self.assertEqual(recorded[-5:],
                         ["include", "src", "tests", "tools", "benchmarks"])
        self.assertNotIn("examples", recorded)

    # @scenario quality/code-structure#Test suite executes the check
    def test_test_suite_runs_complexity_gate(self) -> None:
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_test(NAME nexigen_complexity_gate", cmake)
        self.assertIn("cmake/check_complexity.py", cmake)
        block = cmake.split("add_test(NAME nexigen_complexity_gate", 1)[1]
        block = block.split(")", 1)[0]
        for token in ("--threshold 15", "/include", "/src", "/tests", "/tools"):
            self.assertIn(token, block)
        self.assertIn('set_tests_properties(nexigen_complexity_gate PROPERTIES\n'
                      '        SKIP_RETURN_CODE 77', cmake)

    # @scenario quality/code-structure#Local and CI verdicts agree
    def test_target_and_ctest_share_threshold_and_scan_dirs(self) -> None:
        target = (REPO_ROOT / "cmake" / "Complexity.cmake").read_text(encoding="utf-8")
        runner = (REPO_ROOT / "cmake" / "RunComplexityCheck.cmake").read_text(encoding="utf-8")
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("-D NEXIGEN_COMPLEXITY_THRESHOLD=15", target)
        self.assertIn('--threshold "${NEXIGEN_COMPLEXITY_THRESHOLD}"', runner)
        for directory in ("include", "src", "tests", "tools", "benchmarks"):
            self.assertIn(f'"${{NEXIGEN_SOURCE_DIR}}/{directory}"', runner)
            self.assertIn(f'"${{PROJECT_SOURCE_DIR}}/{directory}"', cmake)
        self.assertIn("--threshold 15", cmake)

    # @scenario quality/code-structure#Missing analyser is reported as skipped
    def test_missing_lizard_reports_skipped_exit_77(self) -> None:
        code, output, recorded = self.run_complexity(include_fake_lizard=False)
        self.assertEqual(code, 77, output)
        self.assertIn("Complexity gate SKIPPED: lizard not found", output)
        self.assertEqual(recorded, [])

    # @scenario quality/code-structure#Public symbol set is unchanged
    def test_moved_json_pairs_keep_public_declarations_in_src(self) -> None:
        pairs = [
            ("logging/log_frame.hpp", "logging/log_frame.cpp", "LogFrame", True),
            ("logging/log_daemon_config.hpp", "logging/log_daemon_config.cpp",
             "ValidatedLogDaemonConfig", False),
            ("metrics/metric_frame.hpp", "metrics/metric_frame.cpp", "MetricFrame", True),
            ("metrics/metric_daemon_config.hpp", "metrics/metric_daemon_config.cpp",
             "ValidatedMetricDaemonConfig", False),
            ("logging/com_logger.hpp", "logging/com_logger_config.cpp",
             "ValidatedComLoggerConfig", False),
            ("metrics/com_metric_sink_config.hpp", "metrics/com_metric_sink_config.cpp",
             "ValidatedComMetricSinkConfig", False),
        ]
        for header_rel, source_rel, type_name, free_from_json in pairs:
            header = (REPO_ROOT / "include" / "nexigen" / header_rel).read_text(
                encoding="utf-8")
            source = (REPO_ROOT / "src" / source_rel).read_text(encoding="utf-8")
            self.assertRegex(header, rf"void\s+to_json\([^;]*{type_name}", header_rel)
            if free_from_json:
                self.assertRegex(header, rf"void\s+from_json\([^;]*{type_name}",
                                 header_rel)
            else:
                self.assertIn("from_json(const nlohmann::json&", header, header_rel)
            self.assertNotIn("inline void to_json", header, header_rel)
            self.assertNotIn("inline void from_json", header, header_rel)
            self.assertIn("void to_json(", source, source_rel)
            if free_from_json:
                self.assertIn("void from_json(", source, source_rel)
        audit = (REPO_ROOT / "docs" / "header-compilation-audit.md").read_text(
            encoding="utf-8")
        self.assertIn("no public (`T`) symbol added or removed",
                      " ".join(audit.split()))

    # @scenario quality/code-structure#Daemon command line is unchanged
    def test_daemon_cli_scripts_keep_documented_invocations(self) -> None:
        checks = {
            "tools/nexigen-logd/cli_test.sh": ["expect_exit 0 --help", "expect_exit 1 --config"],
            "tools/nexigen-metricsd/cli_test.sh": [
                "expect_exit 0 --help", "expect_exit 1 --config"],
            "tools/nexigen-phmd/cli_test.sh": [
                "expect_exit 0 --help", "expect_exit 2 --unknown"],
        }
        for relative, needles in checks.items():
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            for needle in needles:
                self.assertIn(needle, text, relative)
        sm_lifecycle = (REPO_ROOT / "tools" / "nexigen-sm" / "lifecycle_test.sh").read_text(
            encoding="utf-8")
        self.assertIn("expect_exit 2 --config", sm_lifecycle)
        cmake = (REPO_ROOT / "tools" / "CMakeLists.txt").read_text(encoding="utf-8")
        for test_name in ("nexigen_logd_cli", "nexigen_metricsd_cli",
                          "nexigen_phmd_cli", "nexigen_sm_help"):
            self.assertIn(f"add_test(NAME {test_name}", cmake)

    # @scenario quality/code-structure#Post-refactor lizard report on tests
    def test_repository_tests_stay_within_complexity_ceiling(self) -> None:
        if shutil.which("lizard") is None:
            self.skipTest("lizard is not installed")
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_complexity.py"),
             "--threshold", "15", "tests"],
            cwd=REPO_ROOT, capture_output=True, text=True, check=False, timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("Complexity gate passed", result.stdout)

    # @scenario quality/code-structure#Audit finds no eligible header definition
    def test_no_eligible_cold_path_json_definition_remains_in_headers(self) -> None:
        allowed_template_headers = {
            "chrono/composite_sink.hpp",
            "metrics/composite_metric_sink.hpp",
            "metrics/counter.hpp",
            "metrics/descriptive_statistics.hpp",
            "metrics/explicit_histogram.hpp",
            "metrics/exponential_histogram.hpp",
            "metrics/gauge.hpp",
            "metrics/observable_counter.hpp",
            "metrics/state_gauge.hpp",
            "runtime/thread_management_json.hpp",
            "tracing/composite_trace_sink.hpp",
            "tracing/scoped_span.hpp",
            "tracing/tracer.hpp",
        }
        found: set[str] = set()
        inline_to_string: list[str] = []
        base = REPO_ROOT / "include" / "nexigen"
        for path in base.rglob("*.hpp"):
            relative = path.relative_to(base).as_posix()
            if "detail" in path.parts:
                continue
            text = path.read_text(encoding="utf-8")
            if re.search(r"(?m)^\s*(?:friend\s+)?(?:inline\s+)?void\s+"
                         r"(?:to|from)_json\s*\([^;]*\)\s*(?:noexcept\s*)?\{",
                         text):
                self.assertIn(relative, allowed_template_headers, relative)
                self.assertIn("template <", text, relative)
                found.add(relative)
            if re.search(r"(?m)^\s*(?:inline\s+)?std::string\s+to_string\s*"
                         r"\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{",
                         text):
                inline_to_string.append(relative)
        self.assertTrue(found)
        self.assertEqual(found, allowed_template_headers)
        self.assertEqual(inline_to_string, [])
        audit = (REPO_ROOT / "docs" / "header-compilation-audit.md").read_text(
            encoding="utf-8")
        self.assertIn("Cold-path serialization of compiled modules is built once",
                      " ".join(audit.split()))

    # @scenario quality/code-structure#Header-only core stays header-only
    def test_core_json_vocabulary_stays_out_of_line_in_src_core(self) -> None:
        cmake = (REPO_ROOT / "src" / "core" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_library(nexigen_core STATIC", cmake)
        result_header = (REPO_ROOT / "include" / "nexigen" / "core" / "result.hpp").read_text(
            encoding="utf-8")
        level_header = (REPO_ROOT / "include" / "nexigen" / "core" /
                        "log_level.hpp").read_text(encoding="utf-8")
        for header in (result_header, level_header):
            self.assertIn("void to_json(", header)
            self.assertIn("void from_json(", header)
            self.assertNotIn("inline void to_json", header)
            self.assertNotIn("inline void from_json", header)
            self.assertNotRegex(
                header, r"void\s+(?:to|from)_json\([^;]*\)\s*(?:noexcept\s*)?\{")
        for unit in ("error_code_json.cpp", "log_level_json.cpp"):
            self.assertTrue((REPO_ROOT / "src" / "core" / unit).is_file(), unit)
        audit = (REPO_ROOT / "docs" / "header-compilation-audit.md").read_text(
            encoding="utf-8")
        self.assertIn("nexigen::core", audit)


if __name__ == "__main__":
    unittest.main()
