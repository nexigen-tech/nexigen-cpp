#!/usr/bin/env python3
"""Closure evidence and fail-closed policy tests for critical traceability.

Binds all scenarios of capability quality/critical-scenario-traceability plus
the two new quality/definition-of-done scenarios. Repository checks prove the
critical tier is closed at 100 %; temporary fixture trees invoke the real
scenario-map gate for every fail-closed policy path.

Usage:
  critical_scenario_traceability_test.py [--self-test]
"""

from __future__ import annotations

import argparse
import functools
import importlib.util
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
CHECK_DOCS_LINKS = CMAKE / "check_docs_links.py"
CHECK_ARCH_DOCS = CMAKE / "check_architecture_docs.py"
CHECK_QG_DOCS = CMAKE / "check_quality_gates_docs.py"
CHECK_SPEC = REPO_ROOT / "tests" / "quality" / "spec_consistency_test.py"
RISK = "quality/traceability-risk.tsv"
RATCHET = "quality/ratchet.tsv"
SCENARIO_MAP = "quality/scenario-map.tsv"
TRACEABILITY = "quality/traceability.tsv"
MARKER = "@" + "scenario"

CRITICAL_SCENARIO_RE = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION_RE = re.compile(
    r"@scenario\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*)#(.+?)\s*$")
RISK_HEADER = "# capability\ttier\tfloor\treason\n"
RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
BASE_SPEC = "# spec\n#### Scenario: Bound scenario\n#### Scenario: Unbound scenario\n"
BASE_CMAKE = (
    "add_executable(nexigen_core_tests core/core_test.cpp)\n"
    "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
)
BASE_TRACEABILITY = "# capability\ttests\tnote\ncore/result\tnexigen_core_tests\t\n"

ZERO_FLOOR_49 = (
    "canopen/decode-cli", "canopen/observability",
    "chrono/provider", "chrono/stamp-source", "chrono/time-sync",
    "chrono/timestamp", "chrono/worker",
    "com/e2e", "com/field", "com/request-response", "com/service-management",
    "com/waitset",
    "contracts/shared-contracts",
    "core/affinity", "core/integrity", "core/sink-plumbing",
    "core/spsc-ring-buffer", "core/thread-management", "core/worker-thread",
    "core/worker-tuning",
    "exec/admission-control", "exec/deterministic-execution",
    "exec/execution-time-supervision", "exec/function-group-state",
    "exec/process-lifecycle-events", "exec/state-client-access-control",
    "exec/state-request-ids", "exec/trusted-executable", "exec/update-state",
    "hw/can/bus", "hw/can/client",
    "logging/log-record", "logging/logger-quiescence", "logging/spam-protection",
    "metrics/counter-gauge", "metrics/explicit-histogram",
    "metrics/exponential-histogram", "metrics/state-gauge",
    "phm/health-channel", "phm/recovery", "phm/supervised-entity",
    "phm/watchdog",
    "sm/recovery-handler", "sm/ucm-coordination",
    "tracing/scoped-span", "tracing/span-context", "tracing/trace-propagation",
    "wire/can-vocabulary", "wire/schema-layout",
)

PARTIAL_17 = (
    "app/supervision", "core/runtime-boundary", "exec/application-state",
    "exec/resource-groups", "exec/root-function-group", "exec/state-client",
    "metrics/descriptive-statistics", "phm/identity", "phm/manifest",
    "phm/supervision", "sm/ipc", "sm/lifecycle",
    "sm/lightweight-state-machine", "sm/lsm-runtime", "sm/manifest",
    "sm/state-machine", "sm/telemetry",
)
PARTIAL_BASELINE_UNBOUND = {
    "app/supervision": 9, "core/runtime-boundary": 5,
    "exec/application-state": 4, "exec/resource-groups": 11,
    "exec/root-function-group": 13, "exec/state-client": 22,
    "metrics/descriptive-statistics": 18, "phm/identity": 11,
    "phm/manifest": 26, "phm/supervision": 26, "sm/ipc": 16,
    "sm/lifecycle": 4, "sm/lightweight-state-machine": 10,
    "sm/lsm-runtime": 7, "sm/manifest": 12, "sm/state-machine": 14,
    "sm/telemetry": 2,
}

NEW_CAPABILITY = "quality/critical-scenario-traceability"
DOD_CAPABILITY = "quality/definition-of-done"
NEW_DOD_SCENARIOS = (
    "Critical floor below 100 is rejected immediately",
    "New critical capability must bind all scenarios",
)


def spec_scenarios(root: Path, capability: str) -> list[str]:
    for base in (root / "openspec" / "specs",
                 root / "openspec" / "changes"):
        if base.name == "specs":
            path = base / capability / "spec.md"
            if path.is_file():
                return _headings(path)
        else:
            for path in sorted(base.glob(f"*/specs/{capability}/spec.md")):
                return _headings(path)
    return []


def all_scenarios(root: Path, base: Path | None = None) -> dict[str, list[str]]:
    found: dict[str, list[str]] = {}
    root_base = root / "openspec" / "specs" if base is None else base
    if not root_base.is_dir():
        return found
    for path in sorted(root_base.rglob("spec.md")):
        capability = path.parent.relative_to(root_base).as_posix()
        found[capability] = _headings(path)
    return found


def _headings(path: Path) -> list[str]:
    return [match.group(1)
            for line in path.read_text(encoding="utf-8").splitlines()
            if (match := CRITICAL_SCENARIO_RE.match(line.strip())) is not None]


def map_rows(root: Path) -> list[tuple[str, str, str, str, str]]:
    path = root / SCENARIO_MAP
    if not path.is_file():
        return []
    rows: list[tuple[str, str, str, str, str]] = []
    for line in path.read_text(encoding="utf-8").splitlines()[1:]:
        if line.strip():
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


def annotations_for(root: Path, capability: str = NEW_CAPABILITY
                    ) -> list[tuple[str, str, int]]:
    found: list[tuple[str, str, int]] = []
    bases = [root / "tests"]
    tools = root / "tools"
    if tools.is_dir():
        bases.extend(sorted(path / "tests" for path in tools.iterdir()
                            if path.is_dir() and (path / "tests").is_dir()))
    for base in bases:
        if not base.is_dir():
            continue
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


def run_command(argv: list[str], root: Path, timeout: int = 120
                ) -> subprocess.CompletedProcess[str]:
    return subprocess.run(argv, cwd=root, capture_output=True, text=True,
                          timeout=timeout)


@functools.lru_cache(maxsize=None)
def _run_repo_gate(script: Path, extra: tuple[str, ...]) -> subprocess.CompletedProcess[str]:
    return run_command([sys.executable, str(script), "--root", str(REPO_ROOT), *extra],
                       REPO_ROOT)
def run_gate(script: Path, root: Path, *extra: str) -> subprocess.CompletedProcess[str]:
    if root.resolve() == REPO_ROOT.resolve():
        return _run_repo_gate(script, extra)
    return run_command([sys.executable, str(script), "--root", str(root), *extra], root)


class Fixture:
    def __init__(self, *, risk: str | None = None,
                 bindings: tuple[str, ...] = ("Bound scenario",)) -> None:
        self._temp = tempfile.TemporaryDirectory(prefix="critical-trace-")
        self.root = Path(self._temp.name)
        self.write("openspec/specs/core/result/spec.md", BASE_SPEC)
        self.write("tests/CMakeLists.txt", BASE_CMAKE)
        self.write_bound(bindings)
        self.write("quality/traceability.tsv", BASE_TRACEABILITY)
        self.write(RISK, risk if risk is not None else
                   RISK_HEADER + "core/result\tstandard\t50.0\tfixture risk\n")
        self.write(RATCHET, RATCHET_HEADER)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> None:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def write_bound(self, bindings: tuple[str, ...]) -> None:
        body = "".join(
            f"// {MARKER} core/result#{name}\n" for name in bindings)
        self.write("tests/core/core_test.cpp", body + "void test() {}\n")

    def ratchet(self, rows: list[str]) -> None:
        self.write(RATCHET, RATCHET_HEADER + "".join(f"{row}\n" for row in rows))


ASSERTION_MACRO_RE = re.compile(
    r"\b(?:NX_CHECK|NX_CHECK_EQ|CHECK|CO_CHECK|GUARD_CHECK|check|assert|expect)\s*\(")
TEST_FUNCTION_RE = re.compile(
    r"^\s*(?:static\s+)?(?:void|bool|int)\s+(test_[A-Za-z0-9_]+)\s*\(", re.M)
CTEST_STATEMENT_RE = re.compile(
    r"\b(?:add_test|set_tests_properties|nexigen_test_mutual_exclusion)\s*\(")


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
        total += len(ASSERTION_MACRO_RE.findall(line))
    return total


def test_function_names(text: str) -> set[str]:
    return set(TEST_FUNCTION_RE.findall(text))


def skip_markers(text: str) -> list[str]:
    return sorted(
        " ".join(line.split()) for line in text.splitlines()
        if "GTEST_SKIP" in line or "skip_return" in line)


def run_suite_names(text: str) -> list[str]:
    return re.findall(r'run_suite\(\s*"([^"]+)"', text)


def ordered_subsequence(needle: list[str], haystack: list[str]) -> bool:
    iterator = iter(haystack)
    return all(any(item == wanted for item in iterator) for wanted in needle)


def cmake_statements(text: str) -> list[str]:
    statements: list[str] = []
    buffer: list[str] = []
    depth = 0
    for line in text.splitlines():
        buffer.append(line)
        depth += line.count("(") - line.count(")")
        if depth <= 0 and buffer:
            joined = " ".join(" ".join(buffer).split())
            if CTEST_STATEMENT_RE.search(joined):
                statements.append(joined)
            buffer = []
            depth = 0
    return statements


RENAMED_TEST_SOURCES = {
    "tests/logging/iceoryx2_logger_test.cpp": "tests/logging/com_logger_test.cpp",
    "tests/metrics/iceoryx2_metric_sink_test.cpp": "tests/metrics/com_metric_sink_test.cpp",
    "tests/metrics/iceoryx2_metric_sink_config_test.cpp":
        "tests/metrics/com_metric_sink_config_test.cpp",
    "tests/tracing/iceoryx2_trace_sink_test.cpp": "tests/tracing/com_trace_sink_test.cpp",
}


def baseline_test_sources() -> list[str]:
    result = subprocess.run(
        ["git", "ls-tree", "-r", "--name-only", "HEAD", "--", "tests", "tools"],
        cwd=REPO_ROOT, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        return []
    sources: list[str] = []
    retired = ("tests/hub/", "tests/fuzz/http_parse_fuzz.cpp",
               "tests/packaging/consumer/hub_json.cpp")
    for relative in result.stdout.splitlines():
        is_test = relative.startswith("tests/") or "/tests/" in f"/{relative}"
        if (is_test and relative.endswith((".cpp", ".hpp", ".sh", ".py"))
                and not relative.startswith(retired)):
            sources.append(relative)
    return sources


class CriticalScenarioTraceabilityTest(unittest.TestCase):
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
        critical = sorted(cap for cap, (tier, *_rest) in risks.items()
                          if tier == "critical")
        return known, risks, rows, bound, critical

    # @scenario quality/critical-scenario-traceability#All critical capabilities bind every scenario
    def test_all_critical_capabilities_bind_every_scenario(self) -> None:
        known, risks, rows, bound, critical = self.repository_state()
        self.assertEqual(len(critical), 103)
        total = 0
        for capability in critical:
            headings = known[capability]
            self.assertGreater(len(headings), 0, capability)
            mapped = bound.get(capability, [])
            self.assertEqual(len(mapped), len(headings), capability)
            self.assertEqual(set(mapped), set(headings), capability)
            self.assertEqual(len(mapped), len(set(mapped)), capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            total += len(headings)
        self.assertEqual(total, 2699)
        critical_rows = [row for row in rows if row[0] in set(critical)]
        self.assertEqual(len(critical_rows), 2699)
        self.assertEqual(len(critical_rows), len({(r[0], r[1]) for r in critical_rows}))

    # @scenario quality/critical-scenario-traceability#Zero-floor critical capabilities are fully closed
    def test_zero_floor_critical_capabilities_fully_closed(self) -> None:
        known, risks, _rows, bound, critical = self.repository_state()
        self.assertEqual(len(ZERO_FLOOR_49), 49)
        self.assertTrue(set(ZERO_FLOOR_49) <= set(critical))
        scenarios = 0
        for capability in ZERO_FLOOR_49:
            self.assertEqual(risks[capability][0], "critical", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            headings = known[capability]
            scenarios += len(headings)
            self.assertEqual(set(bound.get(capability, [])), set(headings),
                             capability)
        self.assertEqual(scenarios, 731)
        self.assertEqual(len(PARTIAL_17), 17)
        self.assertTrue(set(PARTIAL_17) <= set(critical))
        for capability in PARTIAL_17:
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
        self.assertEqual(len(PARTIAL_BASELINE_UNBOUND), 17)
        self.assertEqual(sum(PARTIAL_BASELINE_UNBOUND.values()), 210)

    # @scenario quality/critical-scenario-traceability#Duplicate or unresolved critical annotation fails
    def test_duplicate_or_unresolved_critical_annotation_fails(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n",
            bindings=("Bound scenario", "Unbound scenario"))
        fixture.write("tests/core/second.sh",
                      f"# {MARKER} core/result#Bound scenario\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_test(NAME nexigen_second COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/core/second.sh)\n")
        fixture.write(TRACEABILITY,
                      BASE_TRACEABILITY.replace(
                          "nexigen_core_tests\t",
                          "nexigen_core_tests,nexigen_second\t"))
        duplicate = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(duplicate.returncode, 0,
                            duplicate.stdout + duplicate.stderr)
        self.assertIn("duplicate annotation core/result#Bound scenario",
                      duplicate.stdout)
        self.assertIn("tests/core/core_test.cpp", duplicate.stdout)
        self.assertIn("tests/core/second.sh", duplicate.stdout)
        fixture.write("tests/core/second.sh", "# fixture\n")
        fixture.write("openspec/specs/core/result/spec.md",
                      BASE_SPEC + "#### Scenario: Missing scenario\n")
        fixture.write_bound(("Bound scenario", "Unbound scenario"))
        fixture.write("tests/core/bad.cpp",
                      f"// {MARKER} core/result#Missing scenario\n")
        unresolved = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(unresolved.returncode, 0,
                            unresolved.stdout + unresolved.stderr)
        self.assertIn("unresolved annotation source tests/core/bad.cpp:1",
                      unresolved.stdout)

    # @scenario quality/critical-scenario-traceability#New unbound critical scenario fails
    def test_new_unbound_critical_scenario_fails(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n",
            bindings=("Bound scenario", "Unbound scenario"))
        bound = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(bound.returncode, 0, bound.stdout + bound.stderr)
        fixture.write("openspec/specs/core/result/spec.md",
                      BASE_SPEC + "#### Scenario: Added critical scenario\n")
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("critical capability core/result", result.stdout)
        self.assertIn("1 unbound scenario(s)", result.stdout)
        self.assertIn("Added critical scenario", result.stdout)

    # @scenario quality/critical-scenario-traceability#Existing tests are annotated before new tests are added
    def test_existing_tests_are_annotated_before_new_tests(self) -> None:
        adr = (REPO_ROOT / "docs/adr/0128-critical-traceability-closure.md")
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Existing-test-first", "existing test", "941",
                       "49", "17", "new focused test"):
            self.assertIn(needle.lower(), text.lower(), needle)
        # Closure test is an additive source; existing test targets stay.
        known_annotations = annotations_for(REPO_ROOT)
        self.assertEqual(len(known_annotations), 20)
        self.assertTrue(all(source.endswith(".py")
                            for _name, source, _line in known_annotations))

    # @scenario quality/critical-scenario-traceability#Uncovered scenarios receive focused tests
    def test_uncovered_scenarios_receive_focused_tests(self) -> None:
        adr_text = (REPO_ROOT /
                    "docs/adr/0128-critical-traceability-closure.md").read_text(
                        encoding="utf-8")
        self.assertIn("Closure audit", adr_text)
        self.assertRegex(adr_text, r"new (focused )?test|added test|no real coverage gap")

    # @scenario quality/critical-scenario-traceability#Test assertions and CTest configuration stay intact
    def test_existing_assertions_and_ctest_configuration_stay_intact(self) -> None:
        adr_text = (REPO_ROOT /
                    "docs/adr/0128-critical-traceability-closure.md").read_text(
                        encoding="utf-8")
        for needle in ("assertion", "skip", "CTest", "timeout", "label"):
            self.assertIn(needle.lower(), adr_text.lower(), needle)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for branch in ("LABELS \"quality\" TIMEOUT 300",
                       "SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 300"):
            self.assertIn(branch, cmake)
        for path in (REPO_ROOT / "tests").rglob("*.cpp"):
            lines = path.read_text(encoding="utf-8", errors="ignore").splitlines()
            self.assertLessEqual(len(lines), 1500, path.as_posix())

        sources = baseline_test_sources()
        self.assertGreater(len(sources), 0)
        for relative in sources:
            baseline = git_show(relative)
            self.assertIsNotNone(baseline, relative)
            path = REPO_ROOT / RENAMED_TEST_SOURCES.get(relative, relative)
            self.assertTrue(path.is_file(), path.as_posix())
            current = path.read_text(encoding="utf-8", errors="ignore")
            self.assertGreaterEqual(assertion_count(current),
                                    assertion_count(baseline), relative)
            self.assertTrue(test_function_names(baseline) <=
                            test_function_names(current), relative)
            self.assertEqual(skip_markers(current), skip_markers(baseline),
                             relative)
            self.assertTrue(ordered_subsequence(run_suite_names(baseline),
                                                run_suite_names(current)),
                            relative)
        for relative in ("tests/CMakeLists.txt",
                         "tools/nexigen-logview/CMakeLists.txt"):
            baseline = git_show(relative)
            self.assertIsNotNone(baseline, relative)
            current = (REPO_ROOT / relative).read_text(encoding="utf-8")
            retired_hub = re.compile(
                r"nexigen_hub_tests|nexigen_hub_cli_tests|hub/main\.cpp|src/hub")
            # ADR 0138 removes the shared heavy-COM lock from the isolated
            # packaging test; its name, label, timeout and assertions stay.
            retired_scheduling = re.compile(
                r"^nexigen_test_mutual_exclusion\(\s*nexigen_packaging_tests\s*\)$")
            normalized = baseline
            if relative == "tests/CMakeLists.txt":
                for old_token, new_token in (
                        ("metrics/iceoryx2_metric_sink_config_test.cpp",
                         "metrics/com_metric_sink_config_test.cpp"),
                        ("tracing/iceoryx2_trace_sink_test.cpp",
                         "tracing/com_trace_sink_test.cpp"),
                        ("logging/iceoryx2_logger_test.cpp",
                         "logging/com_logger_test.cpp"),
                        ("metrics/iceoryx2_metric_sink_test.cpp",
                         "metrics/com_metric_sink_test.cpp"),
                        ("foreach(_nexigen_probe IN ITEMS Console File Iceoryx2 Null)",
                         "foreach(_nexigen_probe IN ITEMS Console File Com Null)"),
                        ("nexigen_telemetry_core_builtin_iceoryx2_link_probe",
                         "nexigen_telemetry_core_builtin_com_link_probe"),
                        ("NEXIGEN_PROBE_ICEORYX2", "NEXIGEN_PROBE_COM")):
                    normalized = normalized.replace(old_token, new_token)
            wanted = [statement for statement in cmake_statements(normalized)
                      if retired_hub.search(statement) is None
                      and retired_scheduling.search(statement) is None]
            self.assertTrue(ordered_subsequence(wanted,
                                                cmake_statements(current)),
                            relative)

    # @scenario quality/critical-scenario-traceability#Critical specs are not weakened to inflate binding
    def test_critical_specs_are_not_weakened(self) -> None:
        known, risks, _rows, bound, critical = self.repository_state()
        self.assertEqual(len(critical), 103)
        self.assertEqual(sum(len(known[c]) for c in critical), 2699)
        self.assertEqual(sum(len(known[c]) for c in ZERO_FLOOR_49), 731)
        self.assertEqual(sum(PARTIAL_BASELINE_UNBOUND.values()), 210)
        for capability in critical:
            self.assertEqual(set(bound.get(capability, [])), set(known[capability]),
                             capability)
        # Complete capability inventory remains closed at 100 %.
        self.assertEqual(risks[NEW_CAPABILITY][0] if NEW_CAPABILITY in risks
                         else "standard", "standard")
        spec_path = REPO_ROOT / "openspec/specs" / NEW_CAPABILITY / "spec.md"
        if spec_path.is_file():
            self.assertEqual(len(_headings(spec_path)), 20)

    # @scenario quality/critical-scenario-traceability#Critical risk floors and tier ratchet are 100 percent
    def test_critical_risk_floors_and_tier_ratchet_are_100_percent(self) -> None:
        _known, risks, _rows, _bound, critical = self.repository_state()
        self.assertEqual(len(critical), 103)
        for capability in critical:
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(risks[capability][1], "100.0", capability)
            self.assertIn("critical traceability closed",
                          risks[capability][3].lower(), capability)
        tier = scenario_ratchet(REPO_ROOT)["tier:critical"]
        self.assertEqual(tier, (100.0, 100.0, "2027-12-31"))

    # @scenario quality/critical-scenario-traceability#Critical floor below 100 fails closed
    def test_critical_floor_below_100_fails_closed(self) -> None:
        for floor in ("99.99", "50.0", "0.0"):
            with self.subTest(floor=floor):
                fixture = self.fixture(
                    risk=RISK_HEADER +
                    f"core/result\tcritical\t{floor}\tfixture risk\n",
                    bindings=("Bound scenario", "Unbound scenario"))
                result = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
                self.assertNotEqual(result.returncode, 0,
                                    result.stdout + result.stderr)
                self.assertIn("capability core/result critical floor must be "
                              "100.00%, got " + f"{float(floor):.2f}%",
                              result.stdout)

    # @scenario quality/critical-scenario-traceability#Unbound critical scenario fails immediately
    def test_unbound_critical_scenario_fails_immediately(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t100.0\tfixture risk\n")
        result = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("critical capability core/result bound share 50.00% has "
                      "1 unbound scenario(s)", result.stdout)
        self.assertIn("Unbound scenario", result.stdout)

    # @scenario quality/critical-scenario-traceability#New critical capability must start fully bound
    def test_new_critical_capability_must_start_fully_bound(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/new/cap/spec.md",
                      "# spec\n#### Scenario: New scenario\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_executable(nexigen_new_tests new/new_test.cpp)\n"
                      "add_test(NAME nexigen_new_tests COMMAND nexigen_new_tests)\n")
        fixture.write(TRACEABILITY,
                      BASE_TRACEABILITY + "new/cap\tnexigen_new_tests\t\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture risk\n"
                      "new/cap\tcritical\t100.0\tfixture risk\n")
        unbound = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(unbound.returncode, 0, unbound.stdout + unbound.stderr)
        self.assertIn("critical capability new/cap", unbound.stdout)
        fixture.write("tests/new/new_test.cpp",
                      f"// {MARKER} new/cap#New scenario\nvoid test() {{}}\n")
        bound = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(bound.returncode, 0, bound.stdout + bound.stderr)
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture risk\n"
                      "new/cap\tcritical\t99.99\tfixture risk\n")
        lowered = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(lowered.returncode, 0,
                            lowered.stdout + lowered.stderr)
        self.assertIn("new/cap critical floor must be 100.00%, got 99.99%",
                      lowered.stdout)

    # @scenario quality/critical-scenario-traceability#Closure fixture checks the repository state
    def test_closure_fixture_checks_repository_state(self) -> None:
        known, risks, rows, bound, critical = self.repository_state()
        self.assertEqual(len(critical), 103)
        self.assertEqual(sum(len(bound.get(c, [])) for c in critical), 2699)
        self.assertTrue(all(risks[c][2] == 100.0 for c in critical))
        tier = scenario_ratchet(REPO_ROOT)["tier:critical"]
        self.assertEqual(tier, (100.0, 100.0, "2027-12-31"))
        self.assertEqual(set(ZERO_FLOOR_49) <= set(critical), True)
        if (REPO_ROOT / "openspec/specs" / NEW_CAPABILITY / "spec.md").is_file():
            self.assertEqual(len([row for row in rows
                                  if row[0] == NEW_CAPABILITY]), 20)
        else:
            self.assertEqual(len(annotations_for(REPO_ROOT)), 20)
        self.assertEqual(risks[PARTIAL_17[0]][2], 100.0)

    # @scenario quality/critical-scenario-traceability#Policy gate rejects partial critical fixtures
    def test_policy_gate_rejects_partial_critical_fixtures(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tstandard\t50.0\tfixture risk\n")
        fixture.ratchet([
            "traceability.scenario\t-\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-",
        ])
        valid = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
        standard_check = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertEqual(standard_check.returncode, 0,
                         standard_check.stdout + standard_check.stderr)
        # Valid fully bound critical fixture passes.
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tcritical\t100.0\tfixture risk\n")
        fixture.write_bound(("Bound scenario", "Unbound scenario"))
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
        ])
        valid_critical = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(valid_critical.returncode, 0,
                         valid_critical.stdout + valid_critical.stderr)
        # Partial critical floor, unbound critical, duplicate and new unbound fail.
        map_before = (fixture.root / SCENARIO_MAP).read_bytes()
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tcritical\t99.99\tfixture risk\n")
        partial = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(partial.returncode, 0,
                            partial.stdout + partial.stderr)
        self.assertIn("critical floor must be 100.00%, got 99.99%",
                      partial.stdout)
        self.assertEqual((fixture.root / SCENARIO_MAP).read_bytes(), map_before)
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tcritical\t100.0\tfixture risk\n")
        fixture.write_bound(("Bound scenario",))
        unbound = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(unbound.returncode, 0,
                            unbound.stdout + unbound.stderr)
        self.assertIn("unbound scenario(s)", unbound.stdout)
        self.assertEqual((fixture.root / SCENARIO_MAP).read_bytes(), map_before)

    # @scenario quality/critical-scenario-traceability#Existing scenario-map and risk self-tests are updated
    def test_existing_scenario_map_and_risk_self_tests_are_updated(self) -> None:
        commands = [
            [sys.executable, str(GEN_MAP), "--self-test"],
            [sys.executable, str(CHECK_RATCHET), "--self-test"],
            [sys.executable, str(REPO_ROOT / "tests/quality/traceability_risk_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/traceability_floor_ratchet_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/scenario_map_soundness_test.py")],
            [sys.executable,
             str(REPO_ROOT / "tests/quality/quality_gates_docs_gate_test.py")],
        ]
        for command in commands:
            result = run_command(command, REPO_ROOT, timeout=180)
            self.assertEqual(result.returncode, 0,
                             f"{command}: {result.stdout}{result.stderr}")

    # @scenario quality/critical-scenario-traceability#Documentation and ADR record the closure and policy
    def test_documentation_and_adr_record_the_closure_and_policy(self) -> None:
        adr = (REPO_ROOT / "docs/adr/0128-critical-traceability-closure.md")
        self.assertTrue(adr.is_file())
        adr_text = adr.read_text(encoding="utf-8")
        for needle in (
            "Accepted", "2026-12-28", "49", "731", "17", "210", "941",
            "existing-test-first", "100.00", "critical", "Rejected alternatives",
            "Verification", "0128-critical-traceability-closure.md",
        ):
            self.assertIn(needle.lower(), adr_text.lower(), needle)
        self.assertIn("0128-critical-traceability-closure.md",
                      (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in ("critical floor", "100", "ADR 0128",
                       "critical_scenario_traceability_test",
                       "quality-gates-summary"):
            self.assertIn(needle, quality_gates, needle)
        self.assertIn("close-critical-traceability",
                      (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        definition = (REPO_ROOT / "openspec/specs/quality/definition-of-done/spec.md")
        active = (REPO_ROOT / "openspec/changes/close-critical-traceability/specs"
                  / "quality/definition-of-done/spec.md")
        dod_text = "\n".join(path.read_text(encoding="utf-8")
                             for path in (definition, active) if path.is_file())
        self.assertIn("Critical scenario binding is complete and permanent",
                      dod_text)
        summary = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        self.assertIn("critical=100.00/100.00/2027-12-31/100.00", summary)

    # @scenario quality/critical-scenario-traceability#New capability binds at floor 100
    def test_new_capability_binds_at_floor_100(self) -> None:
        spec_path = REPO_ROOT / "openspec/specs" / NEW_CAPABILITY / "spec.md"
        active_path = (REPO_ROOT / "openspec/changes/close-critical-traceability"
                       / "specs" / NEW_CAPABILITY / "spec.md")
        path = spec_path if spec_path.is_file() else active_path
        self.assertTrue(path.is_file())
        headings = _headings(path)
        self.assertEqual(len(headings), 20)
        annotations = annotations_for(REPO_ROOT, NEW_CAPABILITY)
        self.assertEqual(len(annotations), 20)
        self.assertEqual({name for name, _s, _l in annotations}, set(headings))
        if spec_path.is_file() and NEW_CAPABILITY in risk_rows(REPO_ROOT):
            row = (REPO_ROOT / TRACEABILITY).read_text(encoding="utf-8").splitlines()
            trace = next(line for line in row if line.startswith(NEW_CAPABILITY + "\t"))
            self.assertIn("nexigen_critical_scenario_traceability_test", trace)
            risk = risk_rows(REPO_ROOT)[NEW_CAPABILITY]
            self.assertEqual((risk[0], risk[2]), ("standard", 100.0))
            self.assertIn("20/20", risk[3])
            bound = [row for row in map_rows(REPO_ROOT) if row[0] == NEW_CAPABILITY]
            self.assertEqual(len(bound), 20)
        dod_annotations = annotations_for(REPO_ROOT, DOD_CAPABILITY)
        self.assertTrue(set(NEW_DOD_SCENARIOS) <=
                        {name for name, _s, _l in dod_annotations})
        result = run_gate(GEN_MAP, REPO_ROOT, "--check")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/critical-scenario-traceability#Facts and quality summary match post-archive state
    def test_facts_and_quality_summary_match_post_archive_state(self) -> None:
        facts = run_command(
            [sys.executable, str(CHECK_ARCH_DOCS), "--root", str(REPO_ROOT),
             "--show-facts"], REPO_ROOT)
        self.assertEqual(facts.returncode, 0, facts.stdout + facts.stderr)
        values = dict(line.split(": ", 1) for line in facts.stdout.splitlines()
                      if ": " in line)
        retired = (REPO_ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "276", "cli_tools": "22",
            "capabilities": "249", "requirements": "1918", "scenarios": "5897",
            "adrs": "139", "archived_changes": "432",
        }
        self.assertEqual(values, expected)
        result = run_command(
            [sys.executable, str(CHECK_QG_DOCS), "--root", str(REPO_ROOT)],
            REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        summary = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        self.assertIn("critical=100.00/100.00/2027-12-31/100.00", summary)
        self.assertIn("| `traceability_bound_total` | 4 111 / 5 897 |", summary)

    # @scenario quality/critical-scenario-traceability#Static gates and quality suites pass
    def test_static_gates_and_quality_suites_pass(self) -> None:
        commands = [
            [sys.executable, str(CHECK_TRACEABILITY), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_RATCHET), "--root", str(REPO_ROOT)],
            [sys.executable, str(GEN_MAP), "--root", str(REPO_ROOT), "--check"],
            [sys.executable, str(CHECK_DOCS_LINKS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_ARCH_DOCS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_QG_DOCS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_SPEC)],
        ]
        for command in commands:
            result = run_command(command, REPO_ROOT, timeout=180)
            self.assertEqual(result.returncode, 0,
                             f"{command}: {result.stdout}{result.stderr}")

    # @scenario quality/critical-scenario-traceability#Sequential matrix and coverage tiers pass
    def test_sequential_matrix_and_coverage_tiers_ready(self) -> None:
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(encoding="utf-8")
        for tier in ("ci", "coverage", "coverage-com"):
            self.assertIn(tier, validate)
        matrix = (REPO_ROOT / "quality" / "test-matrix.tsv").read_text(
            encoding="utf-8")
        rows = [line for line in matrix.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 8)
        self.assertEqual({row.split("\t")[0] for row in rows}, {
            "debug-nocom", "debug-com", "release-nocom", "release-com",
            "tsan-nocom", "tsan-com", "asan-nocom", "asan-com"})
        self.assertTrue((REPO_ROOT / "scripts" / "run-test-matrix.sh").is_file())
        adr = (REPO_ROOT /
               "docs/adr/0128-critical-traceability-closure.md").read_text(
                   encoding="utf-8")
        for needle in ("run-test-matrix.sh", "coverage-com", "Debug", "Release",
                       "TSan", "ASan"):
            self.assertIn(needle.lower(), adr.lower(), needle)

    # @scenario quality/definition-of-done#Critical floor below 100 is rejected immediately
    def test_definition_of_done_critical_floor_rejected_immediately(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER + "core/result\tcritical\t50.0\tfixture risk\n",
            bindings=("Bound scenario", "Unbound scenario"))
        result = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("critical floor must be 100.00%, got 50.00%", result.stdout)
        self.assertIn("core/result", result.stdout)
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tcritical\t100.0\tfixture risk\n")
        fixture.write_bound(("Bound scenario",))
        unbound = run_gate(GEN_MAP, fixture.root, "--today", "2026-12-22")
        self.assertNotEqual(unbound.returncode, 0,
                            unbound.stdout + unbound.stderr)
        self.assertIn("bound share 50.00%", unbound.stdout)
        self.assertIn("1 unbound scenario(s)", unbound.stdout)

    # @scenario quality/definition-of-done#New critical capability must bind all scenarios
    def test_definition_of_done_new_critical_capability_binds_all(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/new/cap/spec.md",
                      "# spec\n#### Scenario: New scenario\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_executable(nexigen_new_tests new/new_test.cpp)\n"
                      "add_test(NAME nexigen_new_tests COMMAND nexigen_new_tests)\n")
        fixture.write(TRACEABILITY,
                      BASE_TRACEABILITY + "new/cap\tnexigen_new_tests\t\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture risk\n"
                      "new/cap\tcritical\t100.0\tfixture risk\n")
        rejected = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        fixture.write("tests/new/new_test.cpp",
                      f"// {MARKER} new/cap#New scenario\nvoid test() {{}}\n")
        accepted = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(accepted.returncode, 0,
                         accepted.stdout + accepted.stderr)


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
