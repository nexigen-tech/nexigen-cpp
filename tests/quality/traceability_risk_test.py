#!/usr/bin/env python3
"""Fixture scenarios for the risk-tiered traceability policy (ADR 0091/0128).

Every scenario builds a throwaway repository tree and invokes the real
scenario-map gate against it; the working repository is never mutated.

Usage:
  traceability_risk_test.py [--self-test]
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GEN_MAP = REPO_ROOT / "cmake" / "gen_scenario_map.py"
MARKER = "@" + "scenario"

RISK_HEADER = "# capability\ttier\tfloor\treason\n"
RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
BASE_SPEC = "# spec\n#### Scenario: Bound scenario\n#### Scenario: Unbound scenario\n"
BASE_CMAKE = (
    "add_executable(nexigen_core_tests core/core_test.cpp)\n"
    "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
)
BASE_TRACEABILITY = "# capability\ttests\tnote\ncore/result\tnexigen_core_tests\t\n"
ALL_BOUND = (
    f"// {MARKER} core/result#Bound scenario\n"
    f"// {MARKER} core/result#Unbound scenario\n"
    "void test() {}\n"
)


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def base(self, *, risk: str | None = None) -> None:
        self.write("openspec/specs/core/result/spec.md", BASE_SPEC)
        self.write("tests/CMakeLists.txt", BASE_CMAKE)
        self.write("tests/core/core_test.cpp",
                   f"// {MARKER} core/result#Bound scenario\nvoid test() {{}}\n")
        self.write("quality/traceability.tsv", BASE_TRACEABILITY)
        self.write("quality/traceability-risk.tsv",
                   RISK_HEADER + "core/result\tstandard\t50.0\tfixture risk\n"
                   if risk is None else risk)

    def ratchet(self, rows: list[str]) -> None:
        self.write("quality/ratchet.tsv",
                   RATCHET_HEADER + "".join(f"{row}\n" for row in rows))


def run_gate(root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(GEN_MAP), "--root", str(root), *extra],
        capture_output=True, text=True, timeout=60)


class TraceabilityRiskTest(unittest.TestCase):
    def fixture(self, *, risk: str | None = None) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        fixture.base(risk=risk)
        return fixture

    def generated_check(self, fixture: Fixture, rows: list[str],
                        today: str = "2026-12-22") -> subprocess.CompletedProcess[str]:
        fixture.ratchet(rows)
        written = run_gate(fixture.root)
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        return run_gate(fixture.root, "--check", "--today", today)

    def test_valid_risk_policy_passes(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n")
        fixture.write("tests/core/core_test.cpp", ALL_BOUND)
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capabilities_below_floor 0", result.stdout)
        self.assertIn("tier:critical 100.00%", result.stdout)

    def test_valid_standard_partial_floor_passes(self) -> None:
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-",
        ])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capabilities_below_floor 0", result.stdout)
        self.assertIn("tier:standard 50.00%", result.stdout)

    def test_missing_risk_tier_fails(self) -> None:
        fixture = self.fixture(risk=RISK_HEADER)
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Missing risk tier fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("missing risk tier row for capability core/result", result.stdout)

    def test_unknown_risk_tier_fails(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\turgent\t0.0\tfixture risk\n")
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Unknown risk tier fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capability core/result", result.stdout)
        self.assertIn("unknown tier 'urgent'", result.stdout)

    def test_stale_risk_row_fails(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t50.0\tfixture risk\n"
            "ghost/old\tlow\t0.0\tstale fixture row\n")
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Stale risk row fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("stale risk row for capability ghost/old", result.stdout)

    def test_per_capability_floor_falls(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t50.01\tfixture risk\n")
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Per-capability floor falls
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capability core/result bound share 50.00% is below floor 50.01%",
                      result.stdout)

    def test_critical_floor_below_100_fails_closed(self) -> None:
        for floor in ("99.99", "50.0", "0.0"):
            with self.subTest(floor=floor):
                fixture = self.fixture(
                    risk=RISK_HEADER +
                    f"core/result\tcritical\t{floor}\tfixture risk\n")
                fixture.write("tests/core/core_test.cpp", ALL_BOUND)
                result = run_gate(fixture.root)
                self.assertNotEqual(result.returncode, 0,
                                    result.stdout + result.stderr)
                self.assertIn("capability core/result critical floor must be "
                              "100.00%, got " + f"{float(floor):.2f}%",
                              result.stdout)

    def test_unbound_critical_scenario_fails_immediately(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n")
        result = run_gate(fixture.root, "--today", "2026-12-22")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("critical capability core/result bound share 50.00% has "
                      "1 unbound scenario(s)", result.stdout)

    def test_new_critical_capability_must_start_fully_bound(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t50.0\tfixture risk\n")
        fixture.write("openspec/specs/new/cap/spec.md",
                      "# spec\n#### Scenario: New scenario\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_executable(nexigen_new_tests new/new_test.cpp)\n"
                      "add_test(NAME nexigen_new_tests COMMAND nexigen_new_tests)\n")
        fixture.write("quality/traceability.tsv",
                      BASE_TRACEABILITY + "new/cap\tnexigen_new_tests\t\n")
        fixture.write("quality/traceability-risk.tsv",
                      RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture risk\n"
                      "new/cap\tcritical\t100.0\tfixture risk\n")
        unbound = run_gate(fixture.root)
        self.assertNotEqual(unbound.returncode, 0, unbound.stdout + unbound.stderr)
        self.assertIn("critical capability new/cap bound share 0.00% has "
                      "1 unbound scenario(s)", unbound.stdout)
        fixture.write("tests/new/new_test.cpp",
                      f"// {MARKER} new/cap#New scenario\nvoid test() {{}}\n")
        bound = run_gate(fixture.root)
        self.assertEqual(bound.returncode, 0, bound.stdout + bound.stderr)

    def test_critical_capability_misses_scenario(self) -> None:
        fixture = self.fixture()
        written = run_gate(fixture.root)
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        fixture.write("quality/traceability-risk.tsv",
                      RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n")
        fixture.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2026-12-21\t-",
        ])
        result = run_gate(fixture.root, "--check", "--today", "2026-12-22")
        # @scenario quality/definition-of-done#Critical capability misses a scenario
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("critical capability core/result bound share 50.00% has "
                      "1 unbound scenario(s)", result.stdout)
        self.assertIn("critical capability core/result bound share 50.00% misses "
                      "100.00% target dated 2026-12-21 (1 unbound)", result.stdout)

    def test_dated_target_is_missed(self) -> None:
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t100.0\t2026-12-21\t-",
        ])
        # @scenario quality/definition-of-done#Dated target is missed
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("scope tier:standard: target 100.00% dated 2026-12-21 missed "
                      "(measured 50.00%)", result.stdout)
        self.assertIn("tier:standard target must be below 100.00%", result.stdout)

    def test_incomplete_standard_tier_cannot_target_100(self) -> None:
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t100.0\t2027-12-31\t-",
        ])
        # @scenario quality/definition-of-done#Standard or low tier cannot target 100%
        self.assertNotEqual(result.returncode, 0,
                            result.stdout + result.stderr)
        self.assertIn("tier:standard target must be below 100.00%",
                      result.stdout)
        self.assertIn("standard tier is not closed", result.stdout)
        low_risk = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t50.0\tfixture risk\n")
        low_risk.write("tests/core/core_test.cpp", ALL_BOUND)
        result = self.generated_check(low_risk, [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertNotEqual(result.returncode, 0,
                            result.stdout + result.stderr)
        self.assertIn("tier:standard target must be below 100.00%",
                      result.stdout)
        closed = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t100.0\tfixture reason\n")
        closed.write("tests/core/core_test.cpp", ALL_BOUND)
        closed_result = self.generated_check(closed, [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        self.assertEqual(closed_result.returncode, 0,
                         closed_result.stdout + closed_result.stderr)
        self.assertIn("tier:standard 100.00%", closed_result.stdout)
        self.assertNotIn("tier:standard target must be below 100.00%",
                         closed_result.stdout)

    def test_low_tier_cannot_target_100(self) -> None:
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertNotEqual(result.returncode, 0,
                            result.stdout + result.stderr)
        self.assertIn("tier:low target must be below 100.00%", result.stdout)

    def test_closed_standard_tier_accepts_target_100(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t100.0\tfixture reason\n")
        fixture.write("tests/core/core_test.cpp", ALL_BOUND)
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("tier:standard 100.00%", result.stdout)
        self.assertNotIn("tier:standard target must be below 100.00%",
                         result.stdout)

    def test_standard_full_binding_floor_100_passes(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t100.0\tfixture reason\n")
        fixture.write("tests/core/core_test.cpp", ALL_BOUND)
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
        ])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capabilities_below_floor 0", result.stdout)
        self.assertIn("tier:standard 100.00%", result.stdout)

    # @scenario wire/schema-layout#Traceability binds the moved capability
    def test_wire_schema_layout_is_bound_to_gate_tests(self) -> None:
        traceability = (REPO_ROOT / "quality" / "traceability.tsv").read_text(
            encoding="utf-8")
        rows = [line.split("\t") for line in traceability.splitlines()
                if line.startswith("wire/schema-layout\t")]
        self.assertEqual(len(rows), 1)
        tests = {item.strip() for item in rows[0][1].split(",")}
        self.assertTrue(tests)
        for owner in ("nexigen_wire_tests", "nexigen_hw_can_tests",
                      "nexigen_can_client_tests", "nexigen_synchro_tests",
                      "nexigen_recorder_tests"):
            self.assertIn(owner, tests)
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake" / "check_traceability.py"),
             "--root", str(REPO_ROOT)],
            capture_output=True, text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario wire/schema-layout#Decision and backlog records stay consistent
    def test_wire_schema_decision_and_backlog_records(self) -> None:
        adr = (REPO_ROOT / "docs" / "adr" / "0043-wire-schema-layout.md").read_text(
            encoding="utf-8")
        for needle in ("wire::schema", "recorder", "70 to 69", "ADR 0043",
                       "Accepted", "Consequences"):
            self.assertIn(needle, adr)
        todo = (REPO_ROOT / "TODO.md").read_text(encoding="utf-8")
        self.assertIn("wire-schema", todo)
        self.assertIn("ADR 0043", todo)
        issue = (REPO_ROOT / ".scratch" / "wire-module-followups" / "issues" /
                 "01-recorder-schema-layout-wire-schema.md").read_text(encoding="utf-8")
        self.assertIn("Status: done", issue)
        self.assertIn("wire::schema", issue)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("wire-schema", changelog)
        self.assertIn("ADR 0043", changelog)
        result = subprocess.run(
            ["openspec", "validate", "wire/schema-layout", "--strict"],
            cwd=REPO_ROOT, capture_output=True, text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true")
    _args = parser.parse_args()
    if _args.self_test:
        return 0 if unittest.main(argv=[sys.argv[0]], exit=False).result.wasSuccessful() else 1
    result = unittest.main(exit=False)
    return 0 if result.result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
