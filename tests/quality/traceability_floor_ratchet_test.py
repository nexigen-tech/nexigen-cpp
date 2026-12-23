#!/usr/bin/env python3
"""Fixture scenarios for the traceability floor ratchet (ADR 0093).

Every scenario builds a throwaway repository tree and invokes the real ratchet
and scenario-map gates against it; the working repository is never mutated.

Usage:
  traceability_floor_ratchet_test.py [--self-test]
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CHECK_RATCHET = REPO_ROOT / "cmake" / "check_ratchet.py"
GEN_MAP = REPO_ROOT / "cmake" / "gen_scenario_map.py"
MARKER = "@" + "scenario"

RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
RISK_HEADER = "# capability\ttier\tfloor\treason\n"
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

    def base(self, *, ratchet_floor: str = "50.0",
             risk_floor: str = "0.0") -> None:
        self.write("openspec/specs/core/result/spec.md", BASE_SPEC)
        self.write("tests/CMakeLists.txt", BASE_CMAKE)
        self.write("tests/core/core_test.cpp",
                   f"// {MARKER} core/result#Bound scenario\nvoid test() {{}}\n")
        self.write("quality/traceability.tsv", BASE_TRACEABILITY)
        self.ratchet([f"traceability.scenario\t-\t{ratchet_floor}\t{ratchet_floor}\t-\t-"])
        self.risk(f"core/result\tcritical\t{risk_floor}\tfixture risk\n")
        self.ratchet_baseline(
            ["traceability.scenario\t-\t33.79\t33.79\t-\t-"])
        self.risk_baseline(f"core/result\tcritical\t{risk_floor}\tfixture risk\n")

    def ratchet(self, rows: list[str]) -> None:
        self.write("quality/ratchet.tsv",
                   RATCHET_HEADER + "".join(f"{row}\n" for row in rows))

    def ratchet_baseline(self, rows: list[str]) -> None:
        self.write("quality/ratchet-baseline.tsv",
                   RATCHET_HEADER + "".join(f"{row}\n" for row in rows))

    def risk(self, rows: str) -> None:
        self.write("quality/traceability-risk.tsv", RISK_HEADER + rows)

    def risk_baseline(self, rows: str) -> None:
        self.write("quality/traceability-risk-baseline.tsv", RISK_HEADER + rows)


def run_check_ratchet(root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(CHECK_RATCHET), "--root", str(root),
         "--baseline", "quality/ratchet-baseline.tsv",
         "--risk-baseline", "quality/traceability-risk-baseline.tsv", *extra],
        capture_output=True, text=True, timeout=60)


def run_gate(root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(GEN_MAP), "--root", str(root), *extra],
        capture_output=True, text=True, timeout=60)


class TraceabilityFloorRatchetTest(unittest.TestCase):
    def fixture(self, **kwargs: str) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        fixture.base(**kwargs)
        return fixture

    def test_measured_growth_raises_floor(self) -> None:
        fixture = self.fixture()
        fixture.ratchet_baseline(
            ["traceability.scenario\t-\t33.79\t33.79\t-\t-"])
        fixture.ratchet(
            ["traceability.scenario\t-\t50.0\t50.0\t-\t-"])
        raised = run_check_ratchet(fixture.root)
        self.assertEqual(raised.returncode, 0, raised.stdout + raised.stderr)
        self.assertIn("1 gates accepted", raised.stdout)
        fixture.ratchet(
            ["traceability.scenario\t-\t60.0\t60.0\t-\t-"])
        regression = run_gate(fixture.root, "--check", "--today", "2026-12-23")
        # @scenario quality/definition-of-done#Measured growth raises the floor
        self.assertNotEqual(regression.returncode, 0,
                            regression.stdout + regression.stderr)
        self.assertIn("bound share 50.00% is below the floor 60.00%",
                      regression.stdout)

    def test_per_capability_floor_decrease_is_rejected(self) -> None:
        fixture = self.fixture(risk_floor="50.0")
        fixture.risk_baseline("core/result\tcritical\t100.0\tfixture risk\n")
        result = run_check_ratchet(fixture.root)
        # @scenario quality/definition-of-done#Per-capability floor decrease is rejected
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capability core/result", result.stdout)
        self.assertIn("100", result.stdout)
        self.assertIn("50", result.stdout)
        self.assertIn("without an ADR", result.stdout)

    def test_adr_backed_floor_decrease_is_accepted(self) -> None:
        fixture = self.fixture(risk_floor="50.0")
        fixture.risk_baseline("core/result\tcritical\t100.0\tfixture risk\n")
        fixture.risk(
            "core/result\tcritical\t50.0\tfixture risk\t0010-risk-decrease.md\n")
        fixture.write("docs/adr/0010-risk-decrease.md",
                      "# ADR 0010\n\nLowers traceability.risk for capability core/result.\n")
        result = run_check_ratchet(fixture.root)
        # @scenario quality/definition-of-done#ADR-backed floor decrease is accepted
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("1 risk floors accepted", result.stdout)

    def test_removed_risk_row_is_rejected(self) -> None:
        fixture = self.fixture()
        fixture.risk_baseline("core/result\tcritical\t0.0\tfixture risk\n")
        fixture.risk("")
        result = run_check_ratchet(fixture.root)
        # @scenario quality/definition-of-done#Removed risk row is rejected
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("capability core/result", result.stdout)
        self.assertIn("removed risk row", result.stdout)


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
