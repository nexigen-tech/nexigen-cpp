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
        (self.root / "docs" / "adr").mkdir(parents=True)
        (self.root / "docs" / "adr" / "0039-latency-budget.md").write_text(
            "latency budget gate\n", encoding="utf-8")
        self.budget_path = self.root / "latency-budget.tsv"
        self.history_path = self.root / "latency-history.tsv"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def artifact(self, samples: int = 10_000, repeats: int = 5,
                 timestamp: _dt.datetime | None = None, p99_9: int = 120,
                 method: str = "latency-1") -> str:
        stamp = (timestamp or TODAY).isoformat().replace("+00:00", "Z")
        lines = ["\t".join(latency.HEADER)]
        for index, scenario in enumerate(latency.SCENARIOS):
            lines.append(
                f"{scenario}\t{method}\t{samples}\t100\t110\t{p99_9}\t130\t{repeats}\t"
                f"runner\t{index}\t{stamp}")
        return "\n".join(lines) + "\n"

    def budget(self, budget_ns: int = 130, slack: float = 25.0,
               target_date: str = "2027-03-31", adr: str = "0039-latency-budget.md") -> str:
        lines = ["\t".join(latency.BUDGET_HEADER)]
        for scenario, metric in latency.REQUIRED_BUDGET_ROWS:
            lines.append(
                f"{scenario}\t{metric}\t{budget_ns}\t{slack:g}\t{target_date}\t{adr}")
        return "\n".join(lines) + "\n"

    def history(self, values: dict[str, list[int]] | None = None,
                method: str = "latency-1") -> str:
        stamp = TODAY.isoformat().replace("+00:00", "Z")
        lines = ["\t".join(latency.HISTORY_HEADER)]
        for scenario in latency.SCENARIOS:
            series = (values or {}).get(scenario, [100] * 9)
            for value in series:
                lines.append(f"{stamp}\t{method}\t{scenario}\t{value}\trunner\t0")
        return "\n".join(lines) + "\n"

    def write(self, text: str) -> None:
        self.path.write_text(text, encoding="utf-8")

    def write_budget_history(self, budget: str | None = None,
                             history: str | None = None) -> None:
        self.budget_path.write_text(budget if budget is not None else self.budget(),
                                    encoding="utf-8")
        self.history_path.write_text(history if history is not None else self.history(),
                                     encoding="utf-8")

    def run_gate(self, report: bool = False, budget: bool = False,
                 baseline: str | None = None) -> tuple[int, str, str]:
        out = io.StringIO()
        err = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = latency.run(self.root, self.path, TODAY, report, budget=budget,
                               budget_path=self.budget_path,
                               history_path=self.history_path, baseline_path=baseline)
        return code, out.getvalue(), err.getvalue()

    # @scenario quality/latency#A complete artifact passes
    def test_complete_artifact_passes(self) -> None:
        self.write(self.artifact())
        code, output, _error = self.run_gate()
        self.assertEqual(code, 0, output)

    # @scenario quality/latency#A scenario row is missing
    def test_missing_scenario_fails(self) -> None:
        text = "\n".join(self.artifact().splitlines()[:-1]) + "\n"
        self.write(text)
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("waitset_try_wait_drain has no row", output)

    # @scenario quality/latency#A stale artifact fails
    def test_stale_timestamp_fails(self) -> None:
        self.write(self.artifact(timestamp=TODAY - _dt.timedelta(days=8)))
        code, output, _error = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick last_run", output)
        self.assertIn("older than seven days", output)

    # @scenario quality/latency#A short sample count is rejected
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

    # --- budget mode -----------------------------------------------------

    def test_budget_compliant_artifact_passes_and_prints_slack(self) -> None:
        self.write(self.artifact())
        self.write_budget_history()
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)
        self.assertIn("slack=25%", output)
        self.assertIn("latency: budget gate passed", output)
        self.assertIn("supervisor_tick", output)
        self.assertIn("jitter.p999", output)

    # @scenario quality/latency#An absolute breach fails
    def test_absolute_budget_breach_fails(self) -> None:
        self.write(self.artifact(p99_9=521))
        self.write_budget_history(self.budget(budget_ns=130))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick", output)
        self.assertIn("measured 521 ns", output)
        self.assertIn("budget 130 ns", output)

    def test_regression_breach_fails_when_both_bounds_exceeded(self) -> None:
        values = {scenario: [100, 100, 100, 100, 100, 120, 120, 120, 120]
                  for scenario in latency.SCENARIOS}
        self.write(self.artifact(p99_9=120))
        self.write_budget_history(self.budget(budget_ns=1000), self.history(values))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("regression: supervisor_tick", output)
        self.assertIn("15 %", output)
        self.assertIn("2σ", output)

    def test_regression_noise_passes_with_both_bounds(self) -> None:
        values = {scenario: [100, 100, 100, 100, 102, 101, 101, 101, 101]
                  for scenario in latency.SCENARIOS}
        self.write(self.artifact(p99_9=101))
        self.write_budget_history(self.budget(budget_ns=1000), self.history(values))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)
        self.assertIn("within both bounds", output)

    def test_regression_one_bound_passes_and_reports_movement(self) -> None:
        values = {scenario: [100, 50, 150, 100, 100, 125, 125, 125, 125]
                  for scenario in latency.SCENARIOS}
        self.write(self.artifact(p99_9=125))
        self.write_budget_history(self.budget(budget_ns=1000), self.history(values))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)
        self.assertIn("one bound exceeded", output)
        self.assertIn("supervisor_tick", output)

    # @scenario quality/latency#Missing history blocks the regression check
    def test_insufficient_history_fails(self) -> None:
        values = {scenario: [100] * 8 for scenario in latency.SCENARIOS}
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000), self.history(values))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("need 9", output)
        self.assertIn("complete history or a fresh baseline", output)

    def test_history_with_appended_current_run_is_not_double_counted(self) -> None:
        values = {scenario: [100] * 9 for scenario in latency.SCENARIOS}
        history = self.history(values).splitlines()
        stamp = TODAY.isoformat().replace("+00:00", "Z")
        for index, scenario in enumerate(latency.SCENARIOS):
            history.append(f"{stamp}\tlatency-1\t{scenario}\t120\trunner\t{index}")
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000),
                                  "\n".join(history) + "\n")
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)

    def test_missing_history_fails(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000), self.history())
        self.history_path.unlink()
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("history", output)
        self.assertIn("fresh baseline", output)

    # @scenario quality/latency#A method change blocks the comparison
    def test_mixed_method_history_fails_and_names_both(self) -> None:
        values = {scenario: [100] * 9 for scenario in latency.SCENARIOS}
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000),
                                  self.history(values, method="latency-2"))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("latency-1", output)
        self.assertIn("latency-2", output)
        self.assertIn("fresh baseline", output)

    def test_current_artifact_method_mismatch_names_both(self) -> None:
        self.write(self.artifact(method="latency-3"))
        self.write_budget_history(self.budget(budget_ns=1000),
                                  self.history(method="latency-4"))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("latency-3", output)
        self.assertIn("latency-4", output)
        self.assertIn("fresh baseline", output)

    # @scenario quality/latency#Tightening is recorded
    def test_slack_increase_without_adr_fails(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000, slack=30.0,
                                              adr="-"))
        baseline = self.root / "baseline-budget.tsv"
        baseline.write_text(self.budget(budget_ns=1000, slack=25.0, adr="-"),
                            encoding="utf-8")
        code, output, _error = self.run_gate(budget=True, baseline=str(baseline))
        self.assertEqual(code, 1, output)
        self.assertIn("slack_pct increased", output)
        self.assertIn("without an ADR", output)

    def test_slack_increase_with_adr_passes(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000, slack=30.0))
        baseline = self.root / "baseline-budget.tsv"
        baseline.write_text(self.budget(budget_ns=1000, slack=25.0, adr="-"),
                            encoding="utf-8")
        code, output, _error = self.run_gate(budget=True, baseline=str(baseline))
        self.assertEqual(code, 0, output)

    # @scenario quality/latency#An expired target date needs an ADR
    def test_expired_target_date_without_adr_fails(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000,
                                              target_date="2026-01-01", adr="-"))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("target_date 2026-01-01 expired", output)
        self.assertIn("supervisor_tick", output)

    def test_expired_target_date_with_adr_passes(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000,
                                              target_date="2026-01-01"))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)

    def test_missing_budget_file_fails(self) -> None:
        self.write(self.artifact())
        self.write_budget_history(self.budget(budget_ns=1000), self.history())
        self.budget_path.unlink()
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("budget file", output)

    def test_missing_budget_row_fails(self) -> None:
        self.write(self.artifact())
        rows = self.budget(budget_ns=1000).splitlines()
        self.write_budget_history("\n".join(rows[:-1]) + "\n", self.history())
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("missing row", output)


    # @scenario quality/latency#Both bounds fail, one bound passes
    def test_regression_bounds_both_and_one_bound(self) -> None:
        both = {scenario: [100, 100, 100, 100, 100, 120, 120, 120, 120]
                for scenario in latency.SCENARIOS}
        self.write(self.artifact(p99_9=120))
        self.write_budget_history(self.budget(budget_ns=1000), self.history(both))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("regression: supervisor_tick", output)
        one = {scenario: [100, 50, 150, 100, 100, 125, 125, 125, 125]
               for scenario in latency.SCENARIOS}
        self.write(self.artifact(p99_9=125))
        self.write_budget_history(self.budget(budget_ns=1000), self.history(one))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 0, output)
        self.assertIn("one bound exceeded", output)

    # @scenario quality/latency#A budget needs an observation window
    def test_budget_rows_cite_adr_with_observation_window(self) -> None:
        adr = (REPO_ROOT / "docs" / "adr" / "0039-latency-budget.md").read_text(
            encoding="utf-8")
        self.assertIn("Observation window", adr)
        self.assertIn("30 consecutive runs", adr)
        self.assertIn("latency", adr)
        budget = (REPO_ROOT / "quality" / "latency-budget.tsv").read_text(
            encoding="utf-8")
        rows = [line for line in budget.splitlines()
                if line and not line.startswith("#")]
        self.assertTrue(rows)
        for line in rows:
            cells = line.split("\t")
            self.assertEqual(cells[-1], "0039-latency-budget.md", line)

    # @scenario quality/latency#A nightly budget breach fails the job
    def test_nightly_job_enforces_budget(self) -> None:
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        nightly = ci.split("  latency-nightly:", 1)[1].split("\n  supply-chain:", 1)[0]
        self.assertIn("python3 cmake/check_latency.py --root . --budget", nightly)
        self.assertIn("--history quality/latency-history.tsv", nightly)
        self.assertIn("scripts/run-latency.sh build/latency", nightly)
        self.assertIn("if: github.event_name == 'schedule'", nightly)
        artifact_text = self.artifact(p99_9=521)
        self.write(artifact_text)
        self.write_budget_history(self.budget(budget_ns=130))
        code, output, _error = self.run_gate(budget=True)
        self.assertEqual(code, 1, output)
        self.assertIn("supervisor_tick", output)
        self.assertIn("budget 130 ns", output)
        self.assertIn("measured 521 ns", output)

    # @scenario quality/latency#History survives to the next nightly run
    def test_nightly_job_saves_and_restores_history(self) -> None:
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        nightly = ci.split("  latency-nightly:", 1)[1].split("\n  supply-chain:", 1)[0]
        self.assertIn("actions/cache/restore@v4", nightly)
        self.assertIn("path: quality/latency-history.tsv", nightly)
        save_block = nightly.split("actions/cache/save@v4", 1)[1]
        self.assertIn("if: always()", save_block)
        self.assertIn("path: quality/latency-history.tsv", save_block)
        appended = nightly.split("Append the validated run to the history", 1)[1]
        self.assertIn("previous", appended)
        self.assertIn("appended", appended)
        self.assertIn("temporary.replace(history_path)", appended)


if __name__ == "__main__":
    unittest.main()
