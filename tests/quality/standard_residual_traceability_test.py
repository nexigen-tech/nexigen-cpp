#!/usr/bin/env python3
"""Closure evidence and fail-closed policy tests for standard residual traceability.

Binds the 20 scenarios of quality/standard-residual-traceability plus the two
quality/definition-of-done scenarios added by close-standard-residual-traceability.
Repository checks prove the 14 baseline residual standard capabilities are closed
at 100 % (250/250 residual, 381/381 total), the closed standard target policy is
recorded, and temporary fixture trees exercise the real gates for every
fail-closed path.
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
RISK = "quality/traceability-risk.tsv"
RATCHET = "quality/ratchet.tsv"
SCENARIO_MAP = "quality/scenario-map.tsv"
TRACEABILITY = "quality/traceability.tsv"
MARKER = "@" + "scenario"
def _change_root() -> Path:
    active = REPO_ROOT / "openspec/changes/close-standard-residual-traceability"
    if active.is_dir():
        return active
    matches = sorted((REPO_ROOT / "openspec/changes/archive").glob(
        "*-close-standard-residual-traceability"))
    return matches[-1] if matches else active


CHANGE = _change_root()

NEW_CAPABILITY = "quality/standard-residual-traceability"
DOD_CAPABILITY = "quality/definition-of-done"
NEW_CAPABILITY_SCENARIOS = 20
NEW_DOD_SCENARIOS = (
    "Residual standard closure remains bound and records closed target",
    "Residual or closed-target regression fails closed",
)

# Baseline residual standard inventory: capability -> (residual, total scenarios).
RESIDUAL = {
    "app/policies": (13, 32),
    "app/settings": (25, 26),
    "logging/composite-logger": (30, 34),
    "logging/config-json": (8, 14),
    "logging/console-logger": (28, 33),
    "logging/com-logger": (25, 37),
    "logging/logger-options": (9, 18),
    "metrics/com-metric-sink": (11, 28),
    "metrics/metrics-daemon": (9, 11),
    "metrics/metrics-settings": (12, 31),
    "metrics/policy-enums": (11, 19),
    "metrics/snapshot-format": (19, 22),
    "tracing/com-trace-sink": (38, 43),
    "tracing/tracing-settings": (12, 33),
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
BASE_CMAKE = (
    "add_executable(nexigen_core_tests core/core_test.cpp)\n"
    "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
)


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
                 capability: str = "core/result",
                 scenarios: tuple[str, ...] = ("Bound scenario",),
                 source: str = "tests/core/core_test.cpp",
                 target: str = "nexigen_core_tests",
                 cmake: str | None = None) -> None:
        self._temp = tempfile.TemporaryDirectory(prefix="standard-residual-")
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
                   RISK_HEADER + f"{capability}\tstandard\t50.0\tfixture risk\n")
        self.write(RATCHET, RATCHET_HEADER)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> None:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def ratchet(self, rows: list[str]) -> None:
        self.write(RATCHET, RATCHET_HEADER + "".join(f"{row}\n" for row in rows))


class StandardResidualTraceabilityTest(unittest.TestCase):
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

    def add_critical_capability(self, fixture: Fixture, risk_row: str) -> None:
        fixture.write("openspec/specs/core/critical/spec.md",
                      "# spec\n#### Scenario: Critical bound\n")
        fixture.write("tests/core/critical_test.cpp",
                      f"// {MARKER} core/critical#Critical bound\nvoid critical_test() {{}}\n")
        fixture.write("tests/CMakeLists.txt",
                      "add_executable(nexigen_core_tests core/core_test.cpp "
                      "core/critical_test.cpp)\n"
                      "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n")
        fixture.write(TRACEABILITY,
                      "# capability\ttests\tnote\n"
                      "core/result\tnexigen_core_tests\t\n"
                      "core/critical\tnexigen_core_tests\t\n")
        fixture.write(RISK, RISK_HEADER + risk_row +
                      "core/critical\tcritical\t100.0\tfixture critical reason\n")

    def assert_assertion_checked_annotations(self) -> None:
        new_spec = spec_path(REPO_ROOT, NEW_CAPABILITY)
        self.assertIsNotNone(new_spec)
        new_headings = headings(new_spec)
        self.assertEqual(len(new_headings), NEW_CAPABILITY_SCENARIOS)
        annotations = annotations_for(REPO_ROOT, NEW_CAPABILITY)
        self.assertEqual(len(annotations), NEW_CAPABILITY_SCENARIOS)
        self.assertEqual({name for name, _source, _line in annotations},
                         set(new_headings))
        for name, source, line in annotations:
            self.assertTrue(name and source.endswith(
                "standard_residual_traceability_test.py"))
            self.assertGreater(line, 0)

    # @scenario quality/standard-residual-traceability#All fourteen residual standard capabilities bind every scenario
    def test_all_fourteen_residual_standard_capabilities_bind_every_scenario(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(len(RESIDUAL), 14)
        total = 0
        for capability, (residual, expected_total) in sorted(RESIDUAL.items()):
            self.assertIn(capability, known)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
            self.assertEqual(risks[capability][0], "standard", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertGreaterEqual(residual, 1)
            total += expected_total
        self.assertEqual(sum(r for r, _n in RESIDUAL.values()), 250)
        self.assertEqual(total, 381)
        _known, _risks, _rows, bounds, totals, _total_scenarios = self.measured_shares()
        standard_bound = bounds.get("tier:standard", 0)
        standard_total = totals["tier:standard"]
        self.assertGreater(standard_total, 0)
        self.assertEqual(standard_bound, standard_total)
        self.assertEqual(truncated_share(standard_bound, standard_total), 100.0)
        self.assertIn(standard_total, (2134, 2154, 2174))

    # @scenario quality/standard-residual-traceability#Baseline residual inventory is completely closed
    def test_baseline_residual_inventory_is_completely_closed(self) -> None:
        known, risks, _rows, bound = self.repository_state()
        for capability, (_residual, expected_total) in sorted(RESIDUAL.items()):
            self.assertIn(capability, known)
            self.assertEqual(risks[capability][0], "standard", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total,
                             capability)
        partially_bound = [
            capability for capability in RESIDUAL
            if len(bound.get(capability, [])) != len(known.get(capability, []))
        ]
        self.assertEqual(partially_bound, [])

    # @scenario quality/standard-residual-traceability#Duplicate or unresolved residual annotation fails
    def test_duplicate_or_unresolved_residual_annotation_fails(self) -> None:
        duplicate = self.fixture(
            capability="app/policies", scenarios=("One", "Two"),
            bindings=("One", "Two"), source="tests/app/policy_test.cpp",
            target="nexigen_app_tests",
            cmake="add_executable(nexigen_app_tests app/policy_test.cpp "
                  "app/second_test.cpp)\n"
                  "add_test(NAME nexigen_app_tests COMMAND nexigen_app_tests)\n",
            risk=RISK_HEADER +
            "app/policies\tstandard\t100.0\tfixture fully bound reason\n")
        duplicate.write("tests/app/second_test.cpp",
                        f"// {MARKER} app/policies#One\nvoid second() {{}}\n")
        result = run_gate(GEN_MAP, duplicate.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("duplicate annotation app/policies#One", result.stdout)
        self.assertIn("tests/app/policy_test.cpp", result.stdout)
        self.assertIn("tests/app/second_test.cpp", result.stdout)

        unresolved = self.fixture(
            capability="app/policies", scenarios=("One", "Two", "Three"),
            bindings=("One", "Two"), source="tests/app/policy_test.cpp",
            target="nexigen_app_tests",
            risk=RISK_HEADER +
            "app/policies\tstandard\t66.66\tfixture partial reason\n")
        unresolved.write("tests/app/bad.cpp",
                         f"// {MARKER} app/policies#Three\nvoid bad() {{}}\n")
        bad = run_gate(GEN_MAP, unresolved.root)
        self.assertNotEqual(bad.returncode, 0, bad.stdout + bad.stderr)
        self.assertIn("unresolved annotation source tests/app/bad.cpp:1", bad.stdout)
        self.assertIn("app/policies#Three", bad.stdout)

    # @scenario quality/standard-residual-traceability#Unbound residual scenario regression fails the ratchet
    def test_unbound_residual_scenario_regression_fails_the_ratchet(self) -> None:
        fixture = self.fixture(
            capability="app/policies", scenarios=("One", "Two"),
            bindings=("One", "Two"), source="tests/app/policy_test.cpp",
            target="nexigen_app_tests",
            risk=RISK_HEADER +
            "app/policies\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\tapp\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        fixture.write("tests/app/policy_test.cpp",
                      f"// {MARKER} app/policies#One\nvoid test() {{}}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0,
                            regressed.stdout + regressed.stderr)
        self.assertIn("capability app/policies bound share 50.00% is below floor 100.00%",
                      regressed.stdout)
        self.assertIn("app/policies", regressed.stdout)
        fixture.write("tests/app/policy_test.cpp",
                      f"// {MARKER} app/policies#One\n"
                      f"// {MARKER} app/policies#Two\nvoid test() {{}}\n")
        fixture.write("openspec/specs/app/policies/spec.md",
                      "# spec\n#### Scenario: One\n#### Scenario: Two\n"
                      "#### Scenario: Added unbound scenario\n")
        added = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(added.returncode, 0, added.stdout + added.stderr)
        self.assertIn("capability app/policies bound share 66.67% is below floor 100.00%",
                      added.stdout)

    # @scenario quality/standard-residual-traceability#Assertion-level audit precedes binding
    def test_assertion_level_audit_precedes_binding(self) -> None:
        adr = REPO_ROOT / "docs/adr/0146-standard-residual-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Closure audit", "assertion", "WHEN/THEN",
                       "existing-test", "focused", "spec drift"):
            self.assertIn(needle.lower(), text.lower(), needle)
        for capability in RESIDUAL:
            self.assertIn(capability, text, capability)
        self.assertIn("no scenario is bound without evidence",
                      text.lower())

    # @scenario quality/standard-residual-traceability#Uncovered scenarios receive focused tests
    def test_uncovered_scenarios_receive_focused_tests(self) -> None:
        adr = REPO_ROOT / "docs/adr/0146-standard-residual-traceability-closure.md"
        text = adr.read_text(encoding="utf-8")
        self.assertIn("focused test", text.lower())
        audit = text.split("Closure audit", 1)[1]
        for capability in RESIDUAL:
            self.assertIn(capability, audit, capability)
        for focused in ("test_snapshot_format_spec_closure",
                        "test_tracing_settings_spec_closure",
                        "test_trace_sink_spec_closure",
                        "test_metrics_settings_spec_closure",
                        "test_app_settings_contract_closure"):
            self.assertIn(focused, text, focused)
        self.assertTrue(
            (REPO_ROOT / "tests/metrics/serialization_test.cpp").is_file())
        self.assertTrue(
            (REPO_ROOT / "tests/tracing/tracing_settings_test.cpp").is_file())

    # @scenario quality/standard-residual-traceability#Test assertions and CTest configuration stay intact
    def test_test_assertions_and_ctest_configuration_stay_intact(self) -> None:
        adr = REPO_ROOT / "docs/adr/0146-standard-residual-traceability-closure.md"
        text = adr.read_text(encoding="utf-8")
        for needle in ("assertion", "skip", "CTest", "timeout", "label"):
            self.assertIn(needle.lower(), text.lower(), needle)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for branch in ("LABELS \"quality\" TIMEOUT 300",
                       "SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 300"):
            self.assertIn(branch, cmake)
        self.assertIn("nexigen_standard_residual_traceability_test", cmake)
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

    # @scenario quality/standard-residual-traceability#Drifted standard specs are corrected explicitly
    def test_drifted_standard_specs_are_corrected_explicitly(self) -> None:
        deltas = {
            "app/settings": ("specs/app/settings/spec.md", "static `from_json`"),
            "logging/logger-options": ("specs/logging/logger-options/spec.md",
                                       "set_spam_protection_config"),
            "metrics/snapshot-format": ("specs/metrics/snapshot-format/spec.md",
                                        "max_name_length"),
            "tracing/tracing-settings": ("specs/tracing/tracing-settings/spec.md",
                                         "NEXIGEN_TRACING_MAX_TRACERS"),
        }
        for capability, (relative, needle) in deltas.items():
            path = CHANGE / relative
            self.assertTrue(path.is_file(), capability)
            text = path.read_text(encoding="utf-8")
            self.assertIn("MODIFIED Requirements", text, capability)
            self.assertIn(needle, text, capability)
            self.assertIn("MODIFIED Requirements", text, capability)
            baseline = git_show(f"openspec/specs/{capability}/spec.md")
            if baseline is not None:
                current = (REPO_ROOT / "openspec/specs" / capability / "spec.md").read_text(
                    encoding="utf-8")
                self.assertEqual(headings_text(current), headings_text(baseline), capability)
        design = (CHANGE / "design.md").read_text(encoding="utf-8")
        for rationale in (
                "static Result `from_json`", "set_spam_protection_config",
                "max_name_length", "NEXIGEN_TRACING_MAX_TRACERS"):
            self.assertIn(rationale, design, rationale)
        corrected = {
            "app/settings": "Hostile JSON leaves settings unchanged",
            "logging/logger-options": "Spam protection JSON round-trips",
            "metrics/snapshot-format": "MetricIdentity names are bounded",
            "tracing/tracing-settings": "Environment overrides the file",
        }
        for capability, scenario in corrected.items():
            annotations = {name for name, _source, _line
                           in annotations_for(REPO_ROOT, capability)}
            self.assertIn(scenario, annotations, capability)

    # @scenario quality/standard-residual-traceability#Closed standard tier accepts target 100
    def test_closed_standard_tier_accepts_target_100(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        checked = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)
        self.assertIn("tier:standard 100.00%", checked.stdout)
        self.assertNotIn("tier:standard target must be below 100.00%", checked.stdout)

    # @scenario quality/standard-residual-traceability#Incomplete standard tier rejects target 100
    def test_incomplete_standard_tier_rejects_target_100(self) -> None:
        fixture = self.fixture(
            scenarios=("One", "Two"), bindings=("One",),
            risk=RISK_HEADER +
            "core/result\tstandard\t50.0\tfixture partial reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t100.0\t2027-12-31\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        rejected = run_gate(GEN_MAP, fixture.root, "--check", "--today", "2026-12-22")
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        self.assertIn("tier:standard target must be below 100.00%", rejected.stdout)
        self.assertIn("standard tier is not closed", rejected.stdout)

    # @scenario quality/standard-residual-traceability#Low tier still rejects target 100
    def test_low_tier_still_rejects_target_100(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tlow\t100.0\tfixture low reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        rejected = run_gate(GEN_MAP, fixture.root, "--check", "--today", "2026-12-22")
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        self.assertIn("tier:low target must be below 100.00%", rejected.stdout)

    # @scenario quality/standard-residual-traceability#Update-floors records closed standard target without disturbing critical
    def test_update_floors_records_closed_standard_target_without_disturbing_critical(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t0.0\tfixture stale reason\n")
        self.add_critical_capability(
            fixture, "core/result\tstandard\t0.0\tfixture stale reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t0.0\t0.0\t-\t-",
            "traceability.scenario\tcore\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
            "traceability.scenario\ttier:standard\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ])
        updated = run_gate(GEN_MAP, fixture.root, "--update-floors",
                           "--today", "2026-12-22")
        self.assertEqual(updated.returncode, 0, updated.stdout + updated.stderr)
        ratchet = scenario_ratchet(fixture.root)
        self.assertEqual(ratchet["tier:standard"], (100.0, 100.0, "-"))
        self.assertEqual(ratchet["tier:critical"], (100.0, 100.0, "2027-12-31"))
        self.assertLess(ratchet["tier:low"][1], 100.0)
        self.assertEqual(ratchet["tier:low"][0], ratchet["tier:low"][1])

    # @scenario quality/standard-residual-traceability#Residual capability floors and reasons are current
    def test_residual_capability_floors_and_reasons_are_current(self) -> None:
        _known, risks, _rows, _bound = self.repository_state()
        for capability, (_residual, expected_total) in sorted(RESIDUAL.items()):
            tier, floor_text, floor, reason = risks[capability]
            self.assertEqual(tier, "standard", capability)
            self.assertEqual(floor_text, "100.0", capability)
            self.assertEqual(floor, 100.0, capability)
            self.assertIn(f"{expected_total}/{expected_total} scenarios bound",
                          reason, capability)
            self.assertIn("ADR 0146", reason, capability)

    # @scenario quality/standard-residual-traceability#Closed standard tier and global/module floors record closure
    def test_closed_standard_tier_and_global_module_floors_record_closure(self) -> None:
        _known, _risks, rows, bounds, totals, total_scenarios = self.measured_shares()
        ratchet = scenario_ratchet(REPO_ROOT)
        self.assertEqual(ratchet["-"][0], truncated_share(len(rows), total_scenarios))
        for scope, (floor, target, date) in ratchet.items():
            if scope == "-":
                bound, total = len(rows), total_scenarios
            elif scope.startswith("tier:"):
                self.assertIn(scope, totals)
                bound, total = bounds.get(scope, 0), totals[scope]
            else:
                self.assertIn(scope, totals)
                bound, total = bounds.get(scope, 0), totals[scope]
            self.assertEqual(floor, truncated_share(bound, total), scope)
            if scope == "tier:critical":
                self.assertEqual((floor, target, date), (100.0, 100.0, "2027-12-31"))
            elif scope == "tier:standard":
                self.assertEqual((floor, target, date), (100.0, 100.0, "-"))
            elif scope == "tier:low":
                self.assertLess(target, 100.0, scope)
                self.assertEqual(target, floor, scope)
            else:
                self.assertEqual(target, floor, scope)

    # @scenario quality/standard-residual-traceability#No existing floor is lowered
    def test_no_existing_floor_is_lowered(self) -> None:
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
            for line in baseline_risk.splitlines():
                if not line.strip() or line.startswith("#"):
                    continue
                cells = line.split("\t")
                cap, floor = cells[0], float(cells[2])
                if cap in current_risk:
                    self.assertGreaterEqual(current_risk[cap][2], floor, cap)

    # @scenario quality/standard-residual-traceability#Update-floors is idempotent on the closed residual state
    def test_update_floors_is_idempotent_on_the_closed_residual_state(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t0.0\tfixture stale reason\n")
        self.add_critical_capability(
            fixture, "core/result\tstandard\t0.0\tfixture stale reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t0.0\t0.0\t-\t-",
            "traceability.scenario\tcore\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
            "traceability.scenario\ttier:standard\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ])
        first = run_gate(GEN_MAP, fixture.root, "--update-floors",
                         "--today", "2026-12-22")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        self.assertIn("updated", first.stdout)
        ratchet_once = (fixture.root / RATCHET).read_bytes()
        risk_once = (fixture.root / RISK).read_bytes()
        second = run_gate(GEN_MAP, fixture.root, "--update-floors",
                          "--today", "2026-12-22")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertIn("updated 0 traceability.scenario row(s) and 0 risk floor row(s)",
                      second.stdout)
        self.assertEqual((fixture.root / RATCHET).read_bytes(), ratchet_once)
        self.assertEqual((fixture.root / RISK).read_bytes(), risk_once)

    # @scenario quality/standard-residual-traceability#Closure fixture checks the repository state
    def test_closure_fixture_checks_the_repository_state(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(sum(r for r, _n in RESIDUAL.values()), 250)
        for capability, (_residual, expected_total) in sorted(RESIDUAL.items()):
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
        self.assert_assertion_checked_annotations()
        dod_names = {name for name, _source, _line
                     in annotations_for(REPO_ROOT, DOD_CAPABILITY)}
        self.assertTrue(set(NEW_DOD_SCENARIOS) <= dod_names)
        if not self.active_change():
            self.assertEqual(len([row for row in rows
                                  if row[0] == NEW_CAPABILITY]), 20)
            self.assertEqual(len([row for row in rows
                                  if row[0] == DOD_CAPABILITY
                                  and row[1] in NEW_DOD_SCENARIOS]), 2)
            self.assertIn(NEW_CAPABILITY, risks)
            self.assertEqual(risks[NEW_CAPABILITY][2], 100.0)
            self.assertIn(NEW_CAPABILITY, traceability_owners(REPO_ROOT))
        self.assertEqual(risks["quality/standard-scenario-traceability"][2], 100.0)

    # @scenario quality/standard-residual-traceability#Closed-target and policy fixtures reject invalid cases
    def test_closed_target_and_policy_fixtures_reject_invalid_cases(self) -> None:
        valid = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        valid.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, valid.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        accepted = run_gate(GEN_MAP, valid.root, "--check")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)

        incomplete = self.fixture(
            scenarios=("One", "Two"), bindings=("One",),
            risk=RISK_HEADER +
            "core/result\tstandard\t50.0\tfixture partial reason\n")
        incomplete.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(run_gate(GEN_MAP, incomplete.root).returncode, 0)
        rejected = run_gate(GEN_MAP, incomplete.root, "--check",
                            "--today", "2026-12-22")
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        self.assertIn("standard tier is not closed", rejected.stdout)

        low = self.fixture(
            risk=RISK_HEADER + "core/result\tlow\t100.0\tfixture low reason\n")
        low.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-",
        ])
        self.assertEqual(run_gate(GEN_MAP, low.root).returncode, 0)
        low_reject = run_gate(GEN_MAP, low.root, "--check", "--today", "2026-12-22")
        self.assertNotEqual(low_reject.returncode, 0,
                            low_reject.stdout + low_reject.stderr)
        self.assertIn("tier:low target must be below 100.00%", low_reject.stdout)

        stale = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t50.0\tfixture stale reason\n")
        stale.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\tcore\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-",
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

        stale.write("quality/ratchet-baseline.tsv",
                    RATCHET_HEADER +
                    "traceability.scenario\t-\t90.0\t90.0\t-\t-\n")
        stale.write("quality/ratchet.tsv",
                    RATCHET_HEADER +
                    "traceability.scenario\t-\t80.0\t80.0\t-\t-\n")
        stale.write("quality/risk-baseline.tsv",
                    RISK_HEADER +
                    "core/result\tstandard\t80.0\tfixture reason\n")
        stale.write("quality/risk.tsv",
                    RISK_HEADER +
                    "core/result\tstandard\t50.0\tfixture reason\n")
        lowered = run_command([
            sys.executable, str(CHECK_RATCHET), "--root", str(stale.root),
            "--baseline", "quality/ratchet-baseline.tsv",
            "--risk-file", "quality/risk.tsv",
            "--risk-baseline", "quality/risk-baseline.tsv",
        ], stale.root)
        self.assertNotEqual(lowered.returncode, 0, lowered.stdout + lowered.stderr)
        self.assertIn("floor decreased", lowered.stdout)
        self.assertIn("traceability.scenario -", lowered.stdout)
        self.assertIn("core/result", lowered.stdout)

    # @scenario quality/standard-residual-traceability#Existing scenario-map and risk self-tests cover the closed-standard rule
    def test_existing_scenario_map_and_risk_self_tests_cover_the_closed_rule(self) -> None:
        self.assert_assertion_checked_annotations()
        commands = [
            [sys.executable, str(GEN_MAP), "--self-test"],
            [sys.executable, str(REPO_ROOT / "tests/quality/traceability_risk_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/traceability_floor_ratchet_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/scenario_map_soundness_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/quality_gates_docs_gate_test.py")],
        ]
        for command in commands:
            result = run_command(command, REPO_ROOT, timeout=240)
            self.assertEqual(result.returncode, 0,
                             f"{command}: {result.stdout}{result.stderr}")

    # @scenario quality/standard-residual-traceability#ADR, docs and quality summary record closure
    def test_adr_docs_and_quality_summary_record_closure(self) -> None:
        adr = REPO_ROOT / "docs/adr/0146-standard-residual-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Accepted", "2027-01-01", "14", "250", "381",
                       "existing-test-first", "spec drift", "Rejected alternatives",
                       "Verification", "0146-standard-residual-traceability-closure.md"):
            self.assertIn(needle.lower(), text.lower(), needle)
        self.assertIn("0146-standard-residual-traceability-closure.md",
                      (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in ("standard residual", "ADR 0146",
                       "standard_residual_traceability_test",
                       "quality-gates-summary"):
            self.assertIn(needle, quality_gates, needle)
        self.assertIn("close-standard-residual-traceability",
                      (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        risks = risk_rows(REPO_ROOT)
        for capability in RESIDUAL:
            self.assertIn("ADR 0146", risks[capability][3], capability)
        result = run_gate(CHECK_QG_DOCS, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        summary = quality_gates.split("quality-gates-summary:begin", 1)[1]
        _known, _risks, rows, _bounds, _totals, total = self.measured_shares()
        self.assertIn(f"| `traceability_bound_total` | "
                      f"{len(rows):,} / {total:,} |".replace(",", " "), summary)
        new_spec = spec_path(REPO_ROOT, NEW_CAPABILITY)
        self.assertIsNotNone(new_spec)
        spec_text = new_spec.read_text(encoding="utf-8")
        self.assertEqual(len(headings_text(spec_text)), 20)
        self.assertEqual(len(re.findall(r"^### Requirement:", spec_text, re.M)), 5)
        dod_specs = [
            REPO_ROOT / "openspec/specs" / DOD_CAPABILITY / "spec.md",
            CHANGE / "specs" / DOD_CAPABILITY / "spec.md",
        ]
        dod_text = "\n".join(path.read_text(encoding="utf-8")
                             for path in dod_specs if path.is_file())
        self.assertIn("Standard residual binding and closed-tier target are complete",
                      dod_text)

    # @scenario quality/definition-of-done#Residual standard closure remains bound and records closed target
    def test_residual_standard_closure_remains_bound_and_records_closed_target(self) -> None:
        known, risks, rows, bound = self.repository_state()
        for capability, (_residual, expected_total) in sorted(RESIDUAL.items()):
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
        _known, _risks, _rows, bounds, totals, total_scenarios = self.measured_shares()
        ratchet = scenario_ratchet(REPO_ROOT)
        self.assertEqual(ratchet["-"][0], truncated_share(len(rows), total_scenarios))
        self.assertEqual(ratchet["tier:critical"], (100.0, 100.0, "2027-12-31"))
        if bounds.get("tier:standard") == totals["tier:standard"]:
            self.assertEqual(ratchet["tier:standard"], (100.0, 100.0, "-"))
        else:
            self.assertLess(ratchet["tier:standard"][1], 100.0)
        self.assert_assertion_checked_annotations()

    # @scenario quality/definition-of-done#Residual or closed-target regression fails closed
    def test_residual_or_closed_target_regression_fails_closed(self) -> None:
        fixture = self.fixture(
            capability="app/policies", scenarios=("One", "Two"),
            bindings=("One", "Two"), source="tests/app/policy_test.cpp",
            target="nexigen_app_tests",
            risk=RISK_HEADER +
            "app/policies\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        accepted = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
        fixture.write("tests/app/policy_test.cpp",
                      f"// {MARKER} app/policies#One\nvoid test() {{}}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0,
                            regressed.stdout + regressed.stderr)
        self.assertIn("app/policies", regressed.stdout)
        self.assertIn("bound share 50.00%", regressed.stdout)
        self.assertIn("floor 100.00%", regressed.stdout)
        fixture.write("tests/app/policy_test.cpp",
                      f"// {MARKER} app/policies#One\n"
                      f"// {MARKER} app/policies#Two\nvoid test() {{}}\n")
        fixture.write(RISK, RISK_HEADER +
                      "app/policies\tstandard\t90.0\tfixture lowered reason\n")
        lowering = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(lowering.returncode, 0,
                            lowering.stdout + lowering.stderr)
        self.assertIn("app/policies", lowering.stdout)
        self.assertIn("stale; raise to truncated measured share 100.00%",
                      lowering.stdout)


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
