#!/usr/bin/env python3
"""Fixture tests for scenario-map soundness and validated ci: evidence.

Every scenario builds a throwaway repository tree, invokes the real gate
scripts against it and never mutates the working repository.

Usage:
  scenario_map_soundness_test.py [--self-test]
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
CHECK_TRACEABILITY = REPO_ROOT / "cmake" / "check_traceability.py"
RISK = "quality/traceability-risk.tsv"

MARKER = "@" + "scenario"


def annotation_line(comment: str, capability: str, scenario: str) -> str:
    return f"{comment} {MARKER} {capability}#{scenario}\n"


BASE_SPEC = "# spec\n#### Scenario: Success is representable\n"
SECOND_SPEC = "# spec\n#### Scenario: Success is representable\n#### Scenario: Orphan scenario\n"
BASE_CMAKE = (
    "add_executable(nexigen_core_tests core/core_test.cpp)\n"
    "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
)
BASE_TRACEABILITY = "# capability\ttests\tnote\ncore/result\tnexigen_core_tests\t\n"
VALID_RATCHET = (
    "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
    "traceability.scenario\t-\t100.0\t100.0\t-\t-\n"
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

    def base(self, spec: str = BASE_SPEC,
             traceability: str = BASE_TRACEABILITY) -> None:
        self.write("openspec/specs/core/result/spec.md", spec)
        self.write("tests/CMakeLists.txt", BASE_CMAKE)
        self.write("tests/core/core_test.cpp",
                   annotation_line("//", "core/result", "Success is representable") +
                   "void test() {}\n")
        self.write("quality/traceability.tsv", traceability)
        self.write_risk("core/result")

    def write_risk(self, *capabilities: str) -> None:
        lines = ["# capability\ttier\tfloor\treason"]
        lines.extend(f"{capability}\tstandard\t100.0\tfixture reason"
                     for capability in capabilities)
        self.write(RISK, "\n".join(lines) + "\n")


def run_gate(script: Path, root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(script), "--root", str(root), *extra],
        capture_output=True, text=True, timeout=60)


class ScenarioMapSoundnessTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_unresolvable_annotation_source_fails(self) -> None:
        fixture = self.fixture()
        fixture.base(spec=SECOND_SPEC)
        fixture.write("tests/core/orphan.sh",
                      annotation_line("#", "core/result", "Orphan scenario"))
        result = run_gate(GEN_MAP, fixture.root)
        # @scenario quality/definition-of-done#Unresolvable annotation source fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("unresolved", result.stdout)
        self.assertIn("tests/core/orphan.sh:1", result.stdout)

    def test_ambiguous_annotation_owner_fails(self) -> None:
        fixture = self.fixture()
        fixture.base(
            spec="# spec\n#### Scenario: Ambiguous scenario\n",
            traceability="# capability\ttests\tnote\n"
                         "core/result\tnexigen_core_tests,nexigen_core_other_tests\t\n")
        fixture.write("tests/CMakeLists.txt",
                      "add_test(NAME nexigen_core_tests COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/core/shared.sh)\n"
                      "add_test(NAME nexigen_core_other_tests COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/core/shared.sh)\n")
        fixture.write("tests/core/shared.sh",
                      annotation_line("#", "core/result", "Ambiguous scenario"))
        result = run_gate(GEN_MAP, fixture.root)
        # @scenario quality/definition-of-done#Ambiguous annotation owner fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("ambiguous annotation owner", result.stdout)
        self.assertIn("tests/core/shared.sh", result.stdout)
        self.assertIn("nexigen_core_tests", result.stdout)
        self.assertIn("nexigen_core_other_tests", result.stdout)

    def test_duplicate_scenario_annotation_fails(self) -> None:
        fixture = self.fixture()
        fixture.base(
            traceability="# capability\ttests\tnote\n"
                         "core/result\tnexigen_core_tests,nexigen_core_py_test\t\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_test(NAME nexigen_core_py_test COMMAND python3 "
                      "${CMAKE_CURRENT_SOURCE_DIR}/core/second_test.py)\n")
        fixture.write("tests/core/second_test.py",
                      annotation_line("#", "core/result", "Success is representable"))
        result = run_gate(GEN_MAP, fixture.root)
        # @scenario quality/definition-of-done#Duplicate scenario annotation fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("duplicate annotation core/result#Success is representable",
                      result.stdout)
        self.assertIn("tests/core/core_test.cpp", result.stdout)
        self.assertIn("tests/core/second_test.py", result.stdout)

    def test_stale_scenario_map_fails(self) -> None:
        fixture = self.fixture()
        fixture.base()
        fixture.write("quality/ratchet.tsv", VALID_RATCHET)
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        mapping = fixture.root / "quality" / "scenario-map.tsv"
        lines = mapping.read_text(encoding="utf-8").splitlines()
        cells = lines[1].split("\t")
        cells[2] = "nexigen_wrong_tests"
        stale = "\n".join([lines[0], "\t".join(cells), *lines[2:]]) + "\n"
        mapping.write_text(stale, encoding="utf-8")
        result = run_gate(GEN_MAP, fixture.root, "--check")
        # @scenario quality/definition-of-done#Stale scenario map fails
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("stale", result.stdout)
        self.assertIn("1 changed row", result.stdout)
        self.assertEqual(mapping.read_text(encoding="utf-8"), stale)

    def test_critical_unbound_fixture_fails_closed(self) -> None:
        fixture = self.fixture()
        fixture.base(
            spec="# spec\n#### Scenario: Success is representable\n"
                 "#### Scenario: Unbound scenario\n")
        fixture.write(RISK, "# capability\ttier\tfloor\treason\n"
                            "core/result\tcritical\t100.0\tfixture reason\n")
        fixture.write("quality/ratchet.tsv",
                      "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
                      "traceability.scenario\t-\t50.0\t50.0\t-\t-\n"
                      "traceability.scenario\ttier:critical\t100.0\t100.0\t"
                      "2027-12-31\t-\n")
        unbound = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
        self.assertNotEqual(unbound.returncode, 0,
                            unbound.stdout + unbound.stderr)
        self.assertIn("critical capability core/result", unbound.stdout)
        self.assertIn("1 unbound scenario(s)", unbound.stdout)
        fixture.write("tests/core/core_test.cpp",
                      annotation_line("//", "core/result",
                                      "Success is representable") +
                      annotation_line("//", "core/result", "Unbound scenario") +
                      "void test() {}\n")
        fixture.write("quality/ratchet.tsv",
                      "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
                      "traceability.scenario\t-\t100.0\t100.0\t-\t-\n"
                      "traceability.scenario\ttier:critical\t100.0\t100.0\t"
                      "2027-12-31\t-\n")
        bound = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
        self.assertEqual(bound.returncode, 0, bound.stdout + bound.stderr)

    def test_capability_map_omits_scenario_owner_fails(self) -> None:
        fixture = self.fixture()
        fixture.base(
            traceability="# capability\ttests\tnote\ncore/result\tnexigen_other_tests\t\n")
        result = run_gate(GEN_MAP, fixture.root)
        # @scenario quality/definition-of-done#Capability map omits scenario owner
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("core/result", result.stdout)
        self.assertIn("omits owner nexigen_core_tests", result.stdout)

    def _packaging_fixture(self) -> Fixture:
        fixture = self.fixture()
        fixture.write("openspec/specs/packaging/spec.md",
                      "# spec\n#### Scenario: Tools are installed\n")
        fixture.write("tests/CMakeLists.txt",
                      "add_test(NAME nexigen_packaging_tests COMMAND true)\n")
        fixture.write("tests/packaging/smoke_test.sh",
                      annotation_line("#", "packaging", "Tools are installed"))
        fixture.write("quality/traceability.tsv",
                      "# capability\ttests\tnote\n"
                      "packaging\tci:packaging-smoke\t\n")
        fixture.write_risk("packaging")
        return fixture

    def test_ci_evidence_resolves_to_workflow_job_step(self) -> None:
        fixture = self._packaging_fixture()
        fixture.write(
            ".github/workflows/ci.yml",
            "name: CI\n"
            "jobs:\n"
            "  clang:\n"
            "    steps:\n"
            "      - name: Package smoke test\n"
            "        run: ./tests/packaging/smoke_test.sh build/clang\n"
            "  com:\n"
            "    steps:\n"
            "      - name: Package smoke test (COM)\n"
            "        run: |\n"
            "          ./tests/packaging/smoke_test.sh build/com\n")
        fixture.write(
            "quality/ci-evidence.tsv",
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh\n"
            "packaging-smoke\tci.yml\tcom\ttests/packaging/smoke_test.sh\n")
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        mapping = (fixture.root / "quality" / "scenario-map.tsv").read_text(encoding="utf-8")
        self.assertIn("packaging\tTools are installed\tci:packaging-smoke\t"
                      "tests/packaging/smoke_test.sh", mapping)
        traced = run_gate(CHECK_TRACEABILITY, fixture.root)
        # @scenario quality/definition-of-done#CI evidence resolves to a workflow job step
        self.assertEqual(traced.returncode, 0, traced.stdout + traced.stderr)
        self.assertIn("1 capabilities bound", traced.stdout)

    def test_unvalidated_ci_evidence_fails(self) -> None:
        fixture = self._packaging_fixture()
        fixture.write(
            ".github/workflows/ci.yml",
            "jobs:\n"
            "  clang:\n"
            "    steps:\n"
            "      - name: Different script\n"
            "        run: ./tests/packaging/other.sh\n")
        fixture.write(
            "quality/ci-evidence.tsv",
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh\n")
        scenario = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(scenario.returncode, 0, scenario.stdout + scenario.stderr)
        self.assertIn("packaging-smoke", scenario.stdout)
        self.assertIn("ci.yml", scenario.stdout)
        self.assertIn("clang", scenario.stdout)
        traced = run_gate(CHECK_TRACEABILITY, fixture.root)
        # @scenario quality/definition-of-done#Unvalidated CI evidence fails
        self.assertNotEqual(traced.returncode, 0, traced.stdout + traced.stderr)
        self.assertIn("packaging-smoke", traced.stdout)
        self.assertIn("ci.yml", traced.stdout)
        self.assertIn("clang", traced.stdout)


    def test_tool_local_registered_source_binds(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Tool-local scenario\n")
        fixture.write("tests/CMakeLists.txt", "")
        fixture.write("tools/nexigen-demo/CMakeLists.txt",
                      "add_executable(nexigen_demo_cli_tests cli_test.cpp)\n"
                      "add_test(NAME nexigen_demo_cli COMMAND nexigen_demo_cli_tests)\n")
        fixture.write("tools/nexigen-demo/cli_test.cpp",
                      annotation_line("//", "core/result", "Tool-local scenario") +
                      "void test() {}\n")
        fixture.write("quality/traceability.tsv",
                      "# capability\ttests\tnote\ncore/result\tnexigen_demo_cli\t\n")
        fixture.write_risk("core/result")
        result = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        mapping = (fixture.root / "quality" / "scenario-map.tsv").read_text(encoding="utf-8")
        self.assertIn("core/result\tTool-local scenario\tnexigen_demo_cli\t"
                      "tools/nexigen-demo/cli_test.cpp\t1", mapping)
        traced = run_gate(CHECK_TRACEABILITY, fixture.root)
        self.assertEqual(traced.returncode, 0, traced.stdout + traced.stderr)

    def test_tool_local_ambiguous_owner_fails(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Ambiguous tool-local scenario\n")
        fixture.write("tests/CMakeLists.txt", "")
        fixture.write("tools/nexigen-demo/CMakeLists.txt",
                      "add_test(NAME nexigen_demo_a COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n"
                      "add_test(NAME nexigen_demo_b COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n")
        fixture.write("tools/nexigen-demo/shared.sh",
                      annotation_line("#", "core/result", "Ambiguous tool-local scenario"))
        fixture.write("quality/traceability.tsv",
                      "# capability\ttests\tnote\n"
                      "core/result\tnexigen_demo_a,nexigen_demo_b\t\n")
        fixture.write_risk("core/result")
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("ambiguous annotation owner", result.stdout)
        self.assertIn("tools/nexigen-demo/shared.sh", result.stdout)
        self.assertIn("nexigen_demo_a", result.stdout)
        self.assertIn("nexigen_demo_b", result.stdout)

    def test_tool_local_non_test_source_does_not_count(self) -> None:
        fixture = self.fixture()
        fixture.base(
            spec="# spec\n#### Scenario: Success is representable\n"
                 "#### Scenario: Production annotation ignored\n"
                 "#### Scenario: Unregistered annotation ignored\n")
        fixture.write("tools/nexigen-demo/CMakeLists.txt",
                      "add_executable(nexigen_demo main.cpp)\n")
        fixture.write("tools/nexigen-demo/main.cpp",
                      annotation_line("//", "core/result", "Production annotation ignored") +
                      "int main() {}\n")
        fixture.write("tools/nexigen-demo/unregistered.cpp",
                      annotation_line("//", "core/result", "Unregistered annotation ignored"))
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("core/result bound share 33.33% is below floor 100.00%",
                      result.stdout)
        self.assertNotIn("ambiguous annotation owner", result.stdout)
        self.assertNotIn("unresolved annotation source", result.stdout)
        self.assertNotIn("unknown scenario", result.stdout)
        self.assertNotIn("tools/nexigen-demo/main.cpp", result.stdout)
        self.assertNotIn("tools/nexigen-demo/unregistered.cpp", result.stdout)
        self.assertFalse((fixture.root / "quality" / "scenario-map.tsv").exists())


    # @scenario quality/definition-of-done#Declared target is reached
    def test_declared_target_reached_when_every_scenario_is_bound(self) -> None:
        fixture = self.fixture()
        fixture.base()
        fixture.write("quality/ratchet.tsv", VALID_RATCHET)
        result = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("1 bound scenario(s), share 100.00%", result.stdout)
        mapping = (fixture.root / "quality" / "scenario-map.tsv").read_text(
            encoding="utf-8").splitlines()
        rows = [line.split("\t") for line in mapping[1:] if line.strip()]
        per_capability: dict[str, int] = {}
        for row in rows:
            per_capability[row[0]] = per_capability.get(row[0], 0) + 1
        self.assertEqual(per_capability, {"core/result": 1})

    # @scenario quality/definition-of-done#Per-module staged floor falls
    def test_per_module_staged_floor_falls(self) -> None:
        fixture = self.fixture()
        fixture.base(spec="# spec\n#### Scenario: Bound scenario\n"
                          "#### Scenario: Unbound scenario\n")
        fixture.write("tests/core/core_test.cpp",
                      annotation_line("//", "core/result", "Bound scenario") +
                      "void test() {}\n")
        fixture.write("quality/traceability-risk.tsv",
                      "# capability\ttier\tfloor\treason\n"
                      "core/result\tstandard\t50.0\tfixture reason\n")
        fixture.write("quality/ratchet.tsv",
                      "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
                      "traceability.scenario\t-\t50.0\t50.0\t-\t-\n"
                      "traceability.scenario\tcore\t60.0\t60.0\t-\t-\n")
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0,
                         generated.stdout + generated.stderr)
        result = run_gate(GEN_MAP, fixture.root, "--check",
                          "--today", "2026-12-22")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("scenario: bound share 50.00% is below the floor 60.00% "
                      "for module core", result.stdout)

    # @scenario quality/definition-of-done#Duplicate scenario heading fails
    def test_duplicate_scenario_heading_fails(self) -> None:
        fixture = self.fixture()
        fixture.base(spec="# spec\n#### Scenario: Duplicate\n"
                          "#### Scenario: Duplicate\n")
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("scenario: duplicate scenario heading core/result#Duplicate "
                      "(2 occurrences)", result.stdout)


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
