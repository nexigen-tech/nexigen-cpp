#!/usr/bin/env python3
"""Scenario tests for cmake/check_layering.py (spec quality/module-layering)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_layering", REPO_ROOT / "cmake" / "check_layering.py")
layering = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(layering)

TABLE = "# module\trank\tnote\ncore\t0\tvocabulary\nlow\t1\tlower\nmid\t1\tsibling\nhigh\t2\tupper\nmetrics\t2\ttelemetry\n"
TODAY = "2026-12-10"
BASELINE_HEADER = layering.BASELINE_HEADER + "\n"
SHIM_BUDGET_HEADER = layering.SHIM_BUDGET_HEADER + "\n"


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        for module in ("core", "low", "mid", "high", "metrics"):
            (self.root / "include" / "nexigen" / module).mkdir(parents=True)
        (self.root / "src").mkdir()
        (self.root / "tools").mkdir()
        (self.root / "cmake").mkdir()
        (self.root / "cmake" / "layering.tsv").write_text(TABLE, encoding="utf-8")
        self.write_manifest([])
        self.baseline = []

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def write_manifest(self, rows: list[str]) -> None:
        text = "# header\tcom_mode\towner\tadr\treason\n" + "".join(rows)
        self.write("cmake/definitions-support.tsv", text)

    def add_adr(self, token: str = "0010") -> None:
        self.write(f"docs/adr/{token}-fixture.md", "# ADR\n")

    def run_gate(self, shim_budget: str | None = None) -> tuple[int, str]:
        baseline_path = self.root / "cmake" / "layering-baseline.tsv"
        baseline_path.write_text(BASELINE_HEADER + "".join(self.baseline),
                                 encoding="utf-8")
        budget_path = None
        if shim_budget is not None:
            budget_path = self.root / "quality" / "shim-budget.tsv"
            budget_path.parent.mkdir(parents=True, exist_ok=True)
            budget_path.write_text(SHIM_BUDGET_HEADER + shim_budget, encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = layering.run(self.root, self.root / "cmake" / "layering.tsv",
                                baseline_path, layering._dt.date.fromisoformat(TODAY),
                                budget_path)
        return code, output.getvalue()

    def assert_fails(self, needle: str) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(needle, output)

    def assert_passes(self) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    # @scenario quality/module-layering#An upward include fails the check
    def test_upward_include_fails(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/high/b.hpp>\n")
        self.assert_fails("include/nexigen/low/a.hpp:2: low -> high (nexigen/high/b.hpp)")

    # @scenario quality/module-layering#A same-rank include fails the check
    def test_same_rank_include_fails(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/mid/b.hpp>\n")
        self.assert_fails("low -> mid")

    # @scenario quality/module-layering#A downward include passes
    def test_downward_include_passes(self) -> None:
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/b.hpp>\n")
        self.assert_passes()

    def test_core_runtime_type_declaration_is_rejected(self) -> None:
        self.write("include/nexigen/core/thread_management.hpp",
                   "#pragma once\nclass ThreadSpec {};\n")
        self.assert_fails("core declares a runtime type or operation: ThreadSpec")

    def test_core_affinity_operation_is_rejected(self) -> None:
        self.write("include/nexigen/core/affinity.hpp",
                   "#pragma once\nStatus pin_self(std::uint64_t);\n")
        self.assert_fails("core declares a runtime type or operation: pin_self")

    def test_core_runtime_doc_mention_is_allowed(self) -> None:
        self.write("include/nexigen/core/notes.hpp",
                   "#pragma once\n/// The parser lives with ThreadSpec and WorkerThread.\n"
                   "// pin_self is mentioned here as history.\nstruct Note {};\n")
        self.assert_passes()

    # @scenario quality/module-layering#A module missing from the table is rejected
    def test_unranked_module_is_rejected(self) -> None:
        (self.root / "include" / "nexigen" / "mystery").mkdir()
        self.assert_fails("unranked module")

    # @scenario quality/detail-privacy#Another module's detail is still forbidden
    # @scenario quality/module-layering#A foreign detail include fails the check
    def test_foreign_detail_include_fails(self) -> None:
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/detail/b.hpp>\n")
        self.assert_fails("high -> low (nexigen/low/detail/b.hpp)")

    def test_documented_support_include_is_allowed_in_both_modes(self) -> None:
        self.add_adr()
        self.write("include/nexigen/low/detail/support.hpp", "#pragma once\n")
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/detail/support.hpp>\n")
        for mode in ("both", "com_only"):
            with self.subTest(mode=mode):
                self.write_manifest([
                    f"nexigen/low/detail/support.hpp\t{mode}\tlow\t0010\tfixture support\n"])
                self.assert_passes()

    def test_non_listed_foreign_detail_include_fails_with_manifest(self) -> None:
        self.add_adr()
        self.write("include/nexigen/low/detail/support.hpp", "#pragma once\n")
        self.write("include/nexigen/low/detail/other.hpp", "#pragma once\n")
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/detail/other.hpp>\n")
        self.write_manifest([
            "nexigen/low/detail/support.hpp\tboth\tlow\t0010\tfixture support\n"])
        self.assert_fails("high -> low (nexigen/low/detail/other.hpp)")

    def test_missing_manifest_fails_closed(self) -> None:
        (self.root / "cmake" / "definitions-support.tsv").unlink()
        self.assert_fails("definitions-support: cannot read manifest")

    def test_malformed_manifest_fails(self) -> None:
        self.write("cmake/definitions-support.tsv",
                   "# header\tcom_mode\towner\tadr\treason\n"
                   "nexigen/low/detail/support.hpp\tboth\tlow\n")
        self.assert_fails("expected 5 tab-separated fields")

    def test_duplicate_manifest_row_fails(self) -> None:
        self.add_adr()
        self.write("include/nexigen/low/detail/support.hpp", "#pragma once\n")
        self.write_manifest([
            "nexigen/low/detail/support.hpp\tboth\tlow\t0010\tfirst\n",
            "nexigen/low/detail/support.hpp\tcom_only\tlow\t0010\tsecond\n",
        ])
        self.assert_fails("duplicate header")

    # @scenario quality/module-layering#A daemon may use its own module's detail
    def test_daemon_may_include_its_own_module_detail(self) -> None:
        self.write("tools/nexigen-metricsd/main.cpp",
                   "#include <nexigen/metrics/detail/x.hpp>\n")
        self.assert_passes()

    def test_daemon_foreign_detail_include_fails(self) -> None:
        self.write("tools/nexigen-metricsd/main.cpp",
                   "#include <nexigen/low/detail/x.hpp>\n")
        self.assert_fails("nexigen-metricsd -> low (nexigen/low/detail/x.hpp)")

    # @scenario quality/module-layering#core detail is baselined
    def test_core_detail_include_needs_a_count_row(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/core/detail/json_field.hpp>\n")
        self.assert_fails("core/detail include(s) with no core-detail-count baseline row")
        self.baseline = ["low\t1\tcore-detail-count\tnexigen/core/detail\t2027-03-31"
                         "\tmoved with the payload\n"]
        self.assert_passes()

    def test_core_detail_count_may_not_grow(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/core/detail/json_field.hpp>\n")
        self.baseline = ["low\t0\tcore-detail-count\tnexigen/core/detail\t2027-03-31"
                         "\tmoved with the payload\n"]
        self.assert_fails("core/detail includes grew from 0 to 1")

    # @scenario quality/module-layering#A core-detail row with no remaining include fails as stale
    def test_stale_core_detail_count_row_fails(self) -> None:
        self.baseline = ["low\t3\tcore-detail-count\tnexigen/core/detail\t2027-03-31"
                         "\tmoved with the payload\n"]
        self.assert_fails("stale row, the violation no longer exists: low "
                          "core-detail-count nexigen/core/detail (delete the row)")

    # @scenario quality/module-layering#A duplicate core-detail row fails
    def test_duplicate_core_detail_count_rows_fail(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/core/detail/json_field.hpp>\n")
        self.baseline = ["low\t1\tcore-detail-count\tnexigen/core/detail\t2027-03-31"
                         "\tfirst row\n",
                         "low\t5\tcore-detail-count\tnexigen/core/detail\t2027-03-31"
                         "\tduplicate row\n"]
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("baseline:3: duplicate core-detail-count row for low", output)
        self.assertNotIn("grew from", output)

    # @scenario quality/module-layering#A shim forwards upward without failing
    def test_shim_forwards_without_failing(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n"
                   "namespace nexigen::high { using low::New; }\n")
        self.assert_passes()

    # @scenario quality/module-layering#Internal use of a shim fails
    def test_shim_internal_use_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n"
                   "namespace nexigen::high { using low::New; }\n")
        self.write("include/nexigen/low/use.hpp",
                   "#pragma once\n#include <nexigen/high/old.hpp>\n")
        self.baseline = ["include/nexigen/low/use.hpp\t2\trank\tnexigen/high/old.hpp"
                         "\t2027-03-31\ttemporarily accepted\n"]
        self.assert_fails("low -> shim (nexigen/high/old.hpp)")

    def test_shim_compat_test_may_include_a_shim(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n"
                   "namespace nexigen::high { using low::New; }\n")
        self.write("tests/contracts/shim_compat_test.cpp",
                   "#include <nexigen/high/old.hpp>\n")
        self.assert_passes()

    def test_shim_budget_matches_the_tree(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t1\t2027-03-31\tfixture shim\n")
        self.assertEqual(code, 0, output)

    # @scenario quality/shim-retirement#A new shim exceeds the budget
    def test_shim_above_budget_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        for name in ("old", "older"):
            self.write(f"include/nexigen/high/{name}.hpp",
                       "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                       "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t1\t2027-03-31\tfixture shim\n")
        self.assertEqual(code, 1, output)
        self.assertIn("high has 2 shim(s), budget 1", output)
        self.assertIn("nexigen/high/old.hpp", output)

    # @scenario quality/shim-retirement#A removal lowers the row
    def test_stale_shim_budget_row_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t2\t2027-03-31\tfixture shim\n")
        self.assertEqual(code, 1, output)
        self.assertIn("row for high is stale at 2, measured 1", output)

    # @scenario quality/shim-retirement#An expired non-zero row fails
    def test_expired_shim_budget_row_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t1\t2020-01-01\tfixture shim\n")
        self.assertEqual(code, 1, output)
        self.assertIn("row for high expired on 2020-01-01", output)

    def test_shim_without_a_budget_row_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("low\t0\t2027-03-31\tfixture shim\n")
        self.assertEqual(code, 1, output)
        self.assertIn("high has 1 shim(s) but no row", output)

    def test_shim_budget_counts_only_marked_headers(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/plain.hpp",
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t0\t2027-03-31\tfixture shim\n")
        self.assertEqual(code, 0, output)

    # @scenario quality/shim-retirement#A dangling shim fails
    def test_dangling_shim_fails(self) -> None:
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/missing.hpp\n"
                   "#pragma once\n#include <nexigen/low/missing.hpp>\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("target does not exist", output)
        self.assertIn("nexigen/low/missing.hpp", output)

    # @scenario quality/shim-retirement#A shim with extra content fails
    # @scenario quality/module-layering#A shim with extra content fails
    def test_shim_with_extra_content_fails(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n"
                   "struct Extra {};\n")
        self.assert_fails("marked shim contains content of its own")

    # @scenario quality/module-layering#A new violation is not covered by the baseline
    def test_new_violation_is_not_covered_by_the_baseline(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/high/b.hpp>\n")
        self.assert_fails("not in the baseline")

    def test_baselined_violation_passes(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/high/b.hpp>\n")
        self.baseline = ["include/nexigen/low/a.hpp\t2\trank\tnexigen/high/b.hpp"
                         "\t2027-03-31\taccepted at the gate introduction\n"]
        self.assert_passes()

    def test_line_drift_does_not_invalidate_the_row(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n\n\n#include <nexigen/high/b.hpp>\n")
        self.baseline = ["include/nexigen/low/a.hpp\t2\trank\tnexigen/high/b.hpp"
                         "\t2027-03-31\taccepted at the gate introduction\n"]
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("moved to line 4", output)

    # @scenario quality/module-layering#A fixed violation leaves a stale row
    def test_fixed_violation_leaves_a_stale_row(self) -> None:
        self.baseline = ["include/nexigen/low/a.hpp\t2\trank\tnexigen/high/b.hpp"
                         "\t2027-03-31\taccepted at the gate introduction\n"]
        self.assert_fails("stale row")

    # @scenario quality/module-layering#An expired row fails
    def test_expired_row_fails(self) -> None:
        self.write("include/nexigen/low/a.hpp",
                   "#pragma once\n#include <nexigen/high/b.hpp>\n")
        self.baseline = ["include/nexigen/low/a.hpp\t2\trank\tnexigen/high/b.hpp"
                         "\t2020-01-01\texpired\n"]
        self.assert_fails("row expired on 2020-01-01")

    # @scenario wire/can-vocabulary#A wire header including a transport header fails
    def test_wire_transport_include_fails(self) -> None:
        self.write("cmake/layering.tsv",
                   TABLE + "wire\t1\twire\ncom\t2\ttransport\n")
        self.write("include/nexigen/com/pubsub/node.hpp", "#pragma once\n")
        self.write("include/nexigen/wire/can/can_message.hpp",
                   "#pragma once\n#include <nexigen/com/pubsub/node.hpp>\n")
        self.assert_fails("wire -> com (nexigen/com/pubsub/node.hpp)")

    # @scenario contracts/shared-contracts#A forbidden dependency fails the layering gate
    def test_contracts_forbidden_dependency_fails(self) -> None:
        self.write("cmake/layering.tsv",
                   TABLE + "contracts\t1\tvocabulary\nexec\t2\texecution\n")
        self.write("include/nexigen/exec/state.hpp", "#pragma once\n")
        self.write("include/nexigen/contracts/state_ack.hpp",
                   "#pragma once\n#include <nexigen/exec/state.hpp>\n")
        self.assert_fails("contracts -> exec (nexigen/exec/state.hpp)")

    # @scenario contracts/shared-contracts#Repository code uses the new paths
    # @scenario quality/shim-retirement#Repository code uses the new path
    def test_repository_has_no_shim_headers(self) -> None:
        shims, errors, violations = layering.read_shims(REPO_ROOT)
        self.assertEqual(errors, [])
        self.assertEqual(violations, [])
        self.assertEqual(shims, {})


    # @scenario quality/shim-retirement#No release, no shim
    def test_no_release_no_shim_and_changelog_records_path(self) -> None:
        tags = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "tag"],
            capture_output=True, text=True, timeout=30)
        self.assertEqual(tags.returncode, 0, tags.stderr)
        self.assertEqual(tags.stdout.splitlines(), [])
        shims, errors, violations = layering.read_shims(REPO_ROOT)
        self.assertEqual(errors, [])
        self.assertEqual(violations, [])
        self.assertEqual(shims, {})
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("BREAKING source API", changelog)
        self.assertIn("moved", changelog)

    # @scenario quality/shim-retirement#A released path keeps one window
    def test_positive_budget_row_allows_one_shim_window(self) -> None:
        self.write("include/nexigen/low/new.hpp", "#pragma once\nstruct New {};\n")
        self.write("include/nexigen/high/old.hpp",
                   "// nexigen-shim: forwards to nexigen/low/new.hpp\n"
                   "#pragma once\n#include <nexigen/low/new.hpp>\n")
        code, output = self.run_gate("high\t1\t2027-03-31\tone release window\n")
        self.assertEqual(code, 0, output)
        self.write("include/nexigen/high/old.hpp", "#pragma once\n")
        code, output = self.run_gate("high\t1\t2027-03-31\tone release window\n")
        self.assertEqual(code, 1, output)
        self.assertIn("row for high is stale at 1, measured 0", output)
        code, output = self.run_gate("high\t0\t2027-03-31\tremoved after release\n")
        self.assertEqual(code, 0, output)

    # @scenario quality/shim-retirement#Removing the last shim removes its test
    def test_removed_last_shim_has_no_compat_test(self) -> None:
        self.assertFalse(
            (REPO_ROOT / "tests" / "contracts" / "shim_compat_test.cpp").exists())
        shims, errors, violations = layering.read_shims(REPO_ROOT)
        self.assertEqual((errors, violations, shims), ([], [], {}))
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertNotIn("shim_compat_test", cmake)


    # @scenario quality/module-layering#The baseline is empty at the end of this change
    def test_repository_baseline_is_empty(self) -> None:
        text = (REPO_ROOT / "cmake" / "layering-baseline.tsv").read_text(
            encoding="utf-8")
        rows = [line for line in text.splitlines()
                if line.strip() and not line.startswith("#")]
        self.assertEqual(rows, [])

    # @scenario quality/module-layering#The baseline holds no rows
    def test_repository_baseline_holds_no_rows(self) -> None:
        text = (REPO_ROOT / "cmake" / "layering-baseline.tsv").read_text(
            encoding="utf-8")
        header = text.splitlines()[0]
        self.assertTrue(header.startswith("# file\tline\trule\tinclude\tdeadline\treason"))
        self.assertEqual(text.strip(), header)

    # @scenario quality/module-layering#Hooks run the check
    def test_hooks_and_static_runner_run_layering(self) -> None:
        for hook in (".githooks/pre-commit", ".githooks/pre-push"):
            text = (REPO_ROOT / hook).read_text(encoding="utf-8")
            self.assertIn("scripts/run-quality-gates.sh", text, hook)
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(
            encoding="utf-8")
        self.assertIn('"check_layering"', runner)
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(
            encoding="utf-8")
        self.assertIn("python3 cmake/check_layering.py", validate)
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        self.assertIn("python3 cmake/check_layering.py --root .", ci)

    # @scenario quality/module-layering#Test suite and runner agree
    def test_suite_and_runner_agree_on_layering(self) -> None:
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_layering.py"),
             "--root", str(REPO_ROOT)],
            capture_output=True, text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("layering: ok", result.stdout)
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertIn("add_test(NAME nexigen_layering_gate", cmake)
        self.assertIn("cmake/check_layering.py", cmake)

    # @scenario quality/module-layering#Missing interpreter is reported as skipped
    def test_missing_interpreter_is_reported_as_skipped(self) -> None:
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertIn("layering: skipped (python3 not found)", cmake)
        self.assertIn("layering selftest: skipped (python3 not found)", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    # @scenario quality/module-layering#The hook runs the parity check
    def test_hook_and_runner_run_architecture_docs_parity(self) -> None:
        for hook in (".githooks/pre-commit", ".githooks/pre-push"):
            text = (REPO_ROOT / hook).read_text(encoding="utf-8")
            self.assertIn("scripts/run-quality-gates.sh", text, hook)
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(
            encoding="utf-8")
        self.assertIn('"check_architecture_docs"', runner)
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(
            encoding="utf-8")
        self.assertIn("cmake/check_architecture_docs.py", validate)
        docs = (REPO_ROOT / "docs" / "agents" / "quality-gates.md").read_text(
            encoding="utf-8")
        self.assertIn("check_architecture_docs.py", docs)



if __name__ == "__main__":
    unittest.main()
