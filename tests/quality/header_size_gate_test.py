#!/usr/bin/env python3
"""Scenario tests for `cmake/check_header_size.py` (spec quality/header-cost)."""

from __future__ import annotations

import importlib.util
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


DEFAULT_BUDGET_ROWS = {
    "public_headers": "2\t2\t-\t-",
    "header_ratio": "2\t2\t-\t-",
    "json_reach_share": "0\t0\t-\t-",
    "json_direct_carriers": "0\t0\t-\t-",
    "header_closure_over_50": "0\t0\t-\t-",
    "incremental_p95_ms": "100\t-\t-\t-",
}


def write_budget_fixture(root: Path, headers: dict[str, str],
                         rows: dict[str, str] | None = None,
                         public_count: int | None = None) -> Path:
    include = root / "include" / "nexigen"
    include.mkdir(parents=True, exist_ok=True)
    for relative, content in headers.items():
        path = include / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
    (root / "src").mkdir(exist_ok=True)
    (root / "src" / "unit.cpp").write_text("int fixture_unit;\n", encoding="utf-8")
    (root / "quality").mkdir(exist_ok=True)
    (root / "quality" / "foundational-headers.txt").write_text(
        "# header\treason\n", encoding="utf-8")
    (root / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.28)\nproject(fixture)\n", encoding="utf-8")
    values = dict(DEFAULT_BUDGET_ROWS)
    if public_count is not None:
        values["public_headers"] = f"{public_count}\t{public_count}\t-\t-"
    if rows:
        values.update(rows)
    budget = root / "quality" / "build-budget.tsv"
    budget.write_text(
        "# metric\tvalue\ttarget\ttarget_date\tadr\n" +
        "".join(f"{metric}\t{row}\n" for metric, row in values.items()),
        encoding="utf-8")
    return budget


class HeaderCostBudgetTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name) / "repo"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def run_gate(self, *extra: str) -> tuple[int, str]:
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_build_budget.py"),
             "--root", str(self.root), "--today", "2027-01-02", *extra],
            capture_output=True, text=True, check=False, timeout=60)
        return result.returncode, result.stdout + result.stderr

    def test_ratio_above_ceiling_fails(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"},
            {"header_ratio": "1.5\t1.5\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#A ratio above the ceiling fails
        self.assertIn("header ratio 2 (2 headers / 1 cpp) exceeds the recorded "
                      "ceiling 1.5", output)
        # @scenario quality/definition-of-done#Header-ratio ceiling
        self.assertIn("2 headers / 1 cpp", output)

    def test_lower_ratio_lowers_the_ceiling(self) -> None:
        self.root.mkdir()
        budget = write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"},
            {"header_ratio": "3\t3\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#A lower ratio lowers the ceiling
        # @scenario quality/definition-of-done#Shrink-only and stale ceilings remain enforced
        self.assertIn("header ratio 2 (2 headers / 1 cpp) is below the recorded "
                      "ceiling 3", output)
        budget.write_text(
            budget.read_text(encoding="utf-8").replace(
                "header_ratio\t3\t3", "header_ratio\t2\t2"),
            encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_ratio_has_no_dated_target(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"},
            {"header_ratio": "2\t1.4\t-\t-"})
        code, output = self.run_gate()
        # @scenario quality/header-cost#No dated target is enforced
        self.assertEqual(code, 0, output)
        self.assertIn("header ratio 2", output)

    def test_new_json_carrier_raises_share(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"carrier.hpp": "#pragma once\n#include <nlohmann/json.hpp>\n",
             "plain.hpp": "#pragma once\n"},
            {"json_direct_carriers": "1\t1\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#A new JSON carrier raises the share
        self.assertIn("json reach share 50.0% (1 of 2 public headers)", output)
        self.assertIn("exceeds the recorded ceiling 0", output)

    def test_split_lowers_json_share_and_ceiling(self) -> None:
        self.root.mkdir()
        budget = write_budget_fixture(
            self.root,
            {"plain.hpp": "#pragma once\n"},
            {"public_headers": "1\t1\t-\t-", "header_ratio": "1\t1\t-\t-",
             "json_reach_share": "100\t100\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#A split lowers the share
        self.assertIn("json reach share 0.0% (0 of 1 public headers)", output)
        self.assertIn("is below the recorded ceiling 100", output)
        budget.write_text(
            budget.read_text(encoding="utf-8").replace(
                "json_reach_share\t100\t100", "json_reach_share\t0\t0"),
            encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_json_dated_target_enforced(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"carrier.hpp": "#pragma once\n#include <nlohmann/json.hpp>\n",
             "plain.hpp": "#pragma once\n"},
            {"json_direct_carriers": "1\t1\t-\t-",
             "json_reach_share": "50\t40\t2026-12-31\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#The dated target is enforced
        self.assertIn("missed the 40 target dated 2026-12-31", output)

    def test_new_wide_header_fails(self) -> None:
        self.root.mkdir()
        details = "".join(f"#include <nexigen/detail/h{i}.hpp>\n" for i in range(52))
        headers = {"wide.hpp": "#pragma once\n" + details}
        for i in range(52):
            headers[f"detail/h{i}.hpp"] = "#pragma once\n"
        write_budget_fixture(
            self.root, headers,
            {"public_headers": "1\t1\t-\t-", "header_ratio": "1\t1\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#A new wide header fails
        self.assertIn("headers with a closure over 50 1 exceeds the recorded ceiling 0",
                      output)

    def test_narrowing_header_lowers_count(self) -> None:
        self.root.mkdir()
        details = "".join(f"#include <nexigen/detail/h{i}.hpp>\n" for i in range(52))
        headers = {"wide.hpp": "#pragma once\n" + details}
        for i in range(52):
            headers[f"detail/h{i}.hpp"] = "#pragma once\n"
        budget = write_budget_fixture(
            self.root, headers,
            {"public_headers": "1\t1\t-\t-", "header_ratio": "1\t1\t-\t-",
             "header_closure_over_50": "1\t1\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        (self.root / "include" / "nexigen" / "wide.hpp").write_text(
            "#pragma once\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        # @scenario quality/header-cost#Narrowing a header lowers the count
        self.assertIn("headers with a closure over 50 0 is below the recorded ceiling 1",
                      output)
        budget.write_text(
            budget.read_text(encoding="utf-8").replace(
                "header_closure_over_50\t1\t1", "header_closure_over_50\t0\t0"),
            encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_reference_row_parses_without_dated_failure(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"},
            {"header_ratio": "2\t2\t-\t-"})
        code, output = self.run_gate()
        # @scenario quality/header-cost#A reference row parses
        self.assertEqual(code, 0, output)
        self.assertIn("header ratio 2 (2 headers / 1 cpp)", output)

    def test_budget_self_test_covers_new_metrics(self) -> None:
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_build_budget.py"),
             "--self-test"], capture_output=True, text=True, check=False, timeout=60)
        # @scenario quality/header-cost#The self-test covers the new metrics
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("reference row, json share, direct carriers, closure count",
                      result.stdout)

    # @scenario quality/definition-of-done#Fan-in ceiling
    def test_fan_in_ceiling_fails_naming_header(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"},
            {"header_ratio": "0.013\t0.013\t-\t-"})
        for index in range(151):
            (self.root / "src" / f"user{index}.cpp").write_text(
                "#include <nexigen/a.hpp>\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("budget: include/nexigen/a.hpp is included by 151 files "
                      "(ceiling 150)", output)

    # @scenario quality/definition-of-done#Foundational set is capped
    def test_foundational_set_cap_fails_closed(self) -> None:
        self.root.mkdir()
        headers = {f"f{index}.hpp": "#pragma once\n" for index in range(9)}
        write_budget_fixture(
            self.root, headers,
            {"public_headers": "9\t9\t-\t-", "header_ratio": "9\t9\t-\t-"})
        lines = ["# header\treason"]
        lines.extend(f"include/nexigen/f{index}.hpp\treason" for index in range(9))
        (self.root / "quality" / "foundational-headers.txt").write_text(
            "\n".join(lines) + "\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("budget: 9 foundational headers exceed the cap 8", output)

    # @scenario quality/definition-of-done#Silent relaxation is rejected
    # @scenario quality/definition-of-done#Recorded decision permits relaxation
    def test_build_budget_baseline_rejects_silent_relaxation_and_accepts_adr(self) -> None:
        self.root.mkdir()
        budget = write_budget_fixture(
            self.root,
            {"a.hpp": "#pragma once\n", "b.hpp": "#pragma once\n"})
        baseline = budget.read_text(encoding="utf-8").replace(
            "public_headers\t2\t2\t-\t-",
            "public_headers\t1\t1\t-\t-")
        baseline_path = self.root / "quality" / "baseline.tsv"
        baseline_path.write_text(baseline, encoding="utf-8")
        code, output = self.run_gate("--baseline", "quality/baseline.tsv")
        self.assertEqual(code, 1, output)
        self.assertIn("budget: public_headers: value relaxed from 1 to 2 "
                      "without an ADR", output)
        adr = self.root / "docs" / "adr" / "0147-low-tier-quality-traceability-closure.md"
        adr.parent.mkdir(parents=True)
        adr.write_text("# ADR 0147\n\nRaises public_headers to 2.\n",
                       encoding="utf-8")
        budget.write_text(
            budget.read_text(encoding="utf-8").replace(
                "public_headers\t2\t2\t-\t-",
                "public_headers\t2\t2\t-\t"
                "0147-low-tier-quality-traceability-closure.md"),
            encoding="utf-8")
        code, output = self.run_gate("--baseline", "quality/baseline.tsv")
        self.assertEqual(code, 0, output)

    def test_graph_metrics_decide_and_timing_is_corroborating(self) -> None:
        self.root.mkdir()
        write_budget_fixture(
            self.root,
            {"carrier.hpp": "#pragma once\n#include <nlohmann/json.hpp>\n",
             "plain.hpp": "#pragma once\n"},
            {"json_direct_carriers": "1\t1\t-\t-",
             "incremental_p95_ms": "999999\t-\t-\t-"})
        code, output = self.run_gate()
        # @scenario quality/header-cost#Graph metrics remain the decision authority
        self.assertEqual(code, 1, output)
        self.assertIn("json reach share 50.0%", output)
        self.assertNotIn("incremental_p95_ms", output)
        write_budget_fixture(
            self.root,
            {"carrier.hpp": "#pragma once\n#include <nlohmann/json.hpp>\n",
             "plain.hpp": "#pragma once\n"},
            {"json_direct_carriers": "1\t1\t-\t-",
             "json_reach_share": "50\t50\t-\t-",
             "incremental_p95_ms": "999999\t-\t-\t-"})
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_interleaved_warmup_records_spread(self) -> None:
        spec = importlib.util.spec_from_file_location(
            "measure_header_cost_under_test",
            REPO_ROOT / "cmake" / "measure_header_cost.py")
        assert spec is not None and spec.loader is not None
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        headers = ["a.hpp", "b.hpp", "c.hpp"]
        calls: list[str] = []

        def fake_compile(header: str) -> float:
            calls.append(header)
            return float(len(calls))

        samples = module.collect_measurements(headers, 3, 1, fake_compile)
        # @scenario quality/header-cost#Interleaved warmup measurement records spread
        self.assertEqual(calls[:6], ["a.hpp", "b.hpp", "c.hpp",
                                     "a.hpp", "b.hpp", "c.hpp"])
        self.assertEqual(samples["a.hpp"], [4.0, 9.0, 11.0])
        self.assertEqual(samples["b.hpp"], [5.0, 7.0, 12.0])
        rows = module.build_rows(headers, samples, "/usr/bin/c++",
                                 ["-std=c++23"], "2026-12-20", 1, 3)
        self.assertTrue(rows[0].startswith("# protocol\tmeasure-header-cost-v1"))
        for row in rows[2:]:
            cells = row.split("\t")
            self.assertEqual(cells[7], "3")
            self.assertTrue(cells[8].endswith("%") or cells[8].replace(".", "", 1).isdigit())

    def test_noisy_timing_is_inconclusive_in_decision_rule(self) -> None:
        docs = " ".join((REPO_ROOT / "docs" / "agents" / "quality-gates.md")
                        .read_text(encoding="utf-8").split())
        # @scenario quality/header-cost#Noisy timing is inconclusive
        self.assertIn("control header drifts by more than **15 %** median", docs)
        self.assertIn("the timing result is inconclusive", docs)
        self.assertIn("must not be cited as evidence for a budget change", docs)

    def test_precommit_static_gates_do_not_measure_headers(self) -> None:
        runner = (REPO_ROOT / "scripts" / "run-quality-gates.sh").read_text(
            encoding="utf-8")
        manifest = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(
            encoding="utf-8")
        for hook in (".githooks/pre-commit", ".githooks/pre-push"):
            text = (REPO_ROOT / hook).read_text(encoding="utf-8")
            self.assertNotIn("measure_header_cost", text)
            self.assertNotIn("release_bar.py", text)
        # @scenario quality/header-cost#The pre-commit gate stays fast
        self.assertNotIn("measure_header_cost", runner)
        self.assertNotIn("release_bar.py", runner)
        self.assertNotIn("measure_header_cost", manifest)
        self.assertNotIn("release_bar.py", manifest)

    def test_release_bar_reports_header_cost_and_fails_pathological(self) -> None:
        spec = importlib.util.spec_from_file_location(
            "release_bar_under_test", REPO_ROOT / "cmake" / "release_bar.py")
        assert spec is not None and spec.loader is not None
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        rows = [
            ["core/a.hpp", "900.0", "950.0", "980.0", "/usr/bin/c++",
             "-std=c++23", "2026-12-20", "3", "1.0"],
            ["app/b.hpp", "1000.0", "1100.0", "1200.0", "/usr/bin/c++",
             "-std=c++23", "2026-12-20", "3", "2.0"],
        ]
        passed, detail = module.header_cost_verdict(rows)
        # @scenario quality/header-cost#The release bar reports the cost
        self.assertTrue(passed, detail)
        self.assertIn("2 header(s): median 900 ms, p95 1000 ms", detail)
        bad = [["app/pathological.hpp", "900.0", "950.0", "6200.0", "/usr/bin/c++",
                "-std=c++23", "2026-12-20", "3", "1.0"]]
        passed, detail = module.header_cost_verdict(bad)
        # @scenario quality/header-cost#A pathological header fails the release bar
        self.assertFalse(passed, detail)
        self.assertIn("app/pathological.hpp 6200 ms exceeds the 5000 ms hard bound",
                      detail)


if __name__ == "__main__":
    unittest.main()
