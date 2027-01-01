#!/usr/bin/env python3
"""Closure evidence and fail-closed policy tests for standard traceability.

Binds all 20 scenarios of capability quality/standard-scenario-traceability
plus the two new quality/definition-of-done scenarios. Repository checks prove
the 39 baseline standard zero-floor capabilities are closed at 100 % (658
scenarios) and the raised floors are locked; temporary fixture trees invoke the
real scenario-map/ratchet gates for every fail-closed policy path.

Usage:
  standard_scenario_traceability_test.py [--self-test]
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
CHECK_DOCS_LINKS = CMAKE / "check_docs_links.py"
CHECK_ARCH_DOCS = CMAKE / "check_architecture_docs.py"
CHECK_QG_DOCS = CMAKE / "check_quality_gates_docs.py"
CHECK_TEST_SIZE = CMAKE / "check_test_size.py"
CHECK_SPEC = REPO_ROOT / "tests" / "quality" / "spec_consistency_test.py"
RISK = "quality/traceability-risk.tsv"
RATCHET = "quality/ratchet.tsv"
SCENARIO_MAP = "quality/scenario-map.tsv"
TRACEABILITY = "quality/traceability.tsv"
MARKER = "@" + "scenario"

NEW_CAPABILITY = "quality/standard-scenario-traceability"
DOD_CAPABILITY = "quality/definition-of-done"
NEW_CAPABILITY_SCENARIOS = 20
NEW_DOD_SCENARIOS = (
    "Standard zero-bound closure remains bound",
    "Standard zero-bound regression fails closed",
)

ZERO_FLOOR_STANDARD = {
    "app/telemetry-layout": 21,
    "chrono/chrono-settings": 38,
    "chrono/chrono-sink": 23,
    "chrono/chrono-snapshot": 8,
    "chrono/time-domain": 9,
    "chrono/time-format": 8,
    "core/app-id": 13,
    "core/concepts": 8,
    "core/diagnostics": 7,
    "core/json-declarations": 11,
    "core/log-level": 10,
    "core/meter-concepts": 20,
    "core/serialization": 18,
    "core/settings-vocabulary": 9,
    "core/sink-concepts": 11,
    "diagnostics/scoped-stopwatch": 12,
    "diagnostics/stopwatch": 26,
    "diagnostics/stopwatch-state": 9,
    "exec/machine-manifest": 12,
    "exec/manifest-accessor": 10,
    "exec/process-types": 14,
    "exec/subareas": 12,
    "hw/can/virtual-bus": 28,
    "logging/format-api": 4,
    "logging/log-daemon": 29,
    "logging/log-level": 6,
    "logging/logger-concept": 27,
    "logging/null-logger": 7,
    "metrics/metric-concepts": 11,
    "metrics/metric-sinks": 36,
    "recorder/export": 47,
    "recorder/schema-codegen": 3,
    "recorder/video-storage": 31,
    "tools/can-support": 14,
    "tracing/record-format": 20,
    "tracing/span-enums": 16,
    "tracing/trace-daemon": 31,
    "tracing/trace-sinks": 28,
    "tracing/tracer-concepts": 11,
}

RISK_HEADER = "# capability\ttier\tfloor\treason\n"
RATCHET_HEADER = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
SCENARIO_RE = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION_RE = re.compile(
    r"@scenario\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*)#(.+?)\s*$")
BASE_SPEC = "# spec\n#### Scenario: Bound scenario\n"
BASE_CMAKE = (
    "add_executable(nexigen_core_tests core/core_test.cpp)\n"
    "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
)
BASE_TRACEABILITY = "# capability\ttests\tnote\ncore/result\tnexigen_core_tests\t\n"
ASSERTION_RE = re.compile(
    r"\b(?:NX_CHECK|NX_CHECK_EQ|CHECK|CO_CHECK|GUARD_CHECK|check|assert|expect)\s*\(")
TEST_FUNCTION_RE = re.compile(
    r"^\s*(?:static\s+)?(?:void|bool|int)\s+(test_[A-Za-z0-9_]+)\s*\(", re.M)
CTEST_RE = re.compile(
    r"\b(?:add_test|set_tests_properties|nexigen_test_mutual_exclusion)\s*\(")
DECOMPOSED_TOOL_SOURCES = {
    "tools/probe-protocol/src/probe_codec.cpp": (
        "tools/probe-protocol/src/probe_codec_util.hpp",
        "tools/probe-protocol/src/probe_codec_frame.cpp",
        "tools/probe-protocol/src/probe_codec_protocol.cpp",
        "tools/probe-protocol/src/probe_codec_metrics.cpp",
        "tools/probe-protocol/src/probe_codec_offline.cpp",
    ),
    "tools/nexigen-probe/src/probe_service.cpp": (
        "tools/nexigen-probe/src/probe_service.cpp",
        "tools/nexigen-probe/src/probe_service_impl.hpp",
        "tools/nexigen-probe/src/probe_service_endpoint.cpp",
        "tools/nexigen-probe/src/probe_service_dispatch.cpp",
        "tools/nexigen-probe/src/probe_service_lifecycle.cpp",
    ),
    "tools/nexigen-observe/src/live/live_model.cpp": (
        "tools/nexigen-observe/src/live/live_model.cpp",
        "tools/nexigen-observe/src/live/live_model_proc.hpp",
        "tools/nexigen-observe/src/live/live_model_proc.cpp",
        "tools/nexigen-observe/src/live/live_model_offline.hpp",
        "tools/nexigen-observe/src/live/live_model_offline.cpp",
        "tools/nexigen-observe/src/live/live_model_views.hpp",
        "tools/nexigen-observe/src/live/live_model_views.cpp",
    ),
    "tools/nexigen-observe/src/http/http_server.cpp": (
        "tools/nexigen-observe/src/http/http_server.cpp",
        "tools/nexigen-observe/src/http/observe_http_router.hpp",
        "tools/nexigen-observe/src/http/observe_http_router.cpp",
        "tools/nexigen-observe/src/http/observe_http_sse.hpp",
        "tools/nexigen-observe/src/http/observe_http_sse.cpp",
        "tools/nexigen-observe/src/http/observe_http_transport.hpp",
        "tools/nexigen-observe/src/http/observe_http_transport.cpp",
    ),
    "tools/nexigen-phmd/main.cpp": (
        "tools/nexigen-phmd/main.cpp",
        "tools/nexigen-phmd/phmd_options.hpp",
        "tools/nexigen-phmd/phmd_options.cpp",
        "tools/nexigen-phmd/phmd_state.hpp",
        "tools/nexigen-phmd/phmd_telemetry.cpp",
        "tools/nexigen-phmd/phmd_status.cpp",
        "tools/nexigen-phmd/phmd_recovery.cpp",
        "tools/nexigen-phmd/phmd_claims.cpp",
        "tools/nexigen-phmd/phmd_fault_recovery.cpp",
        "tools/nexigen-phmd/phmd_runtime.cpp",
    ),
    "tools/nexigen-recd/main.cpp": (
        "tools/nexigen-recd/main.cpp",
        "tools/nexigen-recd/recd_options.hpp",
        "tools/nexigen-recd/recd_options.cpp",
        "tools/nexigen-recd/recd_recorder.hpp",
        "tools/nexigen-recd/recd_recorder.cpp",
        "tools/nexigen-recd/recd_transport.hpp",
        "tools/nexigen-recd/recd_transport.cpp",
    ),
    "tools/probe-protocol/src/probe_types.cpp": (
        "tools/probe-protocol/src/probe_types_util.hpp",
        "tools/probe-protocol/src/probe_types_control.cpp",
        "tools/probe-protocol/src/probe_types_metrics.cpp",
        "tools/probe-protocol/src/probe_types_offline.cpp",
    ),
    "tools/nexigen-probe/src/probe_cli.cpp": (
        "tools/nexigen-probe/src/probe_cli_options.hpp",
        "tools/nexigen-probe/src/probe_cli_options.cpp",
        "tools/nexigen-probe/src/probe_cli_commands.cpp",
        "tools/nexigen-probe/src/probe_cli_offline.hpp",
        "tools/nexigen-probe/src/probe_cli_offline.cpp",
    ),
    "tools/nexigen-sm/main.cpp": (
        "tools/nexigen-sm/main.cpp",
        "tools/nexigen-sm/sm_options.hpp",
        "tools/nexigen-sm/sm_options.cpp",
        "tools/nexigen-sm/sm_state.hpp",
        "tools/nexigen-sm/sm_transitions.cpp",
        "tools/nexigen-sm/sm_channels.cpp",
        "tools/nexigen-sm/sm_runtime.cpp",
        "tools/nexigen-sm/sm_telemetry.hpp",
    ),
    "tools/nexigen-export/main.cpp": (
        "tools/nexigen-export/main.cpp",
        "tools/nexigen-export/export_internal.hpp",
        "tools/nexigen-export/export_options.hpp",
        "tools/nexigen-export/export_options.cpp",
        "tools/nexigen-export/export_jsonl.cpp",
        "tools/nexigen-export/export_formats.cpp",
        "tools/nexigen-export/export_commands.cpp",
    ),
    "tools/host-facts/src/host_parsers_proc.cpp": (
        "tools/host-facts/src/host_parsers_proc_util.hpp",
        "tools/host-facts/src/host_parsers_proc_cpu.cpp",
        "tools/host-facts/src/host_parsers_proc_io.cpp",
        "tools/host-facts/src/host_parsers_proc_irq.cpp",
        "tools/host-facts/src/host_parsers_proc_rt.cpp",
    ),
    "tools/nexigen-metrics-bridge/src/bridge_runtime.cpp": (
        "tools/nexigen-metrics-bridge/src/bridge_runtime_internal.hpp",
        "tools/nexigen-metrics-bridge/src/bridge_runtime_collectors.cpp",
        "tools/nexigen-metrics-bridge/src/bridge_runtime_session.cpp",
        "tools/nexigen-metrics-bridge/src/bridge_runtime_control.cpp",
    ),
    "tools/nexigen-logview/model/log_view_model.cpp": (
        "tools/nexigen-logview/model/log_view_model_views.cpp",
        "tools/nexigen-logview/model/log_view_model_ingest.cpp",
        "tools/nexigen-logview/model/log_view_model_query.cpp",
    ),
    "tools/nexigen-logd/main.cpp": (
        "tools/nexigen-logd/main.cpp",
        "tools/nexigen-logd/logd_internal.hpp",
        "tools/nexigen-logd/logd_storage.cpp",
        "tools/nexigen-logd/logd_session.cpp",
    ),
}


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


def annotations_for(root: Path, capability: str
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


def truncated_share(bound: int, total: int) -> float:
    return (bound * 10000 // total) / 100.0 if total else 0.0


def run_command(argv: list[str], root: Path, timeout: int = 240
                ) -> subprocess.CompletedProcess[str]:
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
                 bindings: tuple[str, ...] = ("Bound scenario",)) -> None:
        self._temp = tempfile.TemporaryDirectory(prefix="standard-trace-")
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
        body = "".join(f"// {MARKER} core/result#{name}\n" for name in bindings)
        self.write("tests/core/core_test.cpp", body + "void test() {}\n")

    def ratchet(self, rows: list[str]) -> None:
        self.write(RATCHET, RATCHET_HEADER + "".join(f"{row}\n" for row in rows))


class StandardScenarioTraceabilityTest(unittest.TestCase):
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

    def assert_closure_state(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(len(ZERO_FLOOR_STANDARD), 39)
        self.assertEqual(sum(ZERO_FLOOR_STANDARD.values()), 658)
        bound_rows = 0
        for capability, expected_total in sorted(ZERO_FLOOR_STANDARD.items()):
            self.assertIn(capability, known)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(risks[capability][0], "standard", capability)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total,
                             capability)
            reason = risks[capability][3]
            self.assertIn(f"{expected_total}/{expected_total} scenarios bound",
                          reason, capability)
            self.assertIn("standard zero-floor closure (adr 0142)",
                          reason.lower(), capability)
            bound_rows += len(known[capability])
        self.assertEqual(bound_rows, 658)
        self.assertEqual(len([row for row in rows
                              if row[0] in ZERO_FLOOR_STANDARD]), 658)
        self.assertEqual(len({(row[0], row[1]) for row in rows
                              if row[0] in ZERO_FLOOR_STANDARD}), 658)

    # @scenario quality/standard-scenario-traceability#All thirty-nine standard zero-floor capabilities bind every scenario
    def test_all_standard_zero_floor_capabilities_bind_every_scenario(self) -> None:
        known, risks, rows, bounds, totals, total_scenarios = self.measured_shares()
        self.assertEqual(len(ZERO_FLOOR_STANDARD), 39)
        capability_bounds: dict[str, int] = {}
        for row in rows:
            capability_bounds[row[0]] = capability_bounds.get(row[0], 0) + 1
        for capability, expected_total in sorted(ZERO_FLOOR_STANDARD.items()):
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(capability_bounds.get(capability, 0), expected_total,
                             capability)
        ratchet = scenario_ratchet(REPO_ROOT)
        self.assertEqual(ratchet["-"][0], truncated_share(len(rows), total_scenarios))
        standard_bound = bounds.get("tier:standard", 0)
        standard_total = totals["tier:standard"]
        self.assertGreater(standard_total, 0)
        self.assertEqual(ratchet["tier:standard"][0],
                         truncated_share(standard_bound, standard_total))

    # @scenario quality/standard-scenario-traceability#Baseline zero-floor inventory is completely closed
    def test_baseline_zero_floor_inventory_is_closed(self) -> None:
        known, risks, _rows, bound = self.repository_state()
        self.assertEqual(len(ZERO_FLOOR_STANDARD), 39)
        standard_zero = sorted(
            capability for capability, (tier, _floor_text, floor, _reason)
            in risks.items() if tier == "standard" and floor == 0.0)
        self.assertEqual(standard_zero, [])
        for capability in ZERO_FLOOR_STANDARD:
            self.assertIn(capability, known)
            self.assertEqual(risks[capability][2], 100.0, capability)
            self.assertEqual(set(bound.get(capability, [])),
                             set(known[capability]), capability)

    # @scenario quality/standard-scenario-traceability#Duplicate or unresolved standard annotation fails
    def test_duplicate_or_unresolved_standard_annotation_fails(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Bound scenario\n"
                      "#### Scenario: Duplicate scenario\n")
        fixture.write("tests/core/core_test.cpp",
                      f"// {MARKER} core/result#Bound scenario\n"
                      f"// {MARKER} core/result#Duplicate scenario\nvoid test() {{}}\n")
        fixture.write("tests/core/second.sh",
                      f"# {MARKER} core/result#Duplicate scenario\n")
        fixture.write("tests/CMakeLists.txt",
                      BASE_CMAKE +
                      "add_test(NAME nexigen_second COMMAND bash "
                      "${CMAKE_CURRENT_SOURCE_DIR}/core/second.sh)\n")
        fixture.write(TRACEABILITY,
                      BASE_TRACEABILITY.replace(
                          "nexigen_core_tests\t",
                          "nexigen_core_tests,nexigen_second\t"))
        duplicate = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(duplicate.returncode, 0, duplicate.stdout + duplicate.stderr)
        self.assertIn("duplicate annotation core/result#Duplicate scenario",
                      duplicate.stdout)
        self.assertIn("tests/core/core_test.cpp", duplicate.stdout)
        self.assertIn("tests/core/second.sh", duplicate.stdout)
        fixture.write("tests/core/bad.cpp",
                      f"// {MARKER} core/result#Bound scenario\n")
        unresolved = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(unresolved.returncode, 0, unresolved.stdout + unresolved.stderr)
        self.assertIn("unresolved annotation source tests/core/bad.cpp:1",
                      unresolved.stdout)
        self.assertIn("core/result#Bound scenario", unresolved.stdout)

    # @scenario quality/standard-scenario-traceability#Unbound standard scenario regression fails the ratchet
    def test_unbound_standard_scenario_regression_fails_ratchet(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        fixture.write("tests/core/core_test.cpp", "void test() {}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0, regressed.stdout + regressed.stderr)
        self.assertIn("capability core/result bound share 0.00% is below floor 100.00%",
                      regressed.stdout)
        self.assertIn("bound share 0.00% is below the floor 100.00%", regressed.stdout)
        fixture.write_bound(("Bound scenario",))
        fixture.write("openspec/specs/core/result/spec.md",
                      BASE_SPEC + "#### Scenario: Added unbound scenario\n")
        added = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(added.returncode, 0, added.stdout + added.stderr)
        self.assertIn("capability core/result bound share 50.00% is below floor 100.00%",
                      added.stdout)

    # @scenario quality/standard-scenario-traceability#Existing tests are annotated before new tests are added
    def test_existing_tests_are_annotated_before_new_tests(self) -> None:
        adr = REPO_ROOT / "docs/adr/0142-standard-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Existing-test-first", "existing tests", "annotation",
                       "Closure audit", "39", "658"):
            self.assertIn(needle.lower(), text.lower(), needle)
        annotations = annotations_for(REPO_ROOT, NEW_CAPABILITY)
        self.assertEqual(len(annotations), NEW_CAPABILITY_SCENARIOS)
        self.assertTrue(all(source == "tests/quality/standard_scenario_traceability_test.py"
                            for _name, source, _line in annotations))

    # @scenario quality/standard-scenario-traceability#Uncovered scenarios receive focused tests
    def test_uncovered_scenarios_receive_focused_tests(self) -> None:
        adr = (REPO_ROOT /
               "docs/adr/0142-standard-traceability-closure.md").read_text(
                   encoding="utf-8")
        self.assertIn("Closure audit", adr)
        self.assertRegex(adr, r"new focused test|focused tests?|added tests?|no real coverage gap")
        audit = adr.split("Closure audit", 1)[1]
        for capability in ZERO_FLOOR_STANDARD:
            self.assertIn(capability, audit, capability)

    # @scenario quality/standard-scenario-traceability#Test assertions and CTest configuration stay intact
    def test_existing_assertions_and_ctest_configuration_stay_intact(self) -> None:
        adr = (REPO_ROOT /
               "docs/adr/0142-standard-traceability-closure.md").read_text(
                   encoding="utf-8")
        for needle in ("assertion", "skip", "CTest", "timeout", "label"):
            self.assertIn(needle.lower(), adr.lower(), needle)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for branch in ("LABELS \"quality\" TIMEOUT 300",
                       "SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 300"):
            self.assertIn(branch, cmake)
        for path in (REPO_ROOT / "tests").rglob("*.cpp"):
            self.assertLessEqual(
                len(path.read_text(encoding="utf-8", errors="ignore").splitlines()),
                1500, path.as_posix())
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
                if old is None:
                    continue
                if relative in DECOMPOSED_TOOL_SOURCES:
                    current = "\n".join(
                        (REPO_ROOT / part).read_text(encoding="utf-8", errors="ignore")
                        for part in DECOMPOSED_TOOL_SOURCES[relative]
                        if (REPO_ROOT / part).is_file())
                elif path.is_file():
                    current = path.read_text(encoding="utf-8", errors="ignore")
                else:
                    continue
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

    # @scenario quality/standard-scenario-traceability#Standard specs are not weakened to inflate binding
    def test_standard_specs_are_not_weakened(self) -> None:
        known = all_scenarios(REPO_ROOT)
        total = 0
        for capability, expected_total in sorted(ZERO_FLOOR_STANDARD.items()):
            self.assertEqual(len(known[capability]), expected_total, capability)
            total += expected_total
            baseline = git_show(f"openspec/specs/{capability}/spec.md")
            if baseline is not None:
                self.assertEqual(known[capability], headings_text(baseline),
                                 capability)
        self.assertEqual(total, 658)

    def _tool_local_fixture(self) -> Fixture:
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Tool-local scenario\n")
        fixture.write("tests/CMakeLists.txt", "")
        fixture.write("tests/core/core_test.cpp", "void test() {}\n")
        fixture.write("tools/nexigen-demo/CMakeLists.txt",
                      "add_executable(nexigen_demo_cli_tests cli_test.cpp)\n"
                      "add_test(NAME nexigen_demo_cli COMMAND nexigen_demo_cli_tests)\n")
        fixture.write("tools/nexigen-demo/cli_test.cpp",
                      f"// {MARKER} core/result#Tool-local scenario\nvoid test() {{}}\n")
        fixture.write(TRACEABILITY,
                      "# capability\ttests\tnote\ncore/result\tnexigen_demo_cli\t\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        return fixture

    # @scenario quality/standard-scenario-traceability#Registered tool-local test source binds uniquely
    def test_registered_tool_local_test_source_binds_uniquely(self) -> None:
        fixture = self._tool_local_fixture()
        result = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        mapping = (fixture.root / SCENARIO_MAP).read_text(encoding="utf-8")
        self.assertIn("core/result\tTool-local scenario\tnexigen_demo_cli\t"
                      "tools/nexigen-demo/cli_test.cpp\t1", mapping)
        checked = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)
        traced = run_gate(CHECK_TRACEABILITY, fixture.root)
        self.assertEqual(traced.returncode, 0, traced.stdout + traced.stderr)

    # @scenario quality/standard-scenario-traceability#Ambiguous tool-local test owner fails closed
    def test_ambiguous_tool_local_test_owner_fails_closed(self) -> None:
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
                      f"# {MARKER} core/result#Ambiguous tool-local scenario\n")
        fixture.write(TRACEABILITY,
                      "# capability\ttests\tnote\n"
                      "core/result\tnexigen_demo_a,nexigen_demo_b\t\n")
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("ambiguous annotation owner", result.stdout)
        self.assertIn("core/result#Ambiguous tool-local scenario", result.stdout)
        self.assertIn("tools/nexigen-demo/shared.sh", result.stdout)
        self.assertIn("nexigen_demo_a", result.stdout)
        self.assertIn("nexigen_demo_b", result.stdout)

    # @scenario quality/standard-scenario-traceability#Non-test tool source cannot raise the bound share
    def test_non_test_tool_source_cannot_raise_bound_share(self) -> None:
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Bound scenario\n"
                      "#### Scenario: Production annotation ignored\n"
                      "#### Scenario: Unregistered annotation ignored\n")
        fixture.write("tests/core/core_test.cpp",
                      f"// {MARKER} core/result#Bound scenario\nvoid test() {{}}\n")
        fixture.write("tools/nexigen-demo/CMakeLists.txt",
                      "add_executable(nexigen_demo main.cpp)\n")
        fixture.write("tools/nexigen-demo/main.cpp",
                      f"// {MARKER} core/result#Production annotation ignored\n"
                      "int main() {}\n")
        fixture.write("tools/nexigen-demo/unregistered.cpp",
                      f"// {MARKER} core/result#Unregistered annotation ignored\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        result = run_gate(GEN_MAP, fixture.root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("core/result bound share 33.33% is below floor 100.00%",
                      result.stdout)
        self.assertNotIn("ambiguous annotation owner", result.stdout)
        self.assertNotIn("unresolved annotation source", result.stdout)
        self.assertNotIn("tools/nexigen-demo/main.cpp", result.stdout)
        self.assertNotIn("tools/nexigen-demo/unregistered.cpp", result.stdout)
        self.assertFalse((fixture.root / SCENARIO_MAP).exists())

    # @scenario quality/standard-scenario-traceability#Recorder export CLI owners are bound and listed
    def test_recorder_export_cli_owners_are_bound_and_listed(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assertEqual(risks["recorder/export"][2], 100.0)
        headings_export = known["recorder/export"]
        self.assertEqual(len(headings_export), 47)
        export_rows = [row for row in rows if row[0] == "recorder/export"]
        self.assertEqual(len(export_rows), 47)
        self.assertEqual({row[1] for row in export_rows}, set(headings_export))
        owners = traceability_owners(REPO_ROOT)["recorder/export"]
        used = {row[2] for row in export_rows}
        self.assertTrue(used <= owners, used - owners)
        self.assertIn("nexigen_export_cli", owners)
        self.assertTrue(any(owner.startswith(("nexigen_export_cli",
                                              "nexigen_export_mcap"))
                            for owner in used), used)
        self.assertTrue(any(row[3].startswith("tools/nexigen-export/")
                            for row in export_rows))
        self.assertEqual(set(bound.get("recorder/export", [])), set(headings_export))

    # @scenario quality/standard-scenario-traceability#Standard capability floors and reasons are current
    def test_standard_capability_floors_and_reasons_are_current(self) -> None:
        known, risks, _rows, bound = self.repository_state()
        for capability, expected_total in sorted(ZERO_FLOOR_STANDARD.items()):
            tier, floor_text, floor, reason = risks[capability]
            self.assertEqual(tier, "standard", capability)
            self.assertEqual(floor_text, "100.0", capability)
            self.assertEqual(floor, 100.0, capability)
            self.assertEqual(len(known[capability]), expected_total, capability)
            self.assertEqual(len(bound.get(capability, [])), expected_total, capability)
            self.assertIn(f"{expected_total}/{expected_total} scenarios bound",
                          reason, capability)
            self.assertIn("standard zero-floor closure (adr 0142)",
                          reason.lower(), capability)

    def standard_closed(self, known, risks, rows, bounds, totals) -> bool:
        standard_total = totals.get("tier:standard", 0)
        if standard_total <= 0 or bounds.get("tier:standard", 0) != standard_total:
            return False
        counts: dict[str, int] = {}
        for row in rows:
            counts[row[0]] = counts.get(row[0], 0) + 1
        standard_caps = [
            capability for capability in known
            if risks.get(capability, ("standard", 0.0, 0.0, ""))[0] == "standard"
        ]
        return bool(standard_caps) and all(
            risks[capability][2] == 100.0
            and counts.get(capability, 0) == len(known[capability])
            for capability in standard_caps)

    # @scenario quality/standard-scenario-traceability#Global, module and tier floors record closure
    def test_global_module_and_tier_floors_record_closure(self) -> None:
        known, risks, rows, bounds, totals, total_scenarios = self.measured_shares()
        closed = self.standard_closed(known, risks, rows, bounds, totals)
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
                self.assertEqual(target, floor, scope)
                if closed:
                    self.assertEqual((floor, target, date), (100.0, 100.0, "-"))
                else:
                    self.assertLess(target, 100.0, scope)
            elif scope == "tier:low":
                self.assertLess(target, 100.0, scope)
                self.assertEqual(target, floor, scope)
            else:
                self.assertEqual(target, floor, scope)

    # @scenario quality/standard-scenario-traceability#No existing floor is lowered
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
        fixture = self.fixture()
        fixture.write("openspec/specs/core/result/spec.md", BASE_SPEC)
        fixture.write("tests/core/core_test.cpp",
                      f"// {MARKER} core/result#Bound scenario\nvoid test() {{}}\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture reason\n")
        fixture.write("quality/ratchet-baseline.tsv",
                      RATCHET_HEADER +
                      "coverage.total\t-\t90.0\t90.0\t-\t-\n")
        fixture.write("quality/ratchet.tsv", RATCHET_HEADER +
                      "coverage.total\t-\t80.0\t80.0\t-\t-\n")
        fixture.write("quality/risk-baseline.tsv",
                      RISK_HEADER +
                      "core/result\tstandard\t80.0\tfixture reason\n")
        fixture.write("quality/risk.tsv", RISK_HEADER +
                      "core/result\tstandard\t50.0\tfixture reason\n")
        lowered = run_command([
            sys.executable, str(CHECK_RATCHET), "--root", str(fixture.root),
            "--baseline", "quality/ratchet-baseline.tsv",
            "--risk-file", "quality/risk.tsv",
            "--risk-baseline", "quality/risk-baseline.tsv",
        ], fixture.root)
        self.assertNotEqual(lowered.returncode, 0, lowered.stdout + lowered.stderr)
        self.assertIn("floor decreased", lowered.stdout)
        self.assertIn("coverage.total -", lowered.stdout)
        self.assertIn("core/result", lowered.stdout)

    # @scenario quality/standard-scenario-traceability#Update-floors is idempotent on the closure state
    def test_update_floors_is_idempotent_on_closure_state(self) -> None:
        fixture = self.fixture(bindings=("Bound scenario",))
        fixture.write("openspec/specs/core/result/spec.md",
                      BASE_SPEC + "#### Scenario: Unbound scenario\n")
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t0.0\tfixture reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t0.0\t0.0\t-\t-",
            "traceability.scenario\tcore\t0.0\t0.0\t-\t-",
            "traceability.scenario\ttier:standard\t0.0\t0.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        stale = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(stale.returncode, 0, stale.stdout + stale.stderr)
        self.assertIn("floor 0.00% is stale", stale.stdout)
        map_before = (fixture.root / SCENARIO_MAP).read_bytes()
        ratchet_before = (fixture.root / RATCHET).read_bytes()
        risk_before = (fixture.root / RISK).read_bytes()
        self.assertNotEqual(run_gate(GEN_MAP, fixture.root, "--check").returncode, 0)
        self.assertEqual((fixture.root / SCENARIO_MAP).read_bytes(), map_before)
        self.assertEqual((fixture.root / RATCHET).read_bytes(), ratchet_before)
        self.assertEqual((fixture.root / RISK).read_bytes(), risk_before)
        first = run_gate(GEN_MAP, fixture.root, "--update-floors",
                         "--today", "2026-12-22")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        self.assertIn("updated", first.stdout)
        self.assertEqual(scenario_ratchet(fixture.root)["-"][0], 50.0)
        self.assertEqual(scenario_ratchet(fixture.root)["tier:standard"][0], 50.0)
        self.assertEqual(risk_rows(fixture.root)["core/result"][2], 50.0)
        ratchet_once = (fixture.root / RATCHET).read_bytes()
        risk_once = (fixture.root / RISK).read_bytes()
        second = run_gate(GEN_MAP, fixture.root, "--update-floors",
                          "--today", "2026-12-22")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertIn("updated 0 traceability.scenario row(s) and 0 risk floor row(s)",
                      second.stdout)
        self.assertEqual((fixture.root / RATCHET).read_bytes(), ratchet_once)
        self.assertEqual((fixture.root / RISK).read_bytes(), risk_once)
        checked = run_gate(GEN_MAP, fixture.root, "--check", "--today", "2026-12-22")
        self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)

    # @scenario quality/standard-scenario-traceability#Closure fixture checks the repository state
    def test_closure_fixture_checks_repository_state(self) -> None:
        known, risks, rows, bound = self.repository_state()
        self.assert_closure_state()
        self.assertEqual(len(ZERO_FLOOR_STANDARD), 39)
        self.assertEqual(sum(ZERO_FLOOR_STANDARD.values()), 658)
        critical = [cap for cap, (tier, *_rest) in risks.items() if tier == "critical"]
        self.assertEqual(len(critical), 103)
        self.assertEqual(scenario_ratchet(REPO_ROOT)["tier:critical"],
                         (100.0, 100.0, "2027-12-31"))
        capability_annotations = annotations_for(REPO_ROOT, NEW_CAPABILITY)
        self.assertEqual(len(capability_annotations), NEW_CAPABILITY_SCENARIOS)
        new_spec = spec_path(REPO_ROOT, NEW_CAPABILITY)
        self.assertIsNotNone(new_spec)
        self.assertEqual(len(headings(new_spec)), NEW_CAPABILITY_SCENARIOS)
        self.assertEqual({name for name, _source, _line in capability_annotations},
                         set(headings(new_spec)))
        dod_annotations = {name for name, _source, _line
                           in annotations_for(REPO_ROOT, DOD_CAPABILITY)}
        self.assertTrue(set(NEW_DOD_SCENARIOS) <= dod_annotations)
        if (REPO_ROOT / "openspec/specs" / NEW_CAPABILITY / "spec.md").is_file():
            self.assertEqual(len([row for row in rows
                                  if row[0] == NEW_CAPABILITY]), 20)
            self.assertEqual(len([row for row in rows
                                  if row[0] == DOD_CAPABILITY
                                  and row[1] in NEW_DOD_SCENARIOS]), 2)
            self.assertIn(NEW_CAPABILITY,
                          traceability_owners(REPO_ROOT))
        self.assertEqual(set(bound.get("recorder/export", [])),
                         set(known["recorder/export"]))

    # @scenario quality/standard-scenario-traceability#Scanner and policy fixtures reject invalid cases
    def test_scanner_and_policy_fixtures_reject_invalid_cases(self) -> None:
        valid = self._tool_local_fixture()
        ok = run_gate(GEN_MAP, valid.root)
        self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
        ambiguous = self.fixture()
        ambiguous.write("openspec/specs/core/result/spec.md",
                        "# spec\n#### Scenario: Shared scenario\n")
        ambiguous.write("tests/CMakeLists.txt", "")
        ambiguous.write("tools/nexigen-demo/CMakeLists.txt",
                        "add_test(NAME nexigen_demo_a COMMAND bash "
                        "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n"
                        "add_test(NAME nexigen_demo_b COMMAND bash "
                        "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n")
        ambiguous.write("tools/nexigen-demo/shared.sh",
                        f"# {MARKER} core/result#Shared scenario\n")
        ambiguous.write(TRACEABILITY,
                        "# capability\ttests\tnote\n"
                        "core/result\tnexigen_demo_a,nexigen_demo_b\t\n")
        bad_owner = run_gate(GEN_MAP, ambiguous.root)
        self.assertNotEqual(bad_owner.returncode, 0, bad_owner.stdout + bad_owner.stderr)
        self.assertIn("ambiguous annotation owner", bad_owner.stdout)
        self.assertIn("core/result#Shared scenario", bad_owner.stdout)
        missing = self.fixture(bindings=("Bound scenario",))
        missing.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: Bound scenario\n"
                      "#### Scenario: Missing annotation\n")
        missing.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t100.0\tfixture reason\n")
        unresolved = run_gate(GEN_MAP, missing.root)
        self.assertNotEqual(unresolved.returncode, 0, unresolved.stdout + unresolved.stderr)
        self.assertIn("bound share 50.00% is below floor 100.00%", unresolved.stdout)
        duplicate = self.fixture()
        duplicate.write("openspec/specs/core/result/spec.md",
                        "# spec\n#### Scenario: Bound scenario\n"
                        "#### Scenario: Duplicate\n")
        duplicate.write("tests/core/core_test.cpp",
                        f"// {MARKER} core/result#Bound scenario\n"
                        f"// {MARKER} core/result#Duplicate\n"
                        f"// {MARKER} core/result#Duplicate\nvoid test() {{}}\n")
        dup = run_gate(GEN_MAP, duplicate.root)
        self.assertNotEqual(dup.returncode, 0, dup.stdout + dup.stderr)
        self.assertIn("duplicate annotation core/result#Duplicate", dup.stdout)
        stale = self.fixture()
        stale.write("openspec/specs/core/result/spec.md", BASE_SPEC)
        stale.write("tests/core/core_test.cpp",
                    f"// {MARKER} core/result#Bound scenario\nvoid test() {{}}\n")
        stale.write(RISK, RISK_HEADER +
                    "core/result\tstandard\t0.0\tfixture reason\n")
        stale.ratchet(["traceability.scenario\t-\t0.0\t0.0\t-\t-"])
        generated = run_gate(GEN_MAP, stale.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        stale_check = run_gate(GEN_MAP, stale.root, "--check")
        self.assertNotEqual(stale_check.returncode, 0,
                            stale_check.stdout + stale_check.stderr)
        self.assertIn("floor 0.00% is stale", stale_check.stdout)
        raised = run_gate(GEN_MAP, stale.root, "--update-floors", "--today", "2026-12-22")
        self.assertEqual(raised.returncode, 0, raised.stdout + raised.stderr)
        accepted = run_gate(GEN_MAP, stale.root, "--check", "--today", "2026-12-22")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
        lowered = self.fixture()
        lowered.write("openspec/specs/core/result/spec.md",
                      "# spec\n#### Scenario: One\n#### Scenario: Two\n"
                      "#### Scenario: Three\n")
        lowered.write("tests/core/core_test.cpp",
                      f"// {MARKER} core/result#One\n"
                      f"// {MARKER} core/result#Two\nvoid test() {{}}\n")
        lowered.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t66.665\tfixture reason\n")
        lowered.ratchet(["traceability.scenario\t-\t66.665\t66.665\t-\t-"])
        refuse = run_gate(GEN_MAP, lowered.root, "--update-floors",
                          "--today", "2026-12-22")
        self.assertNotEqual(refuse.returncode, 0, refuse.stdout + refuse.stderr)
        self.assertIn("refusing to lower", refuse.stdout)

    # @scenario quality/standard-scenario-traceability#Existing scenario-map and risk self-tests cover the new closure
    def test_existing_scenario_map_and_risk_self_tests_cover_new_closure(self) -> None:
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

    # @scenario quality/standard-scenario-traceability#ADR, docs and quality summary record closure
    def test_adr_docs_and_quality_summary_record_closure(self) -> None:
        adr = REPO_ROOT / "docs/adr/0142-standard-traceability-closure.md"
        self.assertTrue(adr.is_file())
        text = adr.read_text(encoding="utf-8")
        for needle in ("Accepted", "2026-12-31", "39", "658",
                       "existing-test-first", "tool-local", "Rejected alternatives",
                       "Verification", "0142-standard-traceability-closure.md"):
            self.assertIn(needle.lower(), text.lower(), needle)
        self.assertIn("0142-standard-traceability-closure.md",
                      (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in ("standard zero-floor", "ADR 0142",
                       "standard_scenario_traceability_test",
                       "quality-gates-summary"):
            self.assertIn(needle, quality_gates, needle)
        self.assertIn("close-standard-scenario-traceability",
                      (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        risks = risk_rows(REPO_ROOT)
        for capability in ZERO_FLOOR_STANDARD:
            self.assertIn("ADR 0142", risks[capability][3], capability)
        result = run_gate(CHECK_QG_DOCS, REPO_ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        summary = quality_gates.split("quality-gates-summary:begin", 1)[1]
        _known, _risks, rows, _bounds, _totals, total = self.measured_shares()
        self.assertIn(f"| `traceability_bound_total` | "
                      f"{len(rows):,} / {total:,} |".replace(",", " "), summary)
        spec_file = spec_path(REPO_ROOT, NEW_CAPABILITY)
        self.assertIsNotNone(spec_file)
        spec_text = spec_file.read_text(encoding="utf-8")
        self.assertEqual(len(headings_text(spec_text)), 20)
        self.assertEqual(len(re.findall(r"^### Requirement:", spec_text, re.M)), 5)
        dod_specs = [
            REPO_ROOT / "openspec/specs" / DOD_CAPABILITY / "spec.md",
            REPO_ROOT / "openspec/changes/close-standard-scenario-traceability/specs"
            / DOD_CAPABILITY / "spec.md",
        ]
        dod_text = "\n".join(path.read_text(encoding="utf-8")
                             for path in dod_specs if path.is_file())
        self.assertIn("Standard zero-bound scenario binding is complete", dod_text)

    def test_static_gates_and_quality_suites_pass(self) -> None:
        commands = [
            [sys.executable, str(CHECK_TRACEABILITY), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_RATCHET), "--root", str(REPO_ROOT)],
            [sys.executable, str(GEN_MAP), "--root", str(REPO_ROOT), "--check"],
            [sys.executable, str(CHECK_DOCS_LINKS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_ARCH_DOCS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_QG_DOCS), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_TEST_SIZE), "--root", str(REPO_ROOT)],
            [sys.executable, str(CHECK_SPEC)],
        ]
        for command in commands:
            result = run_command(command, REPO_ROOT, timeout=240)
            self.assertEqual(result.returncode, 0,
                             f"{command}: {result.stdout}{result.stderr}")

    def test_closed_standard_policy_fixtures(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet([
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
        ])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        accepted = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
        fixture.write("tests/core/core_test.cpp", "void test() {}\n")
        rejected = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(rejected.returncode, 0,
                            rejected.stdout + rejected.stderr)
        self.assertIn("tier:standard target must be below 100.00%",
                      rejected.stdout)
        self.assertIn("standard tier is not closed", rejected.stdout)

    # @scenario quality/definition-of-done#Standard zero-bound closure remains bound
    def test_definition_of_done_standard_zero_bound_closure_remains_bound(self) -> None:
        self.assert_closure_state()
        known, risks, rows, bounds, totals, total_scenarios = self.measured_shares()
        closed = self.standard_closed(known, risks, rows, bounds, totals)
        ratchet = scenario_ratchet(REPO_ROOT)
        self.assertEqual(ratchet["-"][0], truncated_share(len(rows), total_scenarios))
        self.assertEqual(ratchet["tier:standard"][0],
                         truncated_share(bounds.get("tier:standard", 0),
                                         totals["tier:standard"]))
        if closed:
            self.assertEqual(ratchet["tier:standard"],
                             (100.0, 100.0, "-"))
        else:
            self.assertLess(ratchet["tier:standard"][1], 100.0)
        dod_specs = [
            REPO_ROOT / "openspec/specs" / DOD_CAPABILITY / "spec.md",
            REPO_ROOT / "openspec/changes/close-standard-scenario-traceability/specs"
            / DOD_CAPABILITY / "spec.md",
        ]
        dod_text = "\n".join(path.read_text(encoding="utf-8")
                             for path in dod_specs if path.is_file())
        self.assertIn("Standard zero-bound scenario binding is complete", dod_text)

    # @scenario quality/definition-of-done#Standard zero-bound regression fails closed
    def test_definition_of_done_standard_zero_bound_regression_fails_closed(self) -> None:
        fixture = self.fixture(
            risk=RISK_HEADER +
            "core/result\tstandard\t100.0\tfixture fully bound reason\n")
        fixture.ratchet(["traceability.scenario\t-\t100.0\t100.0\t-\t-"])
        generated = run_gate(GEN_MAP, fixture.root)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        fixture.write("tests/core/core_test.cpp", "void test() {}\n")
        regressed = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(regressed.returncode, 0, regressed.stdout + regressed.stderr)
        self.assertIn("core/result", regressed.stdout)
        self.assertIn("bound share 0.00%", regressed.stdout)
        self.assertIn("floor 100.00%", regressed.stdout)
        fixture.write_bound(("Bound scenario",))
        fixture.write(RISK, RISK_HEADER +
                      "core/result\tstandard\t90.0\tfixture lowered reason\n")
        lowering = run_gate(GEN_MAP, fixture.root, "--check")
        self.assertNotEqual(lowering.returncode, 0,
                            lowering.stdout + lowering.stderr)
        self.assertIn("core/result", lowering.stdout)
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
