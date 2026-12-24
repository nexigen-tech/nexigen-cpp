#!/usr/bin/env python3
"""Fixture scenarios for the risk-tiered traceability policy (ADR 0091).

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
                   RISK_HEADER + "core/result\tcritical\t50.0\tfixture risk\n"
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
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:critical\t50.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capabilities_below_floor 0", result.stdout)
        self.assertIn("tier:critical 50.00%", result.stdout)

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
            "core/result\tcritical\t50.0\tfixture risk\n"
            "ghost/old\tlow\t0.0\tstale fixture row\n")
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Stale risk row fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("stale risk row for capability ghost/old", result.stdout)

    def test_per_capability_floor_falls(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t50.01\tfixture risk\n")
        result = run_gate(fixture.root)
        # @scenario quality/definition-of-done#Per-capability floor falls
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capability core/result bound share 50.00% is below floor 50.01%",
                      result.stdout)

    def test_critical_capability_misses_scenario(self) -> None:
        fixture = self.fixture()
        result = self.generated_check(fixture, [
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:critical\t50.0\t100.0\t2026-12-21\t-",
        ])
        # @scenario quality/definition-of-done#Critical capability misses a scenario
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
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
                      "(measured 0.00%)", result.stdout)
        self.assertIn("tier:standard target must be below 100.00%", result.stdout)

    def test_standard_or_low_tier_cannot_target_100(self) -> None:
        fixture = self.fixture()
        for tier in ("standard", "low"):
            with self.subTest(tier=tier):
                result = self.generated_check(fixture, [
                    "traceability.scenario\t-\t50.0\t50.0\t-\t-",
                    f"traceability.scenario\ttier:{tier}\t0.0\t100.0\t2027-12-31\t-",
                ])
                # @scenario quality/definition-of-done#Standard or low tier cannot target 100%
                self.assertNotEqual(result.returncode, 0,
                                    result.stdout + result.stderr)
                self.assertIn(f"tier:{tier} target must be below 100.00%",
                              result.stdout)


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
