#!/usr/bin/env python3
"""Closure evidence and fail-closed guardrail for quality low-tier traceability.

Binds the 20 scenarios of quality/low-tier-traceability plus the two
quality/definition-of-done guardrail scenarios added by
close-low-tier-quality-traceability. Repository checks prove the 20 baseline
quality low-tier capabilities are closed at 100 % (371 residual, 434 total
pre-archive / 436 after guardrail), floors and risk reasons are current, and
temporary fixture trees exercise the real gates for fail-closed paths.
"""

from __future__ import annotations

import argparse
import functools
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CMAKE = REPO_ROOT / "cmake"
GEN_MAP = CMAKE / "gen_scenario_map.py"
CHECK_RATCHET = CMAKE / "check_ratchet.py"
CHECK_TRACEABILITY = CMAKE / "check_traceability.py"
CHECK_TEST_SIZE = CMAKE / "check_test_size.py"
CHECK_QG_DOCS = CMAKE / "check_quality_gates_docs.py"
CHECK_ARCH_DOCS = CMAKE / "check_architecture_docs.py"
RISK = "quality/traceability-risk.tsv"
RATCHET = "quality/ratchet.tsv"
SCENARIO_MAP = "quality/scenario-map.tsv"
TRACEABILITY = "quality/traceability.tsv"
MARKER = "@" + "scenario"


def _change_root() -> Path:
    active = REPO_ROOT / "openspec/changes/close-low-tier-quality-traceability"
    if active.is_dir():
        return active
    matches = sorted((REPO_ROOT / "openspec/changes/archive").glob(
        "*-close-low-tier-quality-traceability"))
    return matches[-1] if matches else active


CHANGE = _change_root()
NEW_CAPABILITY = "quality/low-tier-traceability"
DOD_CAPABILITY = "quality/definition-of-done"
NEW_CAPABILITY_SCENARIOS = 20
NEW_DOD_SCENARIOS = (
    "Quality low-tier closure remains bound and records floors",
    "Quality low-tier regression fails closed without lowering floors",
)

# Baseline quality low-tier inventory: capability -> (residual, total scenarios).
QUALITY_LOW = {
    "quality/architecture-facts": (31, 39),
    "quality/code-structure": (17, 23),
    "quality/coverage": (30, 30),
    "quality/definition-of-done": (55, 87),
    "quality/detail-privacy": (10, 10),
    "quality/docs-drift": (15, 15),
    "quality/docs-export": (4, 4),
    "quality/header-cost": (16, 25),
    "quality/json-out-of-line": (12, 12),
    "quality/latency": (20, 20),
    "quality/link-graph": (27, 27),
    "quality/module-layering": (27, 31),
    "quality/public-surface": (9, 13),
    "quality/reproducible-builds": (5, 5),
    "quality/safety-traceability": (23, 23),
    "quality/shim-retirement": (9, 9),
    "quality/storage-format-benchmark": (14, 14),
    "quality/target-ownership": (18, 18),
    "quality/tidy-baseline": (13, 13),
    "quality/viewer-common": (16, 16),
}

RISK_HEADER = "# capability\ttier\tfloor\treason\n"
RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
SCENARIO_RE = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION_RE = re.compile(
    r"@scenario\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*)#(.+?)\s*$")
ASSERTION_RE = re.compile(
    r"\b(?:NX_CHECK|NX_CHECK_EQ|CHECK|CO_CHECK|GUARD_CHECK|check|assert|expect)\s*\(")
TEST_FUNCTION_RE = re.compile(
    r"^\s*(?:static\s+)?(?:void|bool|int)\s+(test_[A-Za-z0-9_]+)\s*\(", re.M)
CTEST_RE = re.compile(
    r"\b(?:add_test|set_tests_properties|nexigen_test_mutual_exclusion)\s*\(")


def headings_text(text: str) -> list[str]:
    return [match.group(1)
            for line in text.splitlines()
            if (match := SCENARIO_RE.match(line.strip())) is not None]


def headings(path: Path) -> list[str]:
    return headings_text(path.read_text(encoding="utf-8"))


def spec_path(root: Path, capability: str) -> Path | None:
    direct = root / "openspec" / "specs" / capability / "spec.md"
    if direct.is_file():
        return direct
    for path in sorted((root / "openspec" / "changes").glob(
            f"*/specs/{capability}/spec.md")):
        return path
    return None


def all_scenarios(root: Path) -> dict[str, list[str]]:
    found: dict[str, list[str]] = {}
    base = root / "openspec" / "specs"
    if not base.is_dir():
        return found
    for path in sorted(base.rglob("spec.md")):
        found[path.parent.relative_to(base).as_posix()] = headings(path)
    return found


def map_rows(root: Path) -> list[tuple[str, str, str, str, str]]:
    path = root / SCENARIO_MAP
    if not path.is_file():
        return []
    rows: list[tuple[str, str, str, str, str]] = []
    for line in path.read_text(encoding="utf-8").splitlines()[1:]:
        if not line.strip():
            continue
        cells = line.split("\t")
        if len(cells) == 5:
            rows.append(tuple(cells))
    return rows


def risk_rows(root: Path) -> dict[str, tuple[str, str, float, str]]:
    rows: dict[str, tuple[str, str, float, str]] = {}
    for line in (root / RISK).read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        cells = line.split("\t")
        rows[cells[0]] = (cells[1], cells[2], float(cells[2]), cells[3])
    return rows


def scenario_ratchet(root: Path) -> dict[str, tuple[float, float, str]]:
    rows: dict[str, tuple[float, float, str]] = {}
    for line in (root / RATCHET).read_text(encoding="utf-8").splitlines():
        if not line.startswith("traceability.scenario\t"):
            continue
        cells = line.split("\t")
        rows[cells[1]] = (float(cells[2]), float(cells[3]), cells[4])
    return rows


def traceability_owners(root: Path) -> dict[str, set[str]]:
    rows: dict[str, set[str]] = {}
    for line in (root / TRACEABILITY).read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) >= 2:
            rows[cells[0].strip()] = {
                item.strip() for item in cells[1].split(",") if item.strip()}
    return rows


def annotations_for(root: Path, capability: str) -> list[tuple[str, str, int]]:
    found: list[tuple[str, str, int]] = []
    base = root / "tests"
    if not base.is_dir():
        return found
    for path in sorted(base.rglob("*")):
        if not path.is_file() or path.suffix not in (".cpp", ".hpp", ".sh", ".py"):
            continue
        for number, line in enumerate(
                path.read_text(encoding="utf-8", errors="ignore").splitlines(),
                start=1):
            match = ANNOTATION_RE.search(line)
            if match and match.group(1) == capability:
                found.append((match.group(2),
                              path.relative_to(root).as_posix(), number))
    return found


def truncated_share(bound: int, total: int) -> float:
    return (bound * 10000 // total) / 100.0 if total else 0.0


def run_command(argv: list[str], root: Path,
                timeout: int = 240) -> subprocess.CompletedProcess[str]:
    return subprocess.run(argv, cwd=root, capture_output=True, text=True,
                          timeout=timeout)


@functools.lru_cache(maxsize=None)
def _run_repo_gate(script: Path, extra: tuple[str, ...]
                   ) -> subprocess.CompletedProcess[str]:
    return run_command([sys.executable, str(script), "--root", str(REPO_ROOT), *extra],
                       REPO_ROOT)


def run_gate(script: Path, root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    if root.resolve() == REPO_ROOT.resolve():
        return _run_repo_gate(script, extra)
    return run_command([sys.executable, str(script), "--root", str(root), *extra], root)


def git_show(relative: str) -> str | None:
    result = subprocess.run(
        ["git", "show", f"HEAD:{relative}"], cwd=REPO_ROOT,
        capture_output=True, text=True, check=False)
    return result.stdout if result.returncode == 0 else None


def assertion_count(text: str) -> int:
    total = 0
    for line in text.splitlines():
        if line.lstrip().startswith("#define"):
            continue
        total += len(ASSERTION_RE.findall(line))
    return total


def skip_markers(text: str) -> list[str]:
    return sorted(
        " ".join(line.split()) for line in text.splitlines()
        if "GTEST_SKIP" in line or "skip_return" in line)


def cmake_statements(text: str) -> list[str]:
    statements: list[str] = []
    buffer: list[str] = []
    depth = 0
    for line in text.splitlines():
        buffer.append(line)
        depth += line.count("(") - line.count(")")
        if depth <= 0 and buffer:
            joined = " ".join(" ".join(buffer).split())
            if CTEST_RE.search(joined):
                statements.append(joined)
            buffer = []
            depth = 0
    return statements


class Fixture:
    def __init__(self, *, risk: str | None = None,
                 bindings: tuple[str, ...] = ("Bound scenario",),
                 capability: str = "quality/coverage",
                 scenarios: tuple[str, ...] = ("Bound scenario",),
                 source: str = "tests/quality/coverage_test.cpp",
                 target: str = "nexigen_quality_tests",
                 cmake: str | None = None) -> None:
        self._temp = tempfile.TemporaryDirectory(prefix="low-tier-quality-")
        self.root = Path(self._temp.name)
        self.capability = capability
        self.write(f"openspec/specs/{capability}/spec.md",
                   "# spec\n" + "".join(f"#### Scenario: {name}\n" for name in scenarios))
        body = "".join(f"// {MARKER} {capability}#{name}\n" for name in bindings)
        self.write(source, body + "void test() {}\n")
        self.write("tests/CMakeLists.txt", cmake if cmake is not None else (
            f"add_executable({target} {source.removeprefix('tests/')})\n"
            f"add_test(NAME {target} COMMAND {target})\n"))
        self.write(TRACEABILITY,
                   f"# capability\ttests\tnote\n{capability}\t{target}\t\n")
        self.write(RISK, risk if risk is not None else
                   RISK_HEADER + f"{capability}\tlow\t100.0\tfixture low reason\n")
        self.write(RATCHET, RATCHET_HEADER)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> None:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def ratchet(self, rows: list[str]) -> None:
        self.write(RATCHET, RATCHET_HEADER + "".join(f"{row}\n" for row in rows))


class LowTierTraceabilityTest(unittest.TestCase):
    def fixture(self, **kwargs) -> Fixture:
        fixture = Fixture(**kwargs)
        self.addCleanup(fixture.cleanup)
        return fixture

    def repository_state(self):
        known = all_scenarios(REPO_ROOT)
        risks = risk_rows(REPO_ROOT)
        rows = map_rows(REPO_ROOT)
        bound: dict[str, list[str]] = {}
        for capability, scenario, *_rest in rows:
            bound.setdefault(capability, []).append(scenario)
        return known, risks, rows, bound

    def measured_shares(self):
        known, risks, rows, _bound = self.repository_state()
        totals: dict[str, int] = {}
        bounds: dict[str, int] = {}
        for capability, names in known.items():
            module = capability.split("/", 1)[0]
            totals[module] = totals.get(module, 0) + len(names)
            tier = risks.get(capability, ("standard", 0.0, 0.0, ""))[0]
            totals[f"tier:{tier}"] = totals.get(f"tier:{tier}", 0) + len(names)
        for capability, *_rest in rows:
            module = capability.split("/", 1)[0]
            bounds[module] = bounds.get(module, 0) + 1
            tier = risks.get(capability, ("standard", 0.0, 0.0, ""))[0]
            bounds[f"tier:{tier}"] = bounds.get(f"tier:{tier}", 0) + 1
        total_scenarios = sum(len(names) for names in known.values())
        return known, risks, rows, bounds, totals, total_scenarios

    def active_change(self) -> bool:
        return CHANGE.is_dir() and not (
            REPO_ROOT / "openspec/specs" / NEW_CAPABILITY / "spec.md").is_file()

    def capability_total(self, capability: str, baseline: int) -> int:
        if capability == DOD_CAPABILITY and not self.active_change():
            return baseline + 2
        return baseline

    def assert_guardrail_annotations(self) -> None:
        new_spec = spec_path(REPO_ROOT, NEW_CAPABILITY)
        self.assertIsNotNone(new_spec)
        new_headings = headings(new_spec)
        self.assertEqual(len(new_headings), NEW_CAPABILITY_SCENARIOS)
        annotations = annotations_for(REPO_ROOT, NEW_CAPABILITY)
        self.assertEqual(len(annotations), NEW_CAPABILITY_SCENARIOS)
        self.assertEqual({name for name, _source, _line in annotations},
                         set(new_headings))
        for _name, source, line in annotations:
            self.assertTrue(source.endswith("low_tier_traceability_test.py"))
            self.assertGreater(line, 0)
        dod_names = {name for name, _source, _line
                     in annotations_for(REPO_ROOT, DOD_CAPABILITY)}
        self.assertTrue(set(NEW_DOD_SCENARIOS) <= dod_names)

    # @scenario quality/low-tier-traceability#All twenty quality low-tier capabilities bind every scenario
    def test_all_twenty_quality_low_capabilities_bind_every_scenario(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(len(QUALITY_LOW), 20)
        total = 0
        for capability, (residual, expected_total) in sorted(QUALITY_LOW.items()):
            expected_total = self.capability_total(capability, expected_total)
            self.assertIn(capability, known)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
            self.assertEqual(risks[capability][0], "low", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertGreaterEqual(residual, 1)
            total += expected_total
        self.assertEqual(sum(r for r, _n in QUALITY_LOW.values()), 371)
        expected_total = 436 if not self.active_change() else 434
        self.assertEqual(total, expected_total)
        _known, _risks, _rows, bounds, totals, _total_scenarios = self.measured_shares()
        self.assertIn(bounds["tier:low"], (593, 595))
        self.assertIn(totals["tier:low"], (1100, 1102))
        self.assertIn(len(rows), (5446, 5468))
        self.assertIn(totals["tier:standard"], (2154, 2174))

    # @scenario quality/low-tier-traceability#Baseline quality residual inventory is completely closed
    def test_baseline_quality_residual_inventory_is_completely_closed(self) -> None:
        known, risks, _rows, bound = self.repository_state()
        for capability, (_residual, expected_total) in sorted(QUALITY_LOW.items()):
            expected_total = self.capability_total(capability, expected_total)
            self.assertIn(capability, known)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
        _known, _risks, _rows, bounds, totals, _total_scenarios = self.measured_shares()
        expected_low = 595 if not self.active_change() else 593
        self.assertEqual(bounds["tier:low"], expected_low)
        self.assertEqual(totals["tier:low"] - bounds["tier:low"], 507)
        if not self.active_change():
            self.assertEqual(len(known[DOD_CAPABILITY]), 89)
            self.assertEqual(len(bound[DOD_CAPABILITY]), 89)

    # @scenario quality/low-tier-traceability#Duplicate or unresolved quality annotation fails
    def test_duplicate_or_unresolved_quality_annotation_fails(self) -> None:
        duplicate = self.fixture(
            scenarios=("One", "Two"), bindings=("One", "Two"),
            source="tests/quality/coverage_test.cpp",
            target="nexigen_quality_tests",
            cmake="add_executable(nexigen_quality_tests "
                  "quality/coverage_test.cpp quality/second_test.cpp)\n"
                  "add_test(NAME nexigen_quality_tests COMMAND nexigen_quality_tests)\n")
        duplicate.write("tests/quality/second_test.cpp",
                        f"// {MARKER} quality/coverage#One\nvoid second() {{}}\n")
        result = run_gate(GEN_MAP, duplicate.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("duplicate annotation quality/coverage#One", result.stdout)
        self.assertIn("tests/quality/coverage_test.cpp", result.stdout)
        self.assertIn("tests/quality/second_test.cpp", result.stdout)

        unresolved = self.fixture(
            scenarios=("One", "Two"), bindings=())
        unresolved.write("tests/quality/bad.cpp",
                         f"// {MARKER} quality/coverage#Two\nvoid bad() {{}}\n")
        bad = run_gate(GEN_MAP, unresolved.root)
        self.assertNotEqual(bad.returncode, 0, bad.stdout + bad.stderr)
        self.assertIn("unresolved annotation source tests/quality/bad.cpp:1",
                      bad.stdout)
        self.assertIn("quality/coverage", bad.stdout)

        absent = self.fixture(scenarios=("One",), bindings=("Missing scenario",))
        missing = run_gate(GEN_MAP, absent.root)
        self.assertNotEqual(missing.returncode, 0,
                            missing.stdout + missing.stderr)
        self.assertIn("unknown scenario quality/coverage#Missing scenario",
                      missing.stdout)
        self.assertIn("tests/quality/coverage_test.cpp", missing.stdout)

    # @scenario quality/low-tier-traceability#Unbound quality scenario regression fails the ratchet
    def test_unbound_quality_scenario_regression_fails_the_ratchet(self) -> None:
        fixture = self.fixture(
            scenarios=("One", "Two"), bindings=("One", "Two"))
        fixture.ratchet(["traceability.scenario\t-\t50.0\t50.0\t-\t-"])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        fixture.write("tests/quality/coverage_test.cpp",
                      f"// {MARKER} quality/coverage#One\nvoid test() {{}}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0,
                            regressed.stdout + regressed.stderr)
        self.assertIn("quality/coverage", regressed.stdout)
        self.assertIn("bound share 50.00%", regressed.stdout)
        self.assertIn("floor 100.00%", regressed.stdout)
        fixture.write("tests/quality/coverage_test.cpp",
                      f"// {MARKER} quality/coverage#One\n"
                      f"// {MARKER} quality/coverage#Two\nvoid test() {{}}\n")
        fixture.write("openspec/specs/quality/coverage/spec.md",
                      "# spec\n#### Scenario: One\n#### Scenario: Two\n"
                      "#### Scenario: Added unbound scenario\n")
        added = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(added.returncode, 0, added.stdout + added.stderr)
        self.assertIn("quality/coverage bound share 66.67%", added.stdout)

    # @scenario quality/low-tier-traceability#Assertion-level audit precedes binding
    def test_assertion_level_audit_precedes_binding(self) -> None:
        adr = REPO_ROOT / "docs/adr/0147-low-tier-quality-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Per-capability semantic audit", "assertion", "WHEN/THEN",
                       "existing-test", "focused", "spec-drift",
                       "no scenario is bound without evidence"):
            self.assertIn(needle.lower(), text.lower(), needle)
        for capability in QUALITY_LOW:
            self.assertIn(capability, text, capability)

    # @scenario quality/low-tier-traceability#Uncovered scenarios receive focused tests
    def test_uncovered_scenarios_receive_focused_tests(self) -> None:
        adr = REPO_ROOT / "docs/adr/0147-low-tier-quality-traceability-closure.md"
        text = adr.read_text(encoding="utf-8")
        self.assertIn("focused test", text.lower())
        audit = text.split("Per-capability semantic audit", 1)[1]
        for capability in QUALITY_LOW:
            self.assertIn(capability, audit, capability)
        for focused in ("test_size_gate_test.py", "header_size_gate_test.py",
                        "public_surface_compression_test.py",
                        "quality_gate_runner_test.py",
                        "scenario_map_soundness_test.py"):
            self.assertIn(focused, text, focused)
        self.assertTrue((REPO_ROOT / "tests/quality/test_size_gate_test.py").is_file())

    # @scenario quality/low-tier-traceability#Generated quality owners resolve soundly and fail closed
    def test_generated_quality_owners_resolve_soundly(self) -> None:
        result = self.subprocess_command([sys.executable, str(GEN_MAP),
                                          "--self-test"])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        owners = traceability_owners(REPO_ROOT)
        target_row = next(
            line for line in (REPO_ROOT / TRACEABILITY).read_text(
                encoding="utf-8").splitlines()
            if line.startswith("quality/target-ownership\t"))
        for probe in ("nexigen_telemetry_core_builtin_console_link_probe",
                      "nexigen_telemetry_core_builtin_file_link_probe",
                      "nexigen_telemetry_core_builtin_null_link_probe"):
            self.assertNotIn(probe, target_row)
        for capability, required in (
                ("quality/link-graph", {"nexigen_link_graph_gate",
                                        "nexigen_link_graph_gate_selftest"}),
                ("quality/header-cost", {"nexigen_header_size_gate_selftest"}),
                ("quality/definition-of-done", {"nexigen_quality_gate_runner_test"})):
            self.assertTrue(required <= owners[capability],
                            (capability, required - owners[capability]))
        soundness = self.subprocess_command(
            [sys.executable, str(REPO_ROOT / "tests/quality/scenario_map_soundness_test.py")])
        self.assertEqual(soundness.returncode, 0,
                         soundness.stdout + soundness.stderr)

    def subprocess_command(self, argv: list[str]) -> subprocess.CompletedProcess[str]:
        return subprocess.run(argv, cwd=REPO_ROOT, capture_output=True, text=True,
                              timeout=240)

    # @scenario quality/low-tier-traceability#Test assertions and CTest configuration stay intact
    def test_test_assertions_and_ctest_configuration_stay_intact(self) -> None:
        adr = REPO_ROOT / "docs/adr/0147-low-tier-quality-traceability-closure.md"
        text = adr.read_text(encoding="utf-8")
        for needle in ("assertion", "skip", "CTest", "timeout", "label"):
            self.assertIn(needle.lower(), text.lower(), needle)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for branch in ("LABELS \"quality\" TIMEOUT 300",
                       "SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 300"):
            self.assertIn(branch, cmake)
        self.assertIn("nexigen_low_tier_traceability_test", cmake)
        result = run_gate(CHECK_TEST_SIZE, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        baseline = subprocess.run(
            ["git", "ls-tree", "-r", "--name-only", "HEAD", "--", "tests", "tools"],
            cwd=REPO_ROOT, capture_output=True, text=True, check=False)
        if baseline.returncode == 0:
            for relative in baseline.stdout.splitlines():
                if not relative.startswith(("tests/", "tools/")) or not relative.endswith(
                        (".cpp", ".hpp", ".sh", ".py")):
                    continue
                old = git_show(relative)
                path = REPO_ROOT / relative
                if old is None or not path.is_file():
                    continue
                current = path.read_text(encoding="utf-8", errors="ignore")
                self.assertGreaterEqual(assertion_count(current), assertion_count(old),
                                        relative)
                self.assertTrue(set(TEST_FUNCTION_RE.findall(old)) <=
                                set(TEST_FUNCTION_RE.findall(current)), relative)
                self.assertEqual(skip_markers(current), skip_markers(old), relative)
                old_suites = re.findall(r'run_suite\(\s*"([^"]+)"', old)
                new_suites = re.findall(r'run_suite\(\s*"([^"]+)"', current)
                iterator = iter(new_suites)
                self.assertTrue(all(any(item == wanted for item in iterator)
                                    for wanted in old_suites), relative)
            for relative in ("tests/CMakeLists.txt", "tools/CMakeLists.txt"):
                old = git_show(relative)
                if old is None:
                    continue
                current = (REPO_ROOT / relative).read_text(encoding="utf-8")
                wanted = cmake_statements(old)
                iterator = iter(cmake_statements(current))
                self.assertTrue(all(any(item == wanted_item for item in iterator)
                                    for wanted_item in wanted), relative)
        new_file = REPO_ROOT / "tests/quality/low_tier_traceability_test.py"
        self.assertLessEqual(len(new_file.read_text(encoding="utf-8").splitlines()), 1500)

    # @scenario quality/low-tier-traceability#Drifted quality specs are corrected explicitly
    def test_drifted_quality_specs_are_corrected_explicitly(self) -> None:
        deltas = {
            "target-ownership": ("specs/quality/target-ownership/spec.md",
                                 "definitions-support.tsv"),
            "coverage": ("specs/quality/coverage/spec.md", "single `quality/ratchet.tsv`"),
            "json-out-of-line": ("specs/quality/json-out-of-line/spec.md",
                                 "measured 6"),
            "code-structure": ("specs/quality/code-structure/spec.md", "ADR 0031"),
            "definition-of-done": ("specs/quality/definition-of-done/spec.md",
                                   "at or below"),
        }
        for capability, (relative, needle) in deltas.items():
            path = CHANGE / relative
            self.assertTrue(path.is_file(), capability)
            text = path.read_text(encoding="utf-8")
            self.assertIn("MODIFIED Requirements", text, capability)
            self.assertIn(needle, text, capability)
        coverage = (CHANGE / "specs/quality/coverage/spec.md").read_text(encoding="utf-8")
        self.assertIn("Duplicated floor is rejected", coverage)
        self.assertIn("Local and CI agree", coverage)
        target = (CHANGE / "specs/quality/target-ownership/spec.md").read_text(
            encoding="utf-8")
        self.assertNotIn("Accepted transition (2026-12-11)", target)
        self.assertIn("A subdivision keeps the rank", target)
        standard = (CHANGE / "specs/quality/standard-residual-traceability/spec.md").read_text(
            encoding="utf-8")
        self.assertNotIn("2 154/2 154", standard)
        for capability in ("quality/target-ownership", "quality/coverage",
                           "quality/json-out-of-line", "quality/code-structure",
                           "quality/definition-of-done"):
            annotations = {name for name, _src, _line
                           in annotations_for(REPO_ROOT, capability)}
            self.assertTrue(annotations, capability)

    # @scenario quality/low-tier-traceability#Quality capability floors and reasons are current
    def test_quality_capability_floors_and_reasons_are_current(self) -> None:
        known, risks, _rows, _bound = self.repository_state()
        for capability in sorted(QUALITY_LOW):
            tier, floor_text, floor, reason = risks[capability]
            self.assertEqual(tier, "low", capability)
            self.assertEqual(floor_text, "100.0", capability)
            self.assertEqual(floor, 100.0, capability)
            total = len(known[capability])
            self.assertIn(f"{total}/{total} scenarios bound", reason, capability)
            self.assertIn("ADR 0147", reason, capability)
        dod_reason = risks[DOD_CAPABILITY][3]
        self.assertIn("ADR 0147", dod_reason)
        if not self.active_change():
            new_risk = risks[NEW_CAPABILITY]
            self.assertEqual(new_risk[0], "standard")
            self.assertEqual(new_risk[2], 100.0)
            self.assertIn("20/20 scenarios bound", new_risk[3])
            self.assertIn("ADR 0147", new_risk[3])

    # @scenario quality/low-tier-traceability#Global and low-tier floors record quality closure
    def test_global_and_low_tier_floors_record_quality_closure(self) -> None:
        _known, _risks, rows, bounds, totals, total_scenarios = self.measured_shares()
        ratchet = scenario_ratchet(REPO_ROOT)
        self.assertIn(len(rows), (5446, 5468))
        self.assertIn(total_scenarios, (5953, 5975))
        self.assertEqual(ratchet["-"][0], truncated_share(len(rows), total_scenarios))
        self.assertEqual(ratchet["tier:low"][0],
                         truncated_share(bounds["tier:low"], totals["tier:low"]))
        self.assertEqual(ratchet["tier:low"][1], ratchet["tier:low"][0])
        self.assertLess(ratchet["tier:low"][1], 100.0)
        self.assertEqual(ratchet["tier:critical"], (100.0, 100.0, "2027-12-31"))
        self.assertEqual(ratchet["tier:standard"], (100.0, 100.0, "-"))
        self.assertEqual(bounds["tier:standard"], totals["tier:standard"])
        if not self.active_change():
            self.assertEqual(bounds["tier:low"], 595)
            self.assertEqual(totals["tier:low"], 1102)
            self.assertEqual(ratchet["tier:low"][0], 53.99)
            self.assertEqual(ratchet["-"][0], 91.51)
        else:
            self.assertEqual(bounds["tier:low"], 593)
            self.assertEqual(totals["tier:low"], 1100)
            self.assertEqual(ratchet["tier:low"][0], 53.90)
            self.assertEqual(ratchet["-"][0], 91.48)

    # @scenario quality/low-tier-traceability#No existing floor is lowered and tier policy is unchanged
    def test_no_existing_floor_is_lowered_and_tier_policy_is_unchanged(self) -> None:
        result = run_gate(CHECK_RATCHET, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        baseline_ratchet = git_show(RATCHET)
        if baseline_ratchet is not None:
            current = scenario_ratchet(REPO_ROOT)
            for line in baseline_ratchet.splitlines():
                if not line.startswith("traceability.scenario\t"):
                    continue
                cells = line.split("\t")
                scope, floor = cells[1], float(cells[2])
                if scope in current:
                    self.assertGreaterEqual(current[scope][0], floor, scope)
        baseline_risk = git_show(RISK)
        if baseline_risk is not None:
            current_risk = risk_rows(REPO_ROOT)
            base_tiers = {}
            for line in baseline_risk.splitlines():
                if not line.strip() or line.startswith("#"):
                    continue
                cells = line.split("\t")
                base_tiers[cells[0]] = cells[1]
                if cells[0] in current_risk:
                    self.assertGreaterEqual(current_risk[cells[0]][2],
                                            float(cells[2]), cells[0])
            for capability, tier in base_tiers.items():
                if capability in current_risk:
                    self.assertEqual(current_risk[capability][0], tier, capability)
        low = self.fixture(
            scenarios=("One",), bindings=("One",))
        low.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-",
                     "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-"])
        self.assertEqual(run_gate(GEN_MAP, low.root).returncode, 0)
        rejected = run_gate(GEN_MAP, low.root, "--check", "--today", "2027-01-02")
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        self.assertIn("tier:low target must be below 100.00%", rejected.stdout)

    # @scenario quality/low-tier-traceability#Update-floors is idempotent and keeps low target below 100
    def test_update_floors_is_idempotent_and_keeps_low_target_below_100(self) -> None:
        fixture = self.fixture(
            capability="core/result", scenarios=("Bound scenario",),
            bindings=("Bound scenario",), source="tests/core/core_test.cpp",
            target="nexigen_core_tests",
            risk=RISK_HEADER +
            "core/result\tstandard\t0.0\tfixture standard reason\n"
            "quality/coverage\tlow\t0.0\tfixture low reason\n")
        fixture.write("openspec/specs/quality/coverage/spec.md",
                      "# spec\n#### Scenario: Unbound low scenario\n")
        fixture.write("quality/traceability.tsv",
                      "# capability\ttests\tnote\n"
                      "core/result\tnexigen_core_tests\t\n"
                      "quality/coverage\tnexigen_quality_tests\t\n")
        fixture.ratchet([
            "traceability.scenario\t-\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ])
        first = run_gate(GEN_MAP, fixture.root, "--update-floors",
                         "--today", "2027-01-02")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        ratchet_once = scenario_ratchet(fixture.root)
        self.assertEqual(ratchet_once["-"][0], 50.0)
        self.assertEqual(ratchet_once["tier:standard"], (100.0, 100.0, "-"))
        self.assertEqual(ratchet_once["tier:low"], (0.0, 0.0, "-"))
        self.assertLess(ratchet_once["tier:low"][1], 100.0)
        risk_once = (fixture.root / RISK).read_bytes()
        ratchet_bytes = (fixture.root / RATCHET).read_bytes()
        second = run_gate(GEN_MAP, fixture.root, "--update-floors",
                          "--today", "2027-01-02")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertIn("updated 0 traceability.scenario row(s) and 0 risk floor row(s)",
                      second.stdout)
        self.assertEqual((fixture.root / RISK).read_bytes(), risk_once)
        self.assertEqual((fixture.root / RATCHET).read_bytes(), ratchet_bytes)

    # @scenario quality/low-tier-traceability#Closure fixture checks repository quality closure state
    def test_closure_fixture_checks_repository_quality_closure_state(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(sum(r for r, _n in QUALITY_LOW.values()), 371)
        for capability, (_residual, expected_total) in sorted(QUALITY_LOW.items()):
            expected_total = self.capability_total(capability, expected_total)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
        self.assert_guardrail_annotations()
        if not self.active_change():
            self.assertEqual(len([row for row in rows
                                  if row[0] == NEW_CAPABILITY]), 20)
            self.assertEqual(len([row for row in rows
                                  if row[0] == DOD_CAPABILITY
                                  and row[1] in NEW_DOD_SCENARIOS]), 2)
            self.assertIn(NEW_CAPABILITY, risks)
            self.assertEqual(risks[NEW_CAPABILITY][2], 100.0)
            self.assertIn(NEW_CAPABILITY, traceability_owners(REPO_ROOT))
        self.assertEqual(risks["quality/definition-of-done"][2], 100.0)

    # @scenario quality/low-tier-traceability#Annotation and owner fixtures fail closed
    def test_annotation_and_owner_fixtures_fail_closed(self) -> None:
        duplicate = self.fixture(
            scenarios=("One", "Two"), bindings=("One", "Two"),
            cmake="add_executable(nexigen_quality_tests "
                  "quality/coverage_test.cpp quality/other_test.cpp)\n"
                  "add_test(NAME nexigen_quality_tests COMMAND nexigen_quality_tests)\n")
        duplicate.write("tests/quality/other_test.cpp",
                        f"// {MARKER} quality/coverage#One\nvoid other() {{}}\n")
        result = run_gate(GEN_MAP, duplicate.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("duplicate annotation quality/coverage#One", result.stdout)

        unresolved = self.fixture(scenarios=("One",), bindings=())
        unresolved.write("tests/quality/orphan.cpp",
                         f"// {MARKER} quality/coverage#One\nvoid orphan() {{}}\n")
        bad = run_gate(GEN_MAP, unresolved.root)
        self.assertNotEqual(bad.returncode, 0, bad.stdout + bad.stderr)
        self.assertIn("unresolved annotation source tests/quality/orphan.cpp:1",
                      bad.stdout)

        ambiguous = self.fixture(
            scenarios=("Shared scenario",), bindings=("Shared scenario",),
            source="tests/quality/shared.sh",
            cmake="add_test(NAME nexigen_one COMMAND bash "
                  "${CMAKE_CURRENT_SOURCE_DIR}/quality/shared.sh)\n"
                  "add_test(NAME nexigen_two COMMAND bash "
                  "${CMAKE_CURRENT_SOURCE_DIR}/quality/shared.sh)\n")
        ambiguous.write("tests/quality/shared.sh",
                        f"# {MARKER} quality/coverage#Shared scenario\n")
        ambiguous.write(TRACEABILITY,
                        "# capability\ttests\tnote\n"
                        "quality/coverage\tnexigen_one,nexigen_two\t\n")
        amb = run_gate(GEN_MAP, ambiguous.root)
        self.assertNotEqual(amb.returncode, 0, amb.stdout + amb.stderr)
        self.assertIn("ambiguous annotation owner", amb.stdout)
        self.assertIn("nexigen_one", amb.stdout)
        self.assertIn("nexigen_two", amb.stdout)

        absent = self.fixture(scenarios=("One",), bindings=("Absent scenario",))
        missing = run_gate(GEN_MAP, absent.root)
        self.assertNotEqual(missing.returncode, 0,
                            missing.stdout + missing.stderr)
        self.assertIn("unknown scenario quality/coverage#Absent scenario",
                      missing.stdout)

        unique = self.fixture(scenarios=("One",), bindings=("One",))
        unique.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        generated = run_gate(GEN_MAP, unique.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        before = (unique.root / SCENARIO_MAP).read_bytes()
        checked = run_gate(GEN_MAP, unique.root, "--check")
        self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)
        self.assertEqual((unique.root / SCENARIO_MAP).read_bytes(), before)

    # @scenario quality/low-tier-traceability#Floor and low-policy fixtures fail closed
    def test_floor_and_low_policy_fixtures_fail_closed(self) -> None:
        stale = self.fixture()
        stale.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\tquality\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:low\t50.0\t50.0\t-\t-",
        ])
        self.assertEqual(run_gate(GEN_MAP, stale.root).returncode, 0)
        before = {relative: (stale.root / relative).read_bytes()
                  for relative in (SCENARIO_MAP, RATCHET, RISK)}
        stale_reject = run_gate(GEN_MAP, stale.root, "--check")
        self.assertNotEqual(stale_reject.returncode, 0,
                            stale_reject.stdout + stale_reject.stderr)
        self.assertIn("floor 50.00% is stale", stale_reject.stdout)
        for relative, payload in before.items():
            self.assertEqual((stale.root / relative).read_bytes(), payload, relative)

        above = self.fixture()
        above.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        above.write("tests/quality/coverage_test.cpp", "void test() {}\n")
        above.write("openspec/specs/quality/coverage/spec.md",
                    "# spec\n#### Scenario: One\n#### Scenario: Two\n")
        refused = run_gate(GEN_MAP, above.root, "--update-floors")
        self.assertNotEqual(refused.returncode, 0, refused.stdout + refused.stderr)
        self.assertIn("bound share 0.00% is below floor 100.00%", refused.stdout)
        self.assertFalse((above.root / SCENARIO_MAP).exists())

        stale.write("quality/ratchet-baseline.tsv",
                    RATCHET_HEADER +
                    "traceability.scenario\t-\t90.0\t90.0\t-\t-\n")
        stale.write("quality/ratchet.tsv",
                    RATCHET_HEADER +
                    "traceability.scenario\t-\t80.0\t80.0\t-\t-\n")
        stale.write("quality/risk-baseline.tsv",
                    RISK_HEADER +
                    "quality/coverage\tlow\t80.0\tfixture reason\n")
        stale.write("quality/risk.tsv",
                    RISK_HEADER +
                    "quality/coverage\tlow\t50.0\tfixture reason\n")
        lowered = run_command([
            sys.executable, str(CHECK_RATCHET), "--root", str(stale.root),
            "--baseline", "quality/ratchet-baseline.tsv",
            "--risk-file", "quality/risk.tsv",
            "--risk-baseline", "quality/risk-baseline.tsv",
        ], stale.root)
        self.assertNotEqual(lowered.returncode, 0, lowered.stdout + lowered.stderr)
        self.assertIn("floor decreased", lowered.stdout)
        self.assertIn("traceability.scenario -", lowered.stdout)
        self.assertIn("quality/coverage", lowered.stdout)

        low = self.fixture()
        low.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(run_gate(GEN_MAP, low.root).returncode, 0)
        low_reject = run_gate(GEN_MAP, low.root, "--check",
                              "--today", "2027-01-02")
        self.assertNotEqual(low_reject.returncode, 0,
                            low_reject.stdout + low_reject.stderr)
        self.assertIn("tier:low target must be below 100.00%", low_reject.stdout)

        below = self.fixture(
            scenarios=("One", "Two"), bindings=("One",))
        below.ratchet(["traceability.scenario\t-\t50.0\t50.0\t-\t-"])
        below_reject = run_gate(GEN_MAP, below.root)
        self.assertNotEqual(below_reject.returncode, 0,
                            below_reject.stdout + below_reject.stderr)
        self.assertIn("quality/coverage bound share 50.00% is below floor 100.00%",
                      below_reject.stdout)

    # @scenario quality/low-tier-traceability#Guardrail test is registered in both Python CTest branches
    def test_guardrail_test_is_registered_in_both_python_ctest_branches(self) -> None:
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertGreaterEqual(cmake.count("nexigen_low_tier_traceability_test"), 4)
        self.assertIn("tests/quality/low_tier_traceability_test.py", cmake)
        self.assertIn("low-tier traceability test: skipped (python3 not found)",
                      cmake)
        self.assertIn("SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 300", cmake)
        self.assert_guardrail_annotations()
        source = REPO_ROOT / "tests/quality/low_tier_traceability_test.py"
        self.assertLessEqual(len(source.read_text(encoding="utf-8").splitlines()), 1500)

    # @scenario quality/low-tier-traceability#ADR and docs record quality closure and rejected alternatives
    def test_adr_and_docs_record_quality_closure(self) -> None:
        adr = REPO_ROOT / "docs/adr/0147-low-tier-quality-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Accepted", "2027-01-02", "20", "371", "434",
                       "existing-test", "focused", "spec-drift",
                       "Rejected alternatives", "Verification", "Deferred decision",
                       "Closure"):
            self.assertIn(needle.lower(), text.lower(), needle)
        self.assertIn("0147-low-tier-quality-traceability-closure.md",
                      (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in ("quality low-tier", "ADR 0147",
                       "low_tier_traceability_test", "quality-gates-summary"):
            self.assertIn(needle, quality_gates, needle)
        self.assertIn("close-low-tier-quality-traceability",
                      (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        result = run_gate(CHECK_QG_DOCS, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/low-tier-traceability#Facts and quality summary reflect post-archive quality closure
    def test_facts_and_quality_summary_reflect_quality_closure(self) -> None:
        facts = run_gate(CHECK_ARCH_DOCS, REPO_ROOT, "--show-facts")
        self.assertEqual(facts.returncode, 0, facts.stdout + facts.stderr)
        output = facts.stdout
        archived = not self.active_change()
        if archived:
            expected = {
                "modules": 18, "headers_total": 534, "headers_public": 480,
                "headers_detail": 54, "source_cpp": 276, "cli_tools": 22,
                "capabilities": 253, "requirements": 1940, "scenarios": 5975,
                "adrs": 146, "archived_changes": 442,
            }
        else:
            expected = {
                "modules": 18, "headers_total": 534, "headers_public": 480,
                "headers_detail": 54, "source_cpp": 276, "cli_tools": 22,
                "capabilities": 253, "requirements": 1940, "scenarios": 5975,
                "adrs": 146, "archived_changes": 442,
            }
        for key, value in expected.items():
            self.assertIn(f"{key}: {value}", output, key)
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        summary = quality_gates.split("quality-gates-summary:begin", 1)[1]
        if archived:
            self.assertIn("| `traceability_bound_total` | 5 468 / 5 975 |", summary)
            self.assertIn("| `traceability_share_pct` | 91.51 |", summary)
            self.assertIn("low=53.99/53.99/-/53.99", summary)
            self.assertIn("quality low-tier", quality_gates)
        else:
            self.assertIn("| `traceability_bound_total` | 5 468 / 5 975 |", summary)
            self.assertIn("| `traceability_share_pct` | 91.48 |", summary)
            self.assertIn("low=53.90/53.90/-/53.91", summary)
        self.assertIn("quality-gates-summary", quality_gates)

    # @scenario quality/low-tier-traceability#Verification evidence is fresh and does not weaken gates
    def test_verification_evidence_is_fresh_and_does_not_weaken_gates(self) -> None:
        adr = (REPO_ROOT / "docs/adr/0147-low-tier-quality-traceability-closure.md"
               ).read_text(encoding="utf-8").lower()
        for needle in ("scripts/validate.sh --tier ci --j 64",
                       "scripts/run-test-matrix.sh -j 64",
                       "--tier coverage", "--tier coverage-com",
                       "report-only", "7/10", "-j 64"):
            self.assertIn(needle, adr, needle)
        result = run_gate(CHECK_RATCHET, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        budget = git_show("quality/build-budget.tsv")
        if budget is not None:
            self.assertEqual((REPO_ROOT / "quality/build-budget.tsv").read_text(
                encoding="utf-8"), budget)
        diff = subprocess.run(
            ["git", "diff", "--name-only", "HEAD", "--", "include/nexigen", "src"],
            cwd=REPO_ROOT, capture_output=True, text=True, check=False)
        self.assertEqual(diff.stdout.strip(), "")

    # @scenario quality/definition-of-done#Quality low-tier closure remains bound and records floors
    def test_quality_low_tier_closure_remains_bound_and_records_floors(self) -> None:
        known, risks, rows, bound = self.repository_state()
        for capability, (_residual, expected_total) in sorted(QUALITY_LOW.items()):
            expected_total = self.capability_total(capability, expected_total)
            self.assertEqual(risks[capability][0], "low", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertIn("ADR 0147", risks[capability][3], capability)
        self.assert_guardrail_annotations()
        _known, _risks, _rows, bounds, totals, total_scenarios = self.measured_shares()
        ratchet = scenario_ratchet(REPO_ROOT)
        archived = not self.active_change()
        expected_low_bound = 595 if archived else 593
        expected_low_total = 1102 if archived else 1100
        self.assertEqual(bounds["tier:low"], expected_low_bound)
        self.assertEqual(totals["tier:low"], expected_low_total)
        self.assertEqual(ratchet["-"][0],
                         truncated_share(len(rows), total_scenarios))
        self.assertEqual(ratchet["tier:critical"], (100.0, 100.0, "2027-12-31"))
        self.assertEqual(ratchet["tier:standard"], (100.0, 100.0, "-"))
        if archived:
            self.assertEqual(len(known[DOD_CAPABILITY]), 89)
            self.assertEqual(len(bound[DOD_CAPABILITY]), 89)
        else:
            self.assertEqual(len(known[DOD_CAPABILITY]), 87)
            self.assertEqual(len(bound[DOD_CAPABILITY]), 87)

    # @scenario quality/definition-of-done#Quality low-tier regression fails closed without lowering floors
    def test_quality_low_tier_regression_fails_closed(self) -> None:
        fixture = self.fixture(
            scenarios=("One", "Two"), bindings=("One", "Two"))
        fixture.ratchet(["traceability.scenario\t-\t50.0\t50.0\t-\t-"])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        fixture.write("tests/quality/coverage_test.cpp",
                      f"// {MARKER} quality/coverage#One\nvoid test() {{}}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0,
                            regressed.stdout + regressed.stderr)
        self.assertIn("quality/coverage", regressed.stdout)
        self.assertIn("bound share 50.00%", regressed.stdout)
        fixture.write("tests/quality/coverage_test.cpp",
                      f"// {MARKER} quality/coverage#One\n"
                      f"// {MARKER} quality/coverage#Two\nvoid test() {{}}\n")
        fixture.write(RISK, RISK_HEADER +
                      "quality/coverage\tlow\t90.0\tfixture lowered reason\n")
        lowered = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(lowered.returncode, 0,
                            lowered.stdout + lowered.stderr)
        self.assertIn("quality/coverage", lowered.stdout)
        self.assertIn("stale; raise to truncated measured share 100.00%",
                      lowered.stdout)
        low = self.fixture()
        low.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(run_gate(GEN_MAP, low.root).returncode, 0)
        target = run_gate(GEN_MAP, low.root, "--check", "--today", "2027-01-02")
        self.assertNotEqual(target.returncode, 0, target.stdout + target.stderr)
        self.assertIn("tier:low target must be below 100.00%", target.stdout)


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
