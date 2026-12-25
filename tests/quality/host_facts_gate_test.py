#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_host_facts.py (tools/host-facts)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_host_facts.py"
REGISTRY_HEADER = (
    "# fact\tkind\tunit\tsource\tbridge_metric\tobserve_path\tstatus\towner"
)
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
CATALOG_HEADER = "# metric\tkind\tunit\tsource\tlabels\tstatus\towner"
SOURCE_REGISTRY = "tools/host-facts/src/host_source_registry.cpp"
BRIDGE_ADAPTER = "tools/nexigen-metrics-bridge/src/l1_collector.cpp"
OBSERVE_ADAPTER = "tools/nexigen-observe/src/host/host_collector.cpp"
SHARED_SOURCE = "tools/host-facts/src/host_facts_collector.cpp"

SOURCE_TEXT = """\
struct HostSourceDescriptor { const char* id; const char* root; const char* path; bool read_only; };
const HostSourceDescriptor kHostSources[] = {
    {"proc.stat", "proc", "stat", true},
    {"proc.cpuinfo", "proc", "cpuinfo", true},
    {"sys.thermal", "sys", "class/thermal", true},
};
"""

CATALOG_ROWS = [
    ("cpu.usage_percent", "statistics", "percent", "l1", "source,entity", "stable",
     "tools/nexigen-metrics-bridge"),
    ("cpu.load1", "statistics", "1", "l1", "source,entity", "stable",
     "tools/nexigen-metrics-bridge"),
    ("pmu.cycles", "observable-counter-double", "count", "l2", "source,entity,cgroup,device",
     "stable", "tools/nexigen-probe"),
]

DEFAULT_ROWS = [
    ("cpu.usage_percent", "statistics", "percent", "proc.stat", "cpu.usage_percent", "-",
     "stable", "tools/host-facts"),
    ("cpu.load1", "statistics", "1", "proc.stat", "cpu.load1", "-", "stable", "tools/host-facts"),
    ("cpu.model", "text", "text", "proc.cpuinfo", "-", "cpu.model", "stable", "tools/host-facts"),
    ("sensors.thermal", "state", "C", "sys.thermal", "-", "sensors.thermal", "stable",
     "tools/host-facts"),
]

BRIDGE_TEXT = """\
#include <nexigen/tools/host/host_facts_collector.hpp>
const char* metric_name = "cpu.usage_percent";
const char* other_name = "cpu.load1";
"""

OBSERVE_TEXT = """\
#include <nexigen/tools/host/host_facts_collector.hpp>
const char* fields[] = {"model", "thermal"};
"""

SHARED_TEXT = """\
#include <fcntl.h>
int open_read_only() { return O_RDONLY; }
"""


def registry_text(rows: list[tuple[str, ...]], version: int = 1) -> str:
    lines = [f"# facts_version {version}", REGISTRY_HEADER]
    lines.extend("\t".join(row) for row in rows)
    return "\n".join(lines) + "\n"


def catalog_text(rows: list[tuple[str, ...]] | None = None, version: int = 1) -> str:
    lines = [f"# catalog_version {version}", CATALOG_HEADER]
    lines.extend("\t".join(row) for row in (CATALOG_ROWS if rows is None else rows))
    return "\n".join(lines) + "\n"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write(SOURCE_REGISTRY, SOURCE_TEXT)
        self.write(BRIDGE_ADAPTER, BRIDGE_TEXT)
        self.write(OBSERVE_ADAPTER, OBSERVE_TEXT)
        self.write("tools/nexigen-metrics-bridge/CMakeLists.txt",
                   "target_link_libraries(bridge_l1 PUBLIC nexigen_host_facts)\n")
        self.write("tools/nexigen-observe/CMakeLists.txt",
                   "target_link_libraries(observe_host PUBLIC nexigen_host_facts)\n")
        self.write(SHARED_SOURCE, SHARED_TEXT)
        self.write("quality/host-metrics.tsv", catalog_text())
        self.registry()
        self.baseline()
        self.contracts()

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def registry(self, rows: list[tuple[str, ...]] | None = None,
                 version: int = 1) -> Path:
        return self.write("quality/host-facts.tsv",
                          registry_text(DEFAULT_ROWS if rows is None else rows, version))

    def baseline(self, rows: list[tuple[str, ...]] | None = None,
                 version: int = 1) -> Path:
        return self.write("baseline.tsv",
                          registry_text(DEFAULT_ROWS if rows is None else rows, version))

    def contracts(self, *, version: str = "1", marker: str = "facts_version 1",
                  source: str = "quality/host-facts.tsv", kind: str = "host-fact-model",
                  include_row: bool = True) -> Path:
        content = CONTRACTS_HEADER + "\n"
        if include_row:
            content += (
                f"host-facts\ttools/host-facts\t{kind}\t{version}\t"
                f"{source}\t{marker}\t0106-host-facts-layer.md\n")
        return self.write("quality/platform-contracts.tsv", content)

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root),
             "--baseline", "baseline.tsv", *extra],
            capture_output=True, text=True, check=False, timeout=30)


class HostFactsGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_valid_fixture_and_report(self) -> None:
        fixture = self.fixture()
        result = fixture.run_gate("--report")
        # @scenario tools/host-facts#Consistency gate and fixture tests pass
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("facts=4", result.stdout)
        self.assertIn("bridge_mappings=2", result.stdout)
        self.assertIn("observe_mappings=2", result.stdout)
        self.assertIn("sources=3", result.stdout)
        self.assertIn("facts_version=1", result.stdout)

    def test_shared_layer_is_tool_local_only(self) -> None:
        # @scenario tools/host-facts#Shared layer is tool-local only
        shared_include = REPO_ROOT / "tools" / "host-facts" / "include" / "nexigen" / "tools" / "host"
        self.assertTrue(shared_include.is_dir())
        self.assertFalse((REPO_ROOT / "include" / "nexigen" / "tools").exists())
        cmake_text = (REPO_ROOT / "tools" / "host-facts" / "CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertNotIn("install(", cmake_text)
        layering_text = (REPO_ROOT / "cmake" / "layering.tsv").read_text(encoding="utf-8")
        self.assertNotIn("host_facts", layering_text)
        self.assertNotIn("host-facts", layering_text)

    def test_bridge_and_observe_link_shared_target(self) -> None:
        # @scenario tools/host-facts#Bridge and observe link the shared target
        fixture = self.fixture()
        fixture.write("tools/nexigen-observe/CMakeLists.txt",
                      "target_link_libraries(observe_host PUBLIC other_target)\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("tools/nexigen-observe/CMakeLists.txt", result.stdout)
        self.assertIn("nexigen_host_facts", result.stdout)

    def test_adapter_direct_file_open_rejected(self) -> None:
        # @scenario tools/host-facts#Adapters carry no direct file-open parsing
        fixture = self.fixture()
        fixture.write(BRIDGE_ADAPTER,
                      BRIDGE_TEXT + "\nint fd = ::open(\"/proc/stat\", 0);\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(BRIDGE_ADAPTER, result.stdout)
        self.assertIn("::open(", result.stdout)

    def test_duplicate_parser_regression_fails(self) -> None:
        # @scenario tools/host-facts#Duplicate-parser regression fails
        fixture = self.fixture()
        fixture.write(OBSERVE_ADAPTER,
                      OBSERVE_TEXT + "\nconst char* path = \"/proc/interrupts\";\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(OBSERVE_ADAPTER, result.stdout)
        self.assertIn('"/proc', result.stdout)

    def test_registry_schema_and_uniqueness(self) -> None:
        # @scenario tools/host-facts#Registry schema and uniqueness are validated
        fixture = self.fixture()
        rows = list(DEFAULT_ROWS)
        rows.append(rows[0])
        fixture.registry(rows)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("duplicate fact id", result.stdout)

        cases = (
            (1, "unknown kind", "unknown kind 'bogus'"),
            (2, "unit contains whitespace", "unit 'pe r'"),
            (3, "unknown source", "unknown source 'proc.nope'"),
            (6, "unknown status", "unknown status 'beta'"),
            (7, "owner must", "owner 'other'"),
        )
        mutations = {
            1: "bogus",
            2: "pe r",
            3: "proc.nope",
            6: "beta",
            7: "other",
        }
        for column, _label, expected in cases:
            with self.subTest(column=column):
                rows = [list(row) for row in DEFAULT_ROWS]
                rows[0][column] = mutations[column]
                fixture.registry([tuple(row) for row in rows])
                failed = fixture.run_gate()
                self.assertEqual(failed.returncode, 1,
                                 failed.stdout + failed.stderr)
                self.assertIn(expected, failed.stdout)

    def test_bridge_l1_metrics_map_one_to_one(self) -> None:
        # @scenario tools/host-facts#Bridge L1 metrics map one-to-one to facts
        fixture = self.fixture()
        rows = list(DEFAULT_ROWS)
        rows.pop(1)
        fixture.registry(rows)
        missing = fixture.run_gate()
        self.assertEqual(missing.returncode, 1, missing.stdout + missing.stderr)
        self.assertIn("l1 metric 'cpu.load1' has no host-facts registry row", missing.stdout)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows[1][4] = "cpu.usage_percent"
        fixture.registry([tuple(row) for row in rows])
        duplicate = fixture.run_gate()
        self.assertEqual(duplicate.returncode, 1, duplicate.stdout + duplicate.stderr)
        self.assertIn("already mapped", duplicate.stdout)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows[1][4] = "pmu.cycles"
        fixture.registry([tuple(row) for row in rows])
        non_l1 = fixture.run_gate()
        self.assertEqual(non_l1.returncode, 1, non_l1.stdout + non_l1.stderr)
        self.assertIn("is not an l1 metric", non_l1.stdout)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows[1][1] = "observable-counter-u64"
        fixture.registry([tuple(row) for row in rows])
        kind = fixture.run_gate()
        self.assertEqual(kind.returncode, 1, kind.stdout + kind.stderr)
        self.assertIn("kind mismatch", kind.stdout)

    def test_breaking_fact_row_needs_version_bump(self) -> None:
        # @scenario tools/host-facts#Breaking fact row needs a version bump
        fixture = self.fixture()
        rows = [list(row) for row in DEFAULT_ROWS]
        rows[0][5] = "sensors.thermal"
        fixture.registry([tuple(row) for row in rows], version=1)
        rejected = fixture.run_gate()
        self.assertEqual(rejected.returncode, 1, rejected.stdout + rejected.stderr)
        self.assertIn("fact 'cpu.usage_percent'", rejected.stdout)
        self.assertIn("baseline 1", rejected.stdout)
        self.assertIn("current 1", rejected.stdout)
        self.assertIn("without increasing facts_version", rejected.stdout)

        fixture.registry([tuple(row) for row in rows], version=2)
        fixture.contracts(version="2", marker="facts_version 2")
        accepted = fixture.run_gate()
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows.pop()
        fixture.registry([tuple(row) for row in rows], version=1)
        fixture.contracts()
        removed = fixture.run_gate()
        self.assertEqual(removed.returncode, 1, removed.stdout + removed.stderr)
        self.assertIn("was removed without increasing facts_version", removed.stdout)

    def test_platform_contract_row_stays_synchronized(self) -> None:
        # @scenario tools/host-facts#Platform contract row stays synchronized
        fixture = self.fixture()
        fixture.contracts(version="9")
        version_result = fixture.run_gate()
        self.assertEqual(version_result.returncode, 1,
                         version_result.stdout + version_result.stderr)
        self.assertIn("host-facts row", version_result.stdout)
        self.assertIn("facts_version 1", version_result.stdout)
        self.assertIn("version '9'", version_result.stdout)

        fixture.contracts(marker="facts_version 9")
        marker_result = fixture.run_gate()
        self.assertEqual(marker_result.returncode, 1,
                         marker_result.stdout + marker_result.stderr)
        self.assertIn("marker 'facts_version 9'", marker_result.stdout)
        self.assertIn("facts_version 1", marker_result.stdout)

    def test_unregistered_or_orphan_mapping_fails(self) -> None:
        # @scenario tools/host-facts#Unregistered or orphan mapping fails
        fixture = self.fixture()
        rows = [list(row) for row in DEFAULT_ROWS]
        rows[0][4] = "cpu.nonexistent"
        fixture.registry([tuple(row) for row in rows])
        unknown = fixture.run_gate()
        self.assertEqual(unknown.returncode, 1, unknown.stdout + unknown.stderr)
        self.assertIn("fact 'cpu.usage_percent'", unknown.stdout)
        self.assertIn("cpu.nonexistent", unknown.stdout)
        self.assertIn("tools/host-facts", unknown.stdout)

        fixture.registry()
        fixture.write(BRIDGE_ADAPTER, BRIDGE_TEXT + '\nconst char* extra = "cpu.extra_fact";\n')
        literal = fixture.run_gate()
        self.assertEqual(literal.returncode, 1, literal.stdout + literal.stderr)
        self.assertIn("cpu.extra_fact", literal.stdout)
        self.assertIn("tools/host-facts", literal.stdout)

    def test_observe_path_validation(self) -> None:
        fixture = self.fixture()
        rows = [list(row) for row in DEFAULT_ROWS]
        rows[2][5] = "cpu.missing_field"
        fixture.registry([tuple(row) for row in rows])
        missing = fixture.run_gate()
        self.assertEqual(missing.returncode, 1, missing.stdout + missing.stderr)
        self.assertIn("fact 'cpu.model'", missing.stdout)
        self.assertIn("missing_field", missing.stdout)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows[2][5] = "bogus.model"
        fixture.registry([tuple(row) for row in rows])
        root = fixture.run_gate()
        self.assertEqual(root.returncode, 1, root.stdout + root.stderr)
        self.assertIn("root 'bogus'", root.stdout)

    def test_read_only_shared_source_check(self) -> None:
        # @scenario tools/host-facts#Read-only access is enforced by construction
        fixture = self.fixture()
        fixture.write(SHARED_SOURCE, SHARED_TEXT + "\nint bad() { return ::unlink(\"/x\"); }\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(SHARED_SOURCE, result.stdout)
        self.assertIn("unlink(", result.stdout)

        fixture.write(SHARED_SOURCE, "int x() { return 0; }\n")
        no_open = fixture.run_gate()
        self.assertEqual(no_open.returncode, 1, no_open.stdout + no_open.stderr)
        self.assertIn("O_RDONLY", no_open.stdout)

        fixture.write(SHARED_SOURCE, SHARED_TEXT + "\nint write_bad() { return O_WRONLY; }\n")
        write_flag = fixture.run_gate()
        self.assertEqual(write_flag.returncode, 1, write_flag.stdout + write_flag.stderr)
        self.assertIn("O_WRONLY", write_flag.stdout)

    def test_no_public_surface_or_schema_drift(self) -> None:
        # @scenario tools/host-facts#No public surface or schema drift occurs
        catalog_lines = [
            line for line in (REPO_ROOT / "quality" / "host-metrics.tsv")
            .read_text(encoding="utf-8").splitlines()
            if line and not line.startswith("#")
        ]
        self.assertEqual(len(catalog_lines), 87)
        l1_rows = [line for line in catalog_lines if line.split("\t")[3] == "l1"]
        self.assertEqual(len(l1_rows), 37)
        catalog = (REPO_ROOT / "quality" / "host-metrics.tsv").read_text(encoding="utf-8")
        self.assertTrue(catalog.startswith("# catalog_version 1\n"))
        self.assertFalse((REPO_ROOT / "include" / "nexigen" / "tools").exists())

    def test_traceability_and_scenario_map_stay_current(self) -> None:
        # @scenario tools/host-facts#Traceability and scenario map stay current
        traceability = (REPO_ROOT / "quality" / "traceability.tsv").read_text(
            encoding="utf-8")
        self.assertIn("tools/host-facts\t", traceability)
        risk = (REPO_ROOT / "quality" / "traceability-risk.tsv").read_text(encoding="utf-8")
        self.assertIn("tools/host-facts\tcritical\t100.0\t", risk)
        self.assertTrue((REPO_ROOT / "openspec" / "specs" / "tools" / "host-facts"
                         / "spec.md").is_file()
                        or (REPO_ROOT / "openspec" / "changes" / "host-facts-layer"
                            / "specs" / "tools" / "host-facts" / "spec.md").is_file())

    def test_adr_rules_and_docs_record_layer(self) -> None:
        # @scenario tools/host-facts#ADR, rules and docs record the layer
        adr = REPO_ROOT / "docs" / "adr" / "0106-host-facts-layer.md"
        self.assertTrue(adr.is_file())
        adr_text = adr.read_text(encoding="utf-8")
        self.assertIn("Accepted", adr_text)
        self.assertIn("platform-contracts", adr_text)
        self.assertIn("host-facts", adr_text)
        self.assertTrue((REPO_ROOT / "docs" / "agents" / "host-facts.md").is_file())
        rules = (REPO_ROOT / "docs" / "agents" / "architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("tools/host-facts", rules)
        catalog_doc = (REPO_ROOT / "docs" / "agents" / "host-metrics-catalog.md").read_text(
            encoding="utf-8")
        self.assertIn("host-facts", catalog_doc)


if __name__ == "__main__":
    unittest.main()
