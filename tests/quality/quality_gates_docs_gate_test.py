#!/usr/bin/env python3
"""Fixture and repository tests for cmake/check_quality_gates_docs.py.

Covers spec quality/quality-gates-doc-parity (ADR 0125): canonical rendering,
stale-field diagnostics, fail-closed authorities/markers, read-only check mode,
deterministic region-only --write, runner/CI/CTest wiring, synced active prose,
historical banners, initial_spec removal, records and final scope checks.
"""

from __future__ import annotations

import importlib.util
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]

MIGRATED_SURFACE_CHANGES = {
    'include/nexigen/app/application.hpp',
    'include/nexigen/app/application_events.hpp',
    'include/nexigen/app/application_templates.hpp',
    'include/nexigen/app/detail/application_impl_definitions.hpp',
    'include/nexigen/app/detail/application_impl_state.hpp',
    'include/nexigen/app/telemetry_identity.hpp',
    'include/nexigen/chrono/domain_coefficient.hpp',
    'include/nexigen/core/enum_engine.hpp',
    'include/nexigen/core/settings_source.hpp',
    'include/nexigen/logging/com_logger.hpp',
    'include/nexigen/logging/settings.hpp',
    'src/logging/settings.cpp',
    'tools/can-support/include/nexigen/tools/can/can_client.hpp',
    'tools/nexigen-canrx/main.cpp',
    'include/nexigen/chrono/domain_map.hpp',
    'include/nexigen/chrono/time_base_estimator.hpp',
    'include/nexigen/com/error_mapping.hpp',
    'include/nexigen/com/event/event.hpp',
    'include/nexigen/com/field/field.hpp',
    'include/nexigen/com/pubsub/client.hpp',
    'include/nexigen/com/pubsub/error.hpp',
    'include/nexigen/com/pubsub/node.hpp',
    'include/nexigen/com/pubsub/pending_response.hpp',
    'include/nexigen/com/pubsub/publisher.hpp',
    'include/nexigen/com/pubsub/server.hpp',
    'include/nexigen/com/pubsub/service_name.hpp',
    'include/nexigen/com/pubsub/subscriber.hpp',
    'include/nexigen/com/pubsub/variable_publisher.hpp',
    'include/nexigen/com/pubsub/variable_subscriber.hpp',
    'include/nexigen/com/pubsub/waitset.hpp',
    'include/nexigen/core/int128.hpp',
    'include/nexigen/core/json_field.hpp',
    'include/nexigen/logging/detail/config_json.hpp',
    'src/app/command_line.cpp',
    'src/app/generated/json_schema_validation.cpp',
    'src/app/generated/json_schema_validation.hpp',
    'src/app/lifecycle_reporter_json.cpp',
    'src/app/supervision_channels.cpp',
    'src/app/telemetry_layout.cpp',
    'src/canopen/cob_id_conflict.cpp',
    'src/canopen/cob_id_route.cpp',
    'src/canopen/decode/canopen_registry.cpp',
    'src/canopen/decode/co_decoded.cpp',
    'src/canopen/emcy_event.cpp',
    'src/canopen/heartbeat_event.cpp',
    'src/canopen/nmt_command_event.cpp',
    'src/canopen/observability/can_open_log_policy.cpp',
    'src/canopen/pdo_config.cpp',
    'src/canopen/pdo_decode_result.cpp',
    'src/canopen/pdo_signal.cpp',
    'src/canopen/sdo_completed_write.cpp',
    'src/canopen/sdo_event.cpp',
    'src/chrono/CMakeLists.txt',
    'src/chrono/generated/json_schema_validation.cpp',
    'src/chrono/generated/json_schema_validation.hpp',
    'src/chrono/kalman2.cpp',
    'src/chrono/time_base_daemon_config.cpp',
    'src/chrono/time_base_device.cpp',
    'src/chrono/time_base_estimator.cpp',
    'src/chrono/time_base_host_domain.cpp',
    'src/com/CMakeLists.txt',
    'src/com/e2e/e2e_config.cpp',
    'src/com/event/event_system.cpp',
    'src/com/generated/json_schema_validation.cpp',
    'src/com/generated/json_schema_validation.hpp',
    'src/com/pubsub/error_mapping.cpp',
    'src/com/pubsub/service_manifest.cpp',
    'src/contracts/application_lifecycle_event.cpp',
    'src/contracts/sm_status_snapshot.cpp',
    'src/contracts/vocabulary_json.cpp',
    'src/core/CMakeLists.txt',
    'src/core/json_field.cpp',
    'src/exec/control/platform_controls.cpp',
    'src/exec/generated/json_schema_validation.cpp',
    'src/exec/generated/json_schema_validation.hpp',
    'src/exec/instance/deterministic_client.cpp',
    'src/exec/instance/instance_lifecycle.cpp',
    'src/exec/instance/machine_manifest.cpp',
    'src/exec/process/child_process.cpp',
    'src/exec/process/process_lifecycle.cpp',
    'src/exec/resource/cgroup_accounting.cpp',
    'src/exec/state/state_dependent_startup_config.cpp',
    'src/exec/suite/suite_manifest.cpp',
    'src/exec/suite/suite_status_snapshot.cpp',
    'src/hub/hub_format.cpp',
    'src/hw/can/can_channel_config.cpp',
    'src/hw/can/can_driver_capabilities.cpp',
    'src/logging/dropped_stats.cpp',
    'src/logging/file_logger_config.cpp',
    'src/logging/generated/json_schema_validation.cpp',
    'src/logging/generated/json_schema_validation.hpp',
    'src/logging/com_logger_config.cpp',
    'src/logging/log_daemon_config.cpp',
    'src/logging/log_frame.cpp',
    'src/logging/logger_options.cpp',
    'src/logging/spam_protection_config.cpp',
    'src/metrics/generated/json_schema_validation.cpp',
    'src/metrics/generated/json_schema_validation.hpp',
    'src/metrics/metric_daemon_config.cpp',
    'src/metrics/metric_provider_config.cpp',
    'src/metrics/snapshot_format.cpp',
    'src/phm/logical_fork.cpp',
    'src/phm/phm_manifest.cpp',
    'src/phm/phm_status_snapshot.cpp',
    'src/phm/watchdog_config.cpp',
    'src/recorder/generated/json_schema_validation.cpp',
    'src/recorder/generated/json_schema_validation.hpp',
    'src/recorder/recorder_format.cpp',
    'src/recorder/recorder_status.cpp',
    'src/recorder/session_reader.cpp',
    'src/recorder/session_tail.cpp',
    'src/recorder/session_tail_json.cpp',
    'src/recorder/time_base_resolver.cpp',
    'src/sm/lightweight_state_machine.cpp',
    'src/sm/sm_manifest.cpp',
    'src/sm/state_publication.cpp',
    'src/sm/ucm.cpp',
    'src/synchro/endpoint_stats.cpp',
    'src/synchro/protocol_types.cpp',
    'src/tracing/generated/json_schema_validation.cpp',
    'src/tracing/generated/json_schema_validation.hpp',
    'src/tracing/com_trace_sink_config.cpp',
    'src/tracing/record_format.cpp',
    'src/tracing/span_frame_format.cpp',
    'src/tracing/trace_daemon_config.cpp',
    'src/wire/can/can_channel_status.cpp',
    'src/wire/can/can_message.cpp',
    'src/wire/can/can_message_batch.cpp',
    'tools/nexigen-canview/model/can_view_model.cpp',
    'tools/nexigen-canview/model/canview_config.cpp',
    'tools/nexigen-canview/model/filter_criteria.cpp',
    'tools/nexigen-canview/model/overwrite_key.cpp',
    'tools/nexigen-canview/model/session_import.cpp',
    'tools/nexigen-canview/model/session_record.cpp',
    'tools/nexigen-canview/model/view_channel.cpp',
    'tools/nexigen-observe/src/generated/json_schema_validation.cpp',
    'tools/nexigen-observe/src/generated/json_schema_validation.hpp',
    'tools/nexigen-probe/src/generated/json_schema_validation.cpp',
    'tools/nexigen-probe/src/generated/json_schema_validation.hpp',
    'tools/nexigen-probe/src/probe_config_json.cpp',
    'tools/probe-protocol/src/probe_types.cpp',
    'include/nexigen/app/application_ports.hpp',
    'include/nexigen/com/pubsub/callback_progression.hpp',
    'include/nexigen/com/pubsub/raw_subscriber.hpp',
    'include/nexigen/com/pubsub/sample.hpp',
    'include/nexigen/com/pubsub/sample_mut.hpp',
    'include/nexigen/com/pubsub/variable_sample.hpp',
    'include/nexigen/com/pubsub/variable_sample_mut.hpp',
    'include/nexigen/com/pubsub/wait_set_attachment_id.hpp',
    'include/nexigen/com/pubsub/wait_set_guard.hpp',
    'include/nexigen/com/telemetry_spool.hpp',
    'include/nexigen/com/variable_payload_type.hpp',
    'include/nexigen/com/transport_backend.hpp',
    'include/nexigen/phm/health_state.hpp',
    'src/com/pubsub/error_mapping.hpp',
    'src/com/pubsub/raw_subscriber.cpp',
    'src/com/telemetry_spool.cpp',
    'src/exec/control/execution_manager_metric_sink_com.cpp',
    'src/com/backend/iceoryx2/error_mapping.cpp',
    'src/com/backend/iceoryx2/error_mapping.hpp',
    'src/com/backend/iceoryx2/raw_subscriber.cpp',
    'src/com/backend/iceoryx2/transport_backend.cpp',
    'src/com/backend/stub/transport_backend.cpp',
    'tools/nexigen-canview/CMakeLists.txt',
    'tools/nexigen-canview/tests/capture_test.cpp',
    'tools/nexigen-metrics-bridge/src/bridge_runtime.cpp',
}
GATE = REPO_ROOT / "cmake" / "check_quality_gates_docs.py"
SPEC = importlib.util.spec_from_file_location("check_quality_gates_docs", GATE)
gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gate)

BEGIN = gate.BEGIN_MARKER
END = gate.END_MARKER
DOC_REL = gate.SUMMARY_DOC
PREFIX = "# Fixture quality gates\n\nBefore the generated region.\n\n"
SUFFIX = "\nAfter the generated region stays byte-identical.\n"

EXPECTED = {
    "ratchet_rows": "7",
    "risk_rows": "3",
    "risk_tiers": "critical=1;standard=1;low=1",
    "traceability_bound_total": "5 / 8",
    "traceability_share_pct": "62.50",
    "traceability_floor_pct": "62.50",
    "traceability_residual": "3",
    "module_floor_measured": "demo=83.33/83.33;other=0.00/0.00",
    "tier_floor_target_measured": (
        "critical=100.00/100.00/2027-12-31/100.00;"
        "standard=75.00/75.00/-/75.00;low=0.00/0.00/-/0.00"),
    "scenario_map_rows": "5",
    "scenario_map_unique_annotations": "5",
    "scenario_headings_unique": "8",
    "header_closure_rows": "2",
    "test_size_rows": "0",
}


def _spec(scenarios: list[str]) -> str:
    lines = [
        "# Capability", "", "## Purpose", "", "Fixture capability.", "",
        "### Requirement: Fixture", "",
    ]
    for name in scenarios:
        lines.extend([
            f"#### Scenario: {name}", "",
            "- **WHEN** the fixture runs", "- **THEN** the scenario is bound", "",
        ])
    return "\n".join(lines)


def _write_fixture(root: Path) -> None:
    def write(relative: str, text: str) -> None:
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    write("openspec/specs/demo/alpha/spec.md", _spec(["A1", "A2", "A3", "A4"]))
    write("openspec/specs/demo/beta/spec.md", _spec(["B1", "B2"]))
    write("openspec/specs/other/gamma/spec.md", _spec(["G1", "G2"]))
    write(
        gate.RISK,
        gate.RISK_HEADER + "\n"
        "demo/alpha\tstandard\t50.0\tfixture alpha\n"
        "demo/beta\tcritical\t100.0\tfixture beta\n"
        "other/gamma\tlow\t0.0\tfixture gamma\n",
    )
    rows = [
        ("demo/alpha", "A1"), ("demo/alpha", "A2"), ("demo/alpha", "A3"),
        ("demo/beta", "B1"), ("demo/beta", "B2"),
    ]
    map_lines = [gate.MAP_HEADER]
    for index, (capability, scenario) in enumerate(rows, start=1):
        map_lines.append(
            f"{capability}\t{scenario}\tfixture_test\ttests/fixture_test.py\t{index}")
    write(gate.SCENARIO_MAP, "\n".join(map_lines) + "\n")
    write(
        gate.RATCHET,
        gate.RATCHET_HEADER + "\n"
        "coverage.total\t-\t90.0\t90.0\t-\t-\n"
        "traceability.scenario\t-\t62.50\t62.50\t-\t-\n"
        "traceability.scenario\tdemo\t83.33\t83.33\t-\t-\n"
        "traceability.scenario\tother\t0.0\t0.0\t-\t-\n"
        "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-\n"
        "traceability.scenario\ttier:standard\t75.0\t75.0\t-\t-\n"
        "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-\n",
    )
    write(
        gate.HEADER_CLOSURE,
        "# header\tbudget\tnote\n"
        "# fixture closure registry\n"
        "demo/a.hpp\t10\tfixture a\n"
        "demo/b.hpp\t20\tfixture b\n",
    )
    write(
        gate.TEST_SIZE,
        "# file\tbudget\tdeadline\treason\n"
        "# ceiling\t0\n",
    )
    body = "\n".join(gate.render_table(EXPECTED))
    write(DOC_REL, f"{PREFIX}{BEGIN}\n{body}\n{END}{SUFFIX}")


def _run_gate(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(GATE), "--root", str(root), *args],
        cwd=root, capture_output=True, text=True, timeout=60)


def _mutate_doc(root: Path, field: str, value: str) -> None:
    path = root / DOC_REL
    text = path.read_text(encoding="utf-8")
    pattern = re.compile(rf"^\| `{re.escape(field)}` \| .* \|$", re.M)
    match = pattern.search(text)
    if match is None:
        raise AssertionError(f"field {field} not in fixture document")
    path.write_text(
        text[:match.start()] + f"| `{field}` | {value} |" + text[match.end():],
        encoding="utf-8")


class QualityGatesDocsGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory(prefix="quality-gates-docs-test-")
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        _write_fixture(self.root)

    def fresh_root(self) -> Path:
        temp = tempfile.TemporaryDirectory(prefix="quality-gates-docs-fresh-")
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        _write_fixture(root)
        return root

    def assert_diagnostic(self, result: subprocess.CompletedProcess[str],
                          field: str, documented: str, computed: str) -> None:
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        pattern = (
            rf"docs/agents/quality-gates\.md:\d+: {re.escape(field)}: "
            rf"documented {re.escape(documented)}, computed {re.escape(computed)}")
        self.assertRegex(result.stdout, pattern)

    # @scenario quality/quality-gates-doc-parity#Current summary matches all authorities
    def test_current_summary_matches_all_authorities(self) -> None:
        clean = _run_gate(self.root)
        self.assertEqual(clean.returncode, 0, clean.stdout + clean.stderr)
        self.assertIn("ok (14 field(s) checked)", clean.stdout)
        text = (self.root / DOC_REL).read_text(encoding="utf-8")
        for field, value in EXPECTED.items():
            self.assertIn(f"| `{field}` | {value} |", text)
        live = _run_gate(REPO_ROOT)
        self.assertEqual(live.returncode, 0, live.stdout + live.stderr)

    # @scenario quality/quality-gates-doc-parity#Stale global totals, share, floor or residual fail
    def test_stale_global_fields_fail(self) -> None:
        cases = [
            ("traceability_bound_total", "4 / 8", "5 / 8"),
            ("traceability_share_pct", "49.99", "62.50"),
            ("traceability_floor_pct", "40.00", "62.50"),
            ("traceability_residual", "5", "3"),
            ("scenario_map_rows", "4", "5"),
            ("scenario_headings_unique", "7", "8"),
        ]
        for field, stale, computed in cases:
            with self.subTest(field=field):
                root = self.fresh_root()
                _mutate_doc(root, field, stale)
                result = _run_gate(root)
                self.assert_diagnostic(result, field, stale, computed)

    # @scenario quality/quality-gates-doc-parity#Stale module, tier or registry count fails
    def test_stale_module_tier_and_registry_fields_fail(self) -> None:
        cases = [
            ("module_floor_measured",
             "demo=83.33/83.34;other=0.00/0.00",
             "demo=83.33/83.33;other=0.00/0.00"),
            ("tier_floor_target_measured",
             "critical=100.00/100.00/2027-12-31/100.00;"
             "standard=75.00/75.00/-/74.00;low=0.00/0.00/-/0.00",
             EXPECTED["tier_floor_target_measured"]),
            ("ratchet_rows", "6", "7"),
            ("risk_rows", "225", "3"),
            ("risk_tiers", "critical=1;standard=71;low=1",
             "critical=1;standard=1;low=1"),
            ("header_closure_rows", "42", "2"),
            ("test_size_rows", "1", "0"),
            ("scenario_map_unique_annotations", "3", "5"),
        ]
        for field, stale, computed in cases:
            with self.subTest(field=field):
                root = self.fresh_root()
                _mutate_doc(root, field, stale)
                result = _run_gate(root)
                self.assert_diagnostic(result, field, stale, computed)
        fields, errors = gate.compute_fields(REPO_ROOT)
        self.assertEqual(errors, [])
        live = (REPO_ROOT / DOC_REL).read_text(encoding="utf-8")
        cases = [
            ("risk_rows", "225"),
            ("risk_tiers", "critical=103;standard=71;low=51"),
            ("header_closure_rows", "40"),
        ]
        for field, stale in cases:
            text = re.sub(
                rf"^\| `{re.escape(field)}` \| .* \|$",
                f"| `{field}` | {stale} |", live, flags=re.M)
            violations = gate.check_summary_text(text, fields)
            self.assertTrue(
                any(field in line and f"documented {stale}" in line
                    and f"computed {fields[field]}" in line for line in violations),
                violations)
        self.assertEqual(fields["header_closure_rows"], "42")

    # @scenario quality/quality-gates-doc-parity#Missing or malformed authority fails closed
    def test_missing_or_malformed_authority_fails_closed(self) -> None:
        def case(name: str, mutate, expected_text: str) -> None:
            with self.subTest(case=name):
                root = self.fresh_root()
                mutate(root)
                result = _run_gate(root)
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn(expected_text, result.stdout)

        case("missing ratchet", lambda root: (root / gate.RATCHET).unlink(),
             "quality/ratchet.tsv")
        case("missing spec map",
             lambda root: (root / gate.SCENARIO_MAP).unlink(),
             "quality/scenario-map.tsv")

        def bad_header(root: Path) -> None:
            path = root / gate.SCENARIO_MAP
            path.write_text(
                path.read_text(encoding="utf-8").replace(
                    gate.MAP_HEADER, "# wrong\theader", 1),
                encoding="utf-8")

        case("malformed map header", bad_header, "quality/scenario-map.tsv:1")

        def bad_risk(root: Path) -> None:
            path = root / gate.RISK
            path.write_text(
                path.read_text(encoding="utf-8")
                + "ghost/capability\tstandard\t10.0\tghost\n",
                encoding="utf-8")

        case("capability absent from specs", bad_risk, "ghost/capability")

        def malformed_risk_row(root: Path) -> None:
            path = root / gate.RISK
            path.write_text(
                path.read_text(encoding="utf-8")
                + "broken/row\tstandard\n",
                encoding="utf-8")

        case("malformed risk row", malformed_risk_row,
             "quality/traceability-risk.tsv:")

        def duplicate_heading(root: Path) -> None:
            path = root / "openspec/specs/demo/beta/spec.md"
            path.write_text(
                path.read_text(encoding="utf-8")
                + "\n#### Scenario: B1\n\n- **WHEN** duplicate\n- **THEN** rejected\n",
                encoding="utf-8")

        case("duplicate scenario heading", duplicate_heading,
             "duplicate scenario heading 'B1'")

        def malformed_closure(root: Path) -> None:
            path = root / gate.HEADER_CLOSURE
            path.write_text(
                path.read_text(encoding="utf-8") + "bad-row\tnot-an-int\tnote\n",
                encoding="utf-8")

        case("malformed closure row", malformed_closure,
             "cmake/header-closure-budget.tsv:")

        def malformed_test_size(root: Path) -> None:
            path = root / gate.TEST_SIZE
            path.write_text(
                path.read_text(encoding="utf-8").replace(
                    "# ceiling\t0", "# ceiling\tbad"),
                encoding="utf-8")

        case("malformed test-size ceiling", malformed_test_size,
             "cmake/test-size-budget.tsv:")

    # @scenario quality/quality-gates-doc-parity#Missing summary marker fails
    def test_missing_summary_marker_fails(self) -> None:
        root = self.fresh_root()
        path = root / DOC_REL
        path.write_text(
            path.read_text(encoding="utf-8").replace(END + "\n", "", 1),
            encoding="utf-8")
        result = _run_gate(root)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertRegex(
            result.stdout,
            r"docs/agents/quality-gates\.md:\d+: missing marker "
            + re.escape(END))

        root = self.fresh_root()
        path = root / DOC_REL
        path.write_text(
            path.read_text(encoding="utf-8").replace(BEGIN + "\n", "", 1),
            encoding="utf-8")
        result = _run_gate(root)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(DOC_REL + ":", result.stdout)
        self.assertIn("marker", result.stdout)
        self.assertIn(BEGIN, result.stdout)

    # @scenario quality/quality-gates-doc-parity#Duplicate, nested or unbalanced markers fail
    def test_duplicate_nested_and_unbalanced_markers_fail(self) -> None:
        def case(name: str, transform, needle: str) -> None:
            with self.subTest(case=name):
                root = self.fresh_root()
                path = root / DOC_REL
                original = path.read_text(encoding="utf-8")
                path.write_text(transform(original), encoding="utf-8")
                result = _run_gate(root)
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn(DOC_REL + ":", result.stdout)
                self.assertIn(needle, result.stdout)
                before = path.read_bytes()
                write_result = _run_gate(root, "--write")
                self.assertEqual(write_result.returncode, 1,
                                 write_result.stdout + write_result.stderr)
                self.assertEqual(path.read_bytes(), before)

        case("duplicate begin",
             lambda text: text.replace(BEGIN, f"{BEGIN}\n{BEGIN}", 1),
             "duplicate marker " + BEGIN)
        case("duplicate end",
             lambda text: text.replace(END, f"{END}\n{END}", 1),
             "duplicate marker " + END)
        case("nested begin",
             lambda text: text.replace(
                 "\n" + END, f"\n{BEGIN}\nnested\n{END}", 1),
             "duplicate marker " + BEGIN)
        case("end before begin",
             lambda text: text.replace(BEGIN, "PLACEHOLDER", 1)
             .replace(END, BEGIN, 1).replace("PLACEHOLDER", END, 1),
             "before " + BEGIN)
        case("unbalanced begin",
             lambda text: text.replace(END + "\n", "", 1),
             "missing marker " + END)
        case("stray end only",
             lambda text: PREFIX + END + SUFFIX,
             "unexpected marker " + END + " without " + BEGIN)

    # @scenario quality/quality-gates-doc-parity#Check mode is read-only on stale documents
    def test_check_mode_is_read_only_on_stale_documents(self) -> None:
        _mutate_doc(self.root, "traceability_share_pct", "49.99")
        path = self.root / DOC_REL
        before_bytes = path.read_bytes()
        before_mtime = path.stat().st_mtime_ns
        before_lines = len(path.read_text(encoding="utf-8").splitlines())
        result = _run_gate(self.root)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertEqual(path.read_bytes(), before_bytes)
        self.assertEqual(path.stat().st_mtime_ns, before_mtime)
        self.assertEqual(len(path.read_text(encoding="utf-8").splitlines()), before_lines)

    # @scenario quality/quality-gates-doc-parity#Write mode rewrites only the region and is idempotent
    def test_write_mode_rewrites_only_region_and_is_idempotent(self) -> None:
        path = self.root / DOC_REL
        _mutate_doc(self.root, "module_floor_measured", "stale")
        stale = path.read_text(encoding="utf-8")
        self.assertEqual(_run_gate(self.root).returncode, 1)
        written = _run_gate(self.root, "--write")
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        updated = path.read_text(encoding="utf-8")
        self.assertEqual(updated.split(BEGIN, 1)[0], stale.split(BEGIN, 1)[0])
        self.assertEqual(updated.split(END, 1)[1], stale.split(END, 1)[1])
        self.assertIn("| `module_floor_measured` | demo=83.33/83.33;other=0.00/0.00 |",
                      updated)
        self.assertEqual(_run_gate(self.root).returncode, 0)
        bytes_once = path.read_bytes()
        mtime_once = path.stat().st_mtime_ns
        second = _run_gate(self.root, "--write")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertIn("unchanged", second.stdout)
        self.assertEqual(path.read_bytes(), bytes_once)
        self.assertEqual(path.stat().st_mtime_ns, mtime_once)

    # @scenario quality/quality-gates-doc-parity#Shared static runner invokes the gate
    def test_shared_static_runner_invokes_gate(self) -> None:
        spec = importlib.util.spec_from_file_location(
            "quality_gate_runner", REPO_ROOT / "cmake" / "quality_gate_runner.py")
        runner = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(runner)
        labels = [label for label, _argv in runner.MANIFEST]
        self.assertIn("check_quality_gates_docs", labels)
        entry = dict(runner.MANIFEST)["check_quality_gates_docs"]
        self.assertEqual(Path(entry[-1]).as_posix(), "cmake/check_quality_gates_docs.py")
        shell = (REPO_ROOT / "scripts" / "run-quality-gates.sh").read_text(encoding="utf-8")
        self.assertIn("quality_gate_runner.py", shell)

    # @scenario quality/quality-gates-doc-parity#CI and local verdicts agree
    def test_ci_and_local_verdicts_agree(self) -> None:
        ci_text = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(encoding="utf-8")
        command = "python3 cmake/check_quality_gates_docs.py"
        self.assertIn(command, ci_text)
        local = subprocess.run(
            [sys.executable, "cmake/check_quality_gates_docs.py"],
            cwd=REPO_ROOT, capture_output=True, text=True, timeout=60)
        explicit = _run_gate(REPO_ROOT)
        self.assertEqual(local.returncode, explicit.returncode)
        self.assertEqual(local.stdout, explicit.stdout)
        self.assertEqual(local.returncode, 0, local.stdout + local.stderr)

    # @scenario quality/quality-gates-doc-parity#CTest registers the gate and fixture selftest
    def test_ctest_registers_gate_and_selftest(self) -> None:
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        for name in ("nexigen_quality_gates_docs_gate",
                     "nexigen_quality_gates_docs_gate_selftest"):
            self.assertGreaterEqual(cmake.count(f"add_test(NAME {name}"), 2, name)
            self.assertIn(
                f"set_tests_properties({name} PROPERTIES\n"
                f"        LABELS \"quality\" TIMEOUT 120)", cmake)
            self.assertIn(f"set_tests_properties({name} PROPERTIES\n"
                          f"        SKIP_RETURN_CODE 77 LABELS \"quality\" TIMEOUT 120)",
                          cmake)
        self.assertIn("cmake/check_quality_gates_docs.py", cmake)
        self.assertIn("tests/quality/quality_gates_docs_gate_test.py", cmake)
        spec = importlib.util.spec_from_file_location(
            "quality_gate_runner_again", REPO_ROOT / "cmake" / "quality_gate_runner.py")
        runner = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(runner)
        self.assertIn("check_quality_gates_docs", dict(runner.MANIFEST))

    # @scenario quality/quality-gates-doc-parity#Fixture scenarios cover success and every failure mode
    def test_fixture_scenarios_cover_all_spec_scenarios(self) -> None:
        source = Path(__file__).read_text(encoding="utf-8")
        marker = "@" + "scenario quality/quality-gates-doc-parity#"
        annotations = re.findall(
            r"^\s*#\s*" + re.escape(marker) + r"(.+?)\s*$", source, re.M)
        self.assertEqual(len(annotations), 20, sorted(annotations))
        spec_paths = [
            REPO_ROOT / "openspec/specs/quality/quality-gates-doc-parity/spec.md",
            REPO_ROOT / "openspec/changes/sync-stale-docs/specs/quality/"
            "quality-gates-doc-parity/spec.md",
        ]
        spec_path = next(path for path in spec_paths if path.is_file())
        headings = re.findall(
            r"^#### Scenario:\s*(.+?)\s*$",
            spec_path.read_text(encoding="utf-8"), re.M)
        self.assertEqual(sorted(annotations), sorted(headings))

    # @scenario quality/quality-gates-doc-parity#TODO parser summary matches the current build budget
    def test_todo_parser_summary_matches_build_budget(self) -> None:
        todo = (REPO_ROOT / "TODO.md").read_text(encoding="utf-8")
        budget = (REPO_ROOT / "quality" / "build-budget.tsv").read_text(encoding="utf-8")
        self.assertIn("json_reach_share\t1.5\t1.5", budget)
        self.assertIn("json_direct_carriers\t6\t6", budget)
        block_lines = todo.splitlines()
        optional_start = next(
            index for index, line in enumerate(block_lines)
            if line.startswith("- [ ] **Optional**") and "parser" in line.lower())
        optional_text = "\n".join(block_lines[optional_start:optional_start + 14])
        for needle in (
            "6", "1.5 %", "7 / 480",
            "chrono/composite_sink.hpp", "core/enum_traits.hpp",
            "core/json_field.hpp", "core/settings_io.hpp",
            "exec/instance/instance_file_io.hpp",
            "runtime/thread_management_json.hpp",
            "core/integrity/verified_file.hpp",
            "check_build_budget.py", "audit_json_carriers.py",
        ):
            self.assertIn(needle, optional_text, needle)
        for line in todo.splitlines():
            if line.startswith("- [ ]"):
                self.assertNotIn("17 direct carriers", line)
                self.assertNotIn("10.9 %", line)
        self.assertIn("31 → 17 direct carriers", todo)
        self.assertEqual(
            subprocess.run(
                [sys.executable, "cmake/check_build_budget.py", "--root", "."],
                cwd=REPO_ROOT, capture_output=True, text=True, timeout=60).returncode,
            0)
        self.assertEqual(
            subprocess.run(
                [sys.executable, "cmake/check_docs_links.py", "--root", "."],
                cwd=REPO_ROOT, capture_output=True, text=True, timeout=60).returncode,
            0)

    # @scenario quality/quality-gates-doc-parity#Quality-gates prose and duplicated active summaries match authorities
    def test_quality_gates_and_duplicated_summaries_match_authorities(self) -> None:
        stale_tokens = (
            "2 898 / 5 736", "50.52 %", "239 risk floors", "225 rows",
            "standard (71)", "42 budgeted", "1 897 / 4 769", "39.78 %",
            "206/206", "2 872", "27 check_*.py", "30 проверок",
        )
        paths = (
            "docs/agents/quality-gates.md",
            "docs/architecture.md",
            "docs/project-brief.md",
            "docs/project-overview.md",
            "docs/project-overview-rus.md",
        )
        for relative in paths:
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            for token in stale_tokens:
                self.assertNotIn(token, text, (relative, token))
            self.assertIn("ADR 0124", text, relative)
        for relative in paths[1:]:
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            self.assertIn("quality-gates.md", text, relative)
        architecture = (REPO_ROOT / "docs/architecture.md").read_text(encoding="utf-8")
        rus = (REPO_ROOT / "docs/project-overview-rus.md").read_text(encoding="utf-8")
        self.assertIn("40", architecture)
        self.assertIn("40", rus)
        quality_gates_doc = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in ("CMake-indexed tool-local test sources",
                       "standard zero-floor", "ADR 0142",
                       "standard_scenario_traceability_test"):
            self.assertIn(needle, quality_gates_doc, needle)

    # @scenario quality/quality-gates-doc-parity#Historical analysis snapshots are visibly marked
    def test_historical_analysis_snapshots_are_marked(self) -> None:
        allowlist = (REPO_ROOT / "cmake" / "docs-drift-allowlist.txt").read_text(encoding="utf-8")
        for path in ("docs/project-analysis.md", "docs/code-analysis-2026-11-03.md"):
            self.assertIn(f"historical\t{path}\t", allowlist)
        analysis = (REPO_ROOT / "docs/project-analysis.md").read_text(encoding="utf-8")
        top = "\n".join(analysis.splitlines()[:18])
        self.assertRegex(top, r"(?i)historical snapshot")
        for needle in ("2026-11-01", "README.md", "architecture.md",
                       "quality-gates.md", "ratchet.tsv", "scenario-map.tsv"):
            self.assertIn(needle, top, needle)
        code = (REPO_ROOT / "docs/code-analysis-2026-11-03.md").read_text(encoding="utf-8")
        top_code = "\n".join(code.splitlines()[:18])
        self.assertRegex(top_code, r"(?i)историческ|historical")
        for needle in ("2026-11-03", "README.md", "architecture.md",
                       "quality-gates.md", "ratchet.tsv", "scenario-map.tsv"):
            self.assertIn(needle, top_code, needle)

    # @scenario quality/quality-gates-doc-parity#initial_spec is removed and active references resolve
    def test_initial_spec_removed_and_active_references_resolve(self) -> None:
        self.assertFalse((REPO_ROOT / "initial_spec").exists())
        tracked = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "ls-files", "initial_spec"],
            capture_output=True, text=True, timeout=60)
        self.assertEqual(tracked.stdout.strip(), "")
        references = (
            "docs/em-deferred.md",
            "docs/platform-ideas/suite-platform-orchestration/reasoning.md",
            "docs/platform-ideas/suite-platform-orchestration/explorations/01-initial-analysis.md",
        )
        for relative in references:
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            self.assertNotRegex(text, r"`initial_spec/[^`]*`", relative)
            self.assertIn("0125", text, relative)
            self.assertRegex(text, r"(?i)git|гит|истори|history|history|удал|removed", relative)
        result = subprocess.run(
            [sys.executable, "cmake/check_docs_links.py", "--root", "."],
            cwd=REPO_ROOT, capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/quality-gates-doc-parity#New capability binds at floor 100 without lowering floors
    def test_new_capability_binds_at_floor_100(self) -> None:
        risk = (REPO_ROOT / "quality" / "traceability-risk.tsv").read_text(encoding="utf-8")
        row = next(
            line for line in risk.splitlines()
            if line.startswith("quality/quality-gates-doc-parity\t"))
        self.assertTrue(row.startswith("quality/quality-gates-doc-parity\tstandard\t100.0\t"))
        self.assertIn("20/20", row)
        trace = (REPO_ROOT / "quality" / "traceability.tsv").read_text(encoding="utf-8")
        trace_row = next(
            line for line in trace.splitlines()
            if line.startswith("quality/quality-gates-doc-parity\t"))
        self.assertIn("nexigen_quality_gates_docs_gate", trace_row)
        self.assertIn("nexigen_quality_gates_docs_gate_selftest", trace_row)
        for command in (
            ["cmake/check_traceability.py", "--root", "."],
            ["cmake/gen_scenario_map.py", "--check"],
            ["cmake/check_ratchet.py", "--root", "."],
        ):
            result = subprocess.run(
                [sys.executable, *command], cwd=REPO_ROOT,
                capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        facts_paths = [
            REPO_ROOT / "openspec/changes/sync-stale-docs/expected-facts.tsv",
            *sorted((REPO_ROOT / "openspec/changes/archive").glob(
                "*-sync-stale-docs/expected-facts.tsv")),
        ]
        facts_path = next(path for path in facts_paths if path.is_file())
        changes = {}
        for line in facts_path.read_text(encoding="utf-8").splitlines()[1:]:
            if not line.strip():
                continue
            key, before, after = line.split("\t")
            if before != after:
                changes[key] = (before, after)
        self.assertEqual(changes, {
            "capabilities": ("242", "243"),
            "requirements": ("1901", "1906"),
            "scenarios": ("5796", "5816"),
            "adrs": ("123", "124"),
            "archived_changes": ("415", "416"),
        })
        map_text = (REPO_ROOT / "quality" / "scenario-map.tsv").read_text(encoding="utf-8")
        bound = [line for line in map_text.splitlines()
                 if line.startswith("quality/quality-gates-doc-parity\t")]
        self.assertEqual(len(bound), 20)

    # @scenario quality/quality-gates-doc-parity#ADR and documentation record the decision and gate usage
    def test_adr_and_documentation_record_decision_and_usage(self) -> None:
        adr = (REPO_ROOT / "docs/adr/0125-quality-gates-doc-parity.md").read_text(
            encoding="utf-8")
        for needle in (
            "Accepted", "2026-12-28", BEGIN, END, "quality-gates-summary",
            "check_quality_gates_docs.py", "--write", "quality/ratchet.tsv",
            "quality/traceability-risk.tsv", "quality/scenario-map.tsv",
            "initial_spec", "git", "Rejected alternatives", "Verification",
        ):
            self.assertIn(needle.lower(), adr.lower(), needle)
        self.assertIn("0125-quality-gates-doc-parity.md",
                      (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        quality_gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        for needle in (BEGIN, END, "--write", "ADR 0125",
                       "nexigen_quality_gates_docs_gate_selftest",
                       "check_quality_gates_docs.py"):
            self.assertIn(needle, quality_gates)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("sync-stale-docs", changelog)
        self.assertIn("ADR 0125", changelog)
        spec_paths = [
            REPO_ROOT / "openspec/specs/quality/quality-gates-doc-parity/spec.md",
            REPO_ROOT / "openspec/changes/sync-stale-docs/specs/quality/"
            "quality-gates-doc-parity/spec.md",
        ]
        spec = next(path for path in spec_paths if path.is_file()).read_text(
            encoding="utf-8")
        self.assertIn("quality-gates-summary:begin", spec)
        self.assertIn("initial_spec", spec)

    # @scenario quality/quality-gates-doc-parity#Active summary sweep leaves no known stale numeric claims
    def test_active_summary_sweep_leaves_no_stale_claims(self) -> None:
        stale_tokens = (
            "2 898 / 5 736", "2 898 / 5 736 scenarios", "50.52 %",
            "239 risk floors", "225 rows", "standard (71)", "42 budgeted",
            "1 897 / 4 769", "39.78 %", "206/206", "2 872",
            "27 check_*.py", "30 проверок",
        )
        excluded = {
            "docs/project-analysis.md",
            "docs/code-analysis-2026-11-03.md",
            "docs/header-compilation-audit.md",
            "docs/em-deferred.md",
            # The parity contract itself names the audited regression tokens.
            "openspec/specs/quality/quality-gates-doc-parity/spec.md",
        }
        paths: list[Path] = [
            REPO_ROOT / "README.md", REPO_ROOT / "TODO.md",
            REPO_ROOT / "GLOSSARY.md", REPO_ROOT / "GLOSSARY_RUS.md",
        ]
        paths.extend(sorted((REPO_ROOT / "docs").rglob("*.md")))
        paths.extend(sorted((REPO_ROOT / "openspec" / "specs").rglob("*.md")))
        checked = 0
        for path in paths:
            relative = path.relative_to(REPO_ROOT).as_posix()
            if relative in excluded or relative.startswith("docs/adr/"):
                continue
            if relative.startswith("docs/platform-ideas/"):
                continue
            text = path.read_text(encoding="utf-8")
            for token in stale_tokens:
                self.assertNotIn(token, text, (relative, token))
            checked += 1
        self.assertGreater(checked, 20)
        summary_owners = [
            path.relative_to(REPO_ROOT).as_posix()
            for path in (REPO_ROOT / "docs").rglob("*.md")
            if path.relative_to(REPO_ROOT).as_posix() not in excluded
            and not path.relative_to(REPO_ROOT).as_posix().startswith("docs/adr/")
            and BEGIN in path.read_text(encoding="utf-8")
        ]
        self.assertEqual(summary_owners, ["docs/agents/quality-gates.md"])

    # @scenario quality/quality-gates-doc-parity#Final static gates, quality tests and matrix pass
    def test_final_static_gates_quality_tests_and_matrix_ready(self) -> None:
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(encoding="utf-8")
        for tier in ("ci", "coverage", "coverage-com"):
            self.assertIn(tier, validate)
        matrix = (REPO_ROOT / "quality" / "test-matrix.tsv").read_text(encoding="utf-8")
        rows = [line for line in matrix.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 8)
        self.assertEqual(
            {row.split("\t")[0] for row in rows},
            {"debug-nocom", "debug-com", "release-nocom", "release-com",
             "tsan-nocom", "tsan-com", "asan-nocom", "asan-com"})
        self.assertTrue((REPO_ROOT / "scripts" / "run-test-matrix.sh").is_file())
        closure_diff = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "diff", "--unified=0", "--",
             "cmake/header-closure-budget.tsv"],
            capture_output=True, text=True, timeout=60)
        for line in closure_diff.stdout.splitlines():
            if not line.startswith(("+", "-")) or line.startswith(("+++", "---")):
                continue
            self.assertTrue(
                line.startswith(("+app/application_events.hpp\t49\t",
                                 "+logging/com_logger.hpp\t49\t",
                                 "-logging/iceoryx2_logger.hpp\t49\t",
                                 "+app/detail/com_policy_impl.hpp\t141\t",
                                 "-app/detail/iceoryx2_policy_impl.hpp\t141\t",
                                 "+app/policies/com_policy.hpp\t10\t",
                                 "-app/policies/iceoryx2_policy.hpp\t10\t")),
                (line, closure_diff.stdout))
        diff = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "diff", "--quiet", "--",
             "cmake/test-size-budget.tsv"])
        self.assertEqual(diff.returncode, 0, "cmake/test-size-budget.tsv")
        budget_diff = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "diff", "--unified=0", "--",
             "quality/build-budget.tsv"],
            capture_output=True, text=True, timeout=60)
        changed_lines = [line for line in budget_diff.stdout.splitlines()
                         if line.startswith(("+", "-"))
                         and not line.startswith(("+++", "---"))]
        for line in changed_lines:
            self.assertTrue(line[1:].startswith(("header_ratio\t", "public_headers\t",
                                                 "json_reach_share\t",
                                                 "header_closure_over_50\t")),
                            (line, budget_diff.stdout))
        production = subprocess.run(
            ["git", "-C", str(REPO_ROOT), "diff", "--name-only", "--",
             "include", "src", "tools"],
            capture_output=True, text=True, timeout=60)
        allowed = (
            r"^include/nexigen/core/http_parse\.hpp$|"
            r"^src/chrono/civil_time\.cpp$|"
            r"^include/nexigen/exec/process/detail/path_utils\.hpp$|"
            r"^tools/nexigen-canvbus/main\.cpp$|"
            r"^tools/nexigen-logd/(?:main\.cpp|logd_[a-z]+\.(?:cpp|hpp)|storage_exit_test\.sh)$|"
            r"^tools/nexigen-export/(?:main\.cpp|export_[a-z]+\.(?:cpp|hpp)|"
            r"export_cli_test\.cpp|cli_errors_test\.sh|mcap_output_test\.cpp)$|"
            r"^tools/(?:host-facts|nexigen-logview|nexigen-metrics-bridge)/CMakeLists\.txt$|"
            r"^tools/host-facts/src/host_parsers_proc(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/nexigen-logview/model/log_view_model(?:_[a-z]+)?\.cpp$|"
            r"^tools/viewer-common/tests/viewer_common(?:_ui)?_test\.cpp$|"
            r"^include/nexigen/hub/|^src/hub/|^tools/CMakeLists\.txt$|^tools/nexigen-hub/|"
            r"^src/[^/]+/CMakeLists\.txt$|"
            r"^src/[^/]+/com/CMakeLists\.txt$|"
            r"^src/[^/]+/generated/json_schema_validation\.(?:hpp|cpp)$|"
            r"^tools/nexigen-(?:observe|probe)/CMakeLists\.txt$|"
            r"^tools/nexigen-(?:observe|probe)/src/generated/"
            r"json_schema_validation\.(?:hpp|cpp)$|"
            r"^tools/json-contracts/generated/"
            r"json_schema_production_descriptors\.tsv$|"
            r"^src/com/(?:event_time_source|event_sequence_tracker)\.cpp$|"
            r"^include/nexigen/com/event/(?:event_consumer|event_consumer_set|event_header|event_producer)\.hpp$|"
            r"^include/nexigen/com/event_(?:sequence_tracker|time_source)\.hpp$|"
            r"^include/nexigen/synchro/detail/sync_(?:consumer|generator)_impl\.hpp$|"
            r"^include/nexigen/synchro/sync_faults\.hpp$|"
            r"^include/nexigen/(?:chrono/timestamp|metrics/gauge)\.hpp$|"
            r"^include/nexigen/synchro/detail/sync_consumer_impl\.hpp$|"
            r"^src/(?:synchro/endpoint_stats|metrics/snapshot_format)\.cpp$|"
            r"^include/nexigen/sm/(?:sm_manifest|transition_preparation)\.hpp$|"
            r"^src/(?:chrono/(?:utc_offset|time_base_host_domain)|"
            r"exec/control/(?:platform_controls|execution_manager_logging)|"
            r"wire/can/can_message)\.cpp$|"
            r"^include/nexigen/(?:app/(?:application|telemetry_core|telemetry_identity|"
            r"detail/com_policy_impl|policies/com_policy)\.hpp|core/app_id\.hpp|"
            r"exec/(?:control/(?:execution_manager_metrics|execution_manager_metric_sink)|"
            r"suite/metrics_bridge_config)\.hpp|"
            r"logging/(?:async_worker|com_logger|com_sink|com_sink_settings|log_frame|"
            r"log_service_options|logger_cold_path|logger_core|logger_options|settings|throttle_config)\.hpp|"
            r"metrics/(?:com_metric_sink|com_metric_sink_config|com_metric_sink_settings|"
            r"metric_frame|metric_gap_reason|metric_provider|metric_validity|"
            r"metrics_settings)\.hpp|"
            r"tracing/(?:com_trace_sink|com_trace_sink_config|com_trace_sink_settings|"
            r"span_frame|span_record|trace_header|tracer_provider|tracing_settings)\.hpp)$|"
            r"^src/(?:app/(?:application_com|command_line|telemetry_core_COM)\.cpp|"
            r"exec/(?:control/(?:execution_manager|execution_manager_logging|"
            r"execution_manager_metric_sink_com)|instance/instance_lifecycle|"
            r"suite/suite_telemetry_profile)\.cpp|"
            r"logging/(?:com_logger_config|com_sink_settings|settings|logger_config_validation)\.cpp|"
            r"metrics/(?:com_metric_sink_config|com_metric_sink_settings|metrics_settings)\.cpp|"
            r"tracing/(?:com/com_trace_sink_json|com_trace_sink_config|"
            r"com_trace_sink_settings|tracing_settings)\.cpp|"
            r"logging/logger_config_validation\.hpp|metrics/metric_config_validation\.hpp|"
            r"tracing/tracing_config_validation\.hpp|"
            r"logging/settings_staging\.hpp|metrics/settings_staging\.hpp|"
            r"tracing/settings_staging\.hpp)$|"
            r"^tools/(?:nexigen-chronod/chronod_telemetry\.hpp|"
            r"nexigen-logd/logd_[a-z]+\.(?:cpp|hpp)|"
            r"nexigen-metrics-bridge/(?:include/nexigen/tools/bridge/bridge_publisher\.hpp|"
            r"src/bridge_runtime(?:_[a-z]+)?\.(?:cpp|hpp)|tests/bridge_publisher_test\.cpp)|"
            r"nexigen-metricsd/(?:main\.cpp|(?:cli|frames|smoke)_test\.sh)|nexigen-phmd/main\.cpp|"
            r"nexigen-sm/(?:sm_telemetry\.hpp|sm_(?:options|state|transitions|channels|runtime)\.(?:cpp|hpp))|"
            r"json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors\.hpp|"
            r"json-contracts/generated/json_schema_descriptors\.tsv)$|"
            r"^tools/nexigen-(?:phmd|sm)/main\.cpp$|"
            r"^tools/probe-protocol/CMakeLists\.txt$|"
            r"^tools/probe-protocol/src/probe_codec(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/probe-protocol/src/probe_types(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/nexigen-observe/src/live/live_model(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/nexigen-probe/src/probe_service(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/nexigen-probe/src/probe_cli(?:_[a-z]+)?\.(?:cpp|hpp)$|"
            r"^tools/nexigen-observe/src/http/(?:http_server|observe_http_[a-z]+)\.(?:cpp|hpp)$|"
            r"^tools/nexigen-observe/tests/guard_test\.sh$|"
            r"^tools/nexigen-phmd/phmd_[a-z]+\.(?:cpp|hpp)$|"
            r"^tools/nexigen-recd/(?:main\.cpp|recd_[a-z]+\.(?:cpp|hpp))$")
        changed_paths = [path for path in production.stdout.splitlines() if path]
        for path in changed_paths:
            if path in MIGRATED_SURFACE_CHANGES:
                continue
            self.assertRegex(path, allowed)
        specs = subprocess.run(
            ["openspec", "validate", "--specs", "--strict"],
            cwd=REPO_ROOT, capture_output=True, text=True, timeout=120)
        self.assertEqual(specs.returncode, 0, specs.stdout + specs.stderr)


if __name__ == "__main__":
    unittest.main()
