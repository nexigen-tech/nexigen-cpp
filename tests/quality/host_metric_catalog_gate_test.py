#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_host_metrics_catalog.py (observe/host-metric-catalog)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_host_metrics_catalog.py"
CATALOG_HEADER = "# metric\tkind\tunit\tsource\tlabels\tstatus\towner"
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
BRIDGE_SOURCE = "tools/nexigen-metrics-bridge/src/metric_catalog.cpp"
PROBE_SOURCE = "tools/nexigen-probe/src/probe_l2_enums.cpp"
BRIDGE_OWNER = "tools/nexigen-metrics-bridge"
PROBE_OWNER = "tools/nexigen-probe"

BRIDGE_TEXT = """\
#include <array>
constexpr std::array<CatalogMetricDescriptor, 2> kL1Catalog{{
    {"cpu.usage_percent", "percent", BridgeMetricKind::Statistics, false},
    {"disk.read_bytes", "bytes", BridgeMetricKind::ObservableCounterU64, true},
}};
constexpr const char* kSelfNames[] = {
    "bridge.up",
};
constexpr const char* kSelfSuffixes[] = {
    "up",
};
void record() {
    record_state("probe", "probe.lifecycle");
    record_state("pmu", "probe.source.state");
}
"""

PROBE_TEXT = """\
std::string_view metric_name(PmuMetric value) noexcept {
    switch (value) {
        case PmuMetric::Cycles: return "pmu.cycles";
    }
    return "";
}
"""

DEFAULT_ROWS = [
    ("cpu.usage_percent", "statistics", "percent", "l1",
     "source,entity", "stable", BRIDGE_OWNER),
    ("disk.read_bytes", "observable-counter-u64", "bytes", "l1",
     "source,entity,device", "stable", BRIDGE_OWNER),
    ("bridge.up", "observable-counter-u64", "1", "self",
     "source,entity", "stable", BRIDGE_OWNER),
    ("probe.lifecycle", "state", "state", "probe",
     "source,entity", "stable", BRIDGE_OWNER),
    ("probe.source.state", "state", "state", "probe",
     "source,entity", "stable", BRIDGE_OWNER),
    ("pmu.cycles", "observable-counter-double", "count", "l2",
     "source,entity,cgroup,device", "stable", PROBE_OWNER),
]


def catalog_text(rows: list[tuple[str, ...]], version: int = 1) -> str:
    lines = [f"# catalog_version {version}", CATALOG_HEADER]
    lines.extend("\t".join(row) for row in rows)
    return "\n".join(lines) + "\n"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write(BRIDGE_SOURCE, BRIDGE_TEXT)
        self.write(PROBE_SOURCE, PROBE_TEXT)
        self.catalog()
        self.baseline()
        self.contracts()

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def catalog(self, rows: list[tuple[str, ...]] | None = None,
                version: int = 1) -> Path:
        return self.write("quality/host-metrics.tsv",
                          catalog_text(DEFAULT_ROWS if rows is None else rows, version))

    def baseline(self, rows: list[tuple[str, ...]] | None = None,
                 version: int = 1) -> Path:
        return self.write("baseline.tsv",
                          catalog_text(DEFAULT_ROWS if rows is None else rows, version))

    def contracts(self, *, version: str = "1", marker: str = "catalog_version 1",
                  source: str = "quality/host-metrics.tsv",
                  kind: str = "metric-catalog",
                  include_row: bool = True) -> Path:
        content = CONTRACTS_HEADER + "\n"
        if include_row:
            content += (
                f"host-metric-catalog\t{BRIDGE_OWNER}\t{kind}\t{version}\t"
                f"{source}\t{marker}\t0105-host-metric-catalog.md\n")
        return self.write("quality/platform-contracts.tsv", content)

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root),
             "--baseline", "baseline.tsv", *extra],
            capture_output=True, text=True, check=False, timeout=30)


class HostMetricCatalogGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_unregistered_emitted_metric(self) -> None:
        fixture = self.fixture()
        fixture.write(PROBE_SOURCE, PROBE_TEXT + '"pmu.unregistered_metric";\n')
        result = fixture.run_gate()
        # @scenario observe/host-metric-catalog#Unregistered emitted metric fails
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("unregistered emitted metric 'pmu.unregistered_metric'",
                      result.stdout)
        self.assertIn(PROBE_SOURCE, result.stdout)
        self.assertIn(PROBE_OWNER, result.stdout)

    def test_stale_registered_metric(self) -> None:
        fixture = self.fixture()
        fixture.write(PROBE_SOURCE, "// no emitted L2 metric literals\n")
        result = fixture.run_gate()
        # @scenario observe/host-metric-catalog#Registered metric missing from source fails
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("stale registered metric 'pmu.cycles'", result.stdout)
        self.assertIn(PROBE_OWNER, result.stdout)

    def test_kind_or_unit_mismatch(self) -> None:
        fixture = self.fixture()
        rows = [list(row) for row in DEFAULT_ROWS]
        rows[0][1] = "observable-counter-double"
        fixture.catalog([tuple(row) for row in rows])
        kind_result = fixture.run_gate()
        # @scenario observe/host-metric-catalog#Kind or unit mismatch fails
        self.assertEqual(kind_result.returncode, 1,
                         kind_result.stdout + kind_result.stderr)
        self.assertIn("metric 'cpu.usage_percent': kind mismatch", kind_result.stdout)
        self.assertIn("observable-counter-double", kind_result.stdout)
        self.assertIn("statistics", kind_result.stdout)

        rows = [list(row) for row in DEFAULT_ROWS]
        rows[0][2] = "count"
        fixture.catalog([tuple(row) for row in rows])
        unit_result = fixture.run_gate()
        self.assertEqual(unit_result.returncode, 1,
                         unit_result.stdout + unit_result.stderr)
        self.assertIn("metric 'cpu.usage_percent': unit mismatch", unit_result.stdout)
        self.assertIn("count", unit_result.stdout)
        self.assertIn("percent", unit_result.stdout)

    def test_invalid_label_schema(self) -> None:
        cases = (
            ("", "labels is required"),
            ("source,source,entity", "duplicate label"),
            ("source,entity,zone", "unknown label"),
            ("source", "missing required label"),
            ("entity,source", "must follow order"),
        )
        for labels, expected in cases:
            with self.subTest(labels=labels):
                fixture = self.fixture()
                rows = [list(row) for row in DEFAULT_ROWS]
                rows[0][4] = labels
                fixture.catalog([tuple(row) for row in rows])
                result = fixture.run_gate()
                # @scenario observe/host-metric-catalog#Invalid label schema fails
                self.assertEqual(result.returncode, 1,
                                 result.stdout + result.stderr)
                self.assertIn("cpu.usage_percent", result.stdout)
                self.assertIn(expected, result.stdout)

    def test_breaking_change_needs_version_bump(self) -> None:
        fixture = self.fixture()
        rows = [list(row) for row in DEFAULT_ROWS]
        rows[0][5] = "experimental"
        fixture.catalog([tuple(row) for row in rows], version=1)
        rejected = fixture.run_gate()
        # @scenario observe/host-metric-catalog#Breaking catalog change needs a version bump
        self.assertEqual(rejected.returncode, 1,
                         rejected.stdout + rejected.stderr)
        self.assertIn("metric 'cpu.usage_percent'", rejected.stdout)
        self.assertIn("baseline 1", rejected.stdout)
        self.assertIn("current 1", rejected.stdout)
        self.assertIn("without increasing catalog_version", rejected.stdout)

        fixture.catalog([tuple(row) for row in rows], version=2)
        fixture.contracts(version="2", marker="catalog_version 2")
        accepted = fixture.run_gate()
        self.assertEqual(accepted.returncode, 0,
                         accepted.stdout + accepted.stderr)

    def test_platform_contract_mismatch(self) -> None:
        fixture = self.fixture()
        fixture.contracts(version="2")
        version_result = fixture.run_gate()
        # @scenario observe/host-metric-catalog#Catalog version matches the platform contract
        self.assertEqual(version_result.returncode, 1,
                         version_result.stdout + version_result.stderr)
        self.assertIn("host-metric-catalog row", version_result.stdout)
        self.assertIn("version '2'", version_result.stdout)
        self.assertIn("catalog_version 1", version_result.stdout)

        fixture.contracts(version="1", marker="catalog_version 2")
        marker_result = fixture.run_gate()
        self.assertEqual(marker_result.returncode, 1,
                         marker_result.stdout + marker_result.stderr)
        self.assertIn("host-metric-catalog row", marker_result.stdout)
        self.assertIn("marker 'catalog_version 2'", marker_result.stdout)
        self.assertIn("'catalog_version 1'", marker_result.stdout)

        fixture.contracts(include_row=False)
        missing_result = fixture.run_gate()
        self.assertEqual(missing_result.returncode, 1,
                         missing_result.stdout + missing_result.stderr)
        self.assertIn("missing 'host-metric-catalog' row", missing_result.stdout)

    def test_valid_catalog_passes(self) -> None:
        fixture = self.fixture()
        result = fixture.run_gate("--report")
        # @scenario observe/host-metric-catalog#Valid catalog passes
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("metrics=6", result.stdout)
        self.assertIn("source l1=2", result.stdout)
        self.assertIn("source l2=1", result.stdout)
        self.assertIn("source self=1", result.stdout)
        self.assertIn("source probe=2", result.stdout)
        self.assertIn("ok (6 metric(s)", result.stdout)


if __name__ == "__main__":
    unittest.main()
