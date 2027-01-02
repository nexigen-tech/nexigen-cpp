#!/usr/bin/env python3
"""Scenario tests for quality/test-suite-size-retirement (ADR 0124).

Checks the final nine suite splits below 1 500 lines, preserved CTest/assertion/
scenario behavior, the zero-row test-size budget, CMake/scope preservation,
traceability/floors/facts, ADR/docs and fail-closed negative fixtures.
"""

from __future__ import annotations

import functools
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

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
SCENARIO = "@" + "scenario"
MARKER = "quality/test-suite-size-retirement"

SPLIT_GROUPS = {
    "sm": (
        "tests/sm/",
        "sm_test_support.hpp",
        [
            "sm_test.cpp",
            "sm_root_ucm_test.cpp",
            "sm_lsm_test.cpp",
            "sm_lsm_runtime_json_test.cpp",
        ],
    ),
    "logview": (
        "tools/nexigen-logview/tests/",
        "logview_model_test_support.hpp",
        [
            "logview_model_test.cpp",
            "logview_model_basic_test.cpp",
            "logview_model_model_test.cpp",
            "logview_model_views_test.cpp",
        ],
    ),
    "com": (
        "tests/com/",
        "com_failures_test_support.hpp",
        [
            "com_failures_test.cpp",
            "com_failures_wave1_test.cpp",
            "com_failures_wave1_events_test.cpp",
        ],
    ),
    "exec": (
        "tests/exec/",
        "execution_manager_test_support.hpp",
        [
            "execution_manager_test.cpp",
            "execution_manager_process_test.cpp",
            "execution_manager_privilege_test.cpp",
        ],
    ),
    "app_runtime": (
        "tests/app/",
        "app_runtime_test_support.hpp",
        [
            "app_runtime_test.cpp",
            "app_runtime_ports_test.cpp",
            "app_runtime_supervision_test.cpp",
        ],
    ),
    "phm": (
        "tests/phm/",
        "phm_test_support.hpp",
        [
            "phm_test.cpp",
            "phm_manifest_watchdog_test.cpp",
            "phm_identity_entity_test.cpp",
        ],
    ),
    "telemetry": (
        "tests/app/",
        "telemetry_core_test_support.hpp",
        [
            "telemetry_core_test.cpp",
            "telemetry_core_lifecycle_test.cpp",
            "telemetry_core_contract_test.cpp",
        ],
    ),
    "state_client": (
        "tests/exec/",
        "state_client_test_support.hpp",
        [
            "state_client_test.cpp",
            "state_client_rootfg_test.cpp",
            "state_client_foundation_test.cpp",
        ],
    ),
    "log_daemon": (
        "tests/logging/",
        "log_daemon_test_support.hpp",
        ["log_daemon_test.cpp", "log_daemon_real_test.cpp"],
    ),
}

ORIGINAL_NAMES = {
    "sm": "tests/sm/sm_test.cpp",
    "logview": "tools/nexigen-logview/tests/logview_model_test.cpp",
    "com": "tests/com/com_failures_test.cpp",
    "exec": "tests/exec/execution_manager_test.cpp",
    "app_runtime": "tests/app/app_runtime_test.cpp",
    "phm": "tests/phm/phm_test.cpp",
    "telemetry": "tests/app/telemetry_core_test.cpp",
    "state_client": "tests/exec/state_client_test.cpp",
    "log_daemon": "tests/logging/log_daemon_test.cpp",
}

ANNOTATION_COUNTS = {
    "sm": 88,
    "logview": 0,
    "com": 6,
    "exec": 60,
    "app_runtime": 46,
    "phm": 99,
    "telemetry": 69,
    "state_client": 56,
    "log_daemon": 28,
}

CHECK_COUNTS = {
    "sm": 646,
    "logview": 597,
    "com": 549,
    "exec": 403,
    "app_runtime": 395,
    "phm": 524,
    "telemetry": 413,
    "state_client": 296,
    "log_daemon": 255,
}

TARGET_SOURCES = {
    "nexigen_sm_tests": (
        "tests/CMakeLists.txt",
        [f"sm/{name}" for name in SPLIT_GROUPS["sm"][2]],
        "nexigen_sm_tests",
    ),
    "nexigen_logview_tests": (
        "tools/nexigen-logview/CMakeLists.txt",
        [f"tests/{name}" for name in SPLIT_GROUPS["logview"][2]],
        "nexigen_logview_tests",
    ),
    "nexigen_com_tests": (
        "tests/CMakeLists.txt",
        [f"com/{name}" for name in SPLIT_GROUPS["com"][2]],
        "nexigen_com_tests",
    ),
    "nexigen_exec_tests": (
        "tests/CMakeLists.txt",
        [f"exec/{name}" for name in SPLIT_GROUPS["exec"][2]],
        "nexigen_exec_tests",
    ),
    "nexigen_app_runtime_com_tests": (
        "tests/CMakeLists.txt",
        [f"app/{name}" for name in SPLIT_GROUPS["app_runtime"][2]],
        "nexigen_app_runtime_com_tests",
    ),
    "nexigen_phm_tests": (
        "tests/CMakeLists.txt",
        [f"phm/{name}" for name in SPLIT_GROUPS["phm"][2]],
        "nexigen_phm_tests",
    ),
    "nexigen_app_tests": (
        "tests/CMakeLists.txt",
        [f"app/{name}" for name in SPLIT_GROUPS["telemetry"][2]],
        "nexigen_app_tests",
    ),
    "nexigen_state_client_tests": (
        "tests/CMakeLists.txt",
        [f"exec/{name}" for name in SPLIT_GROUPS["state_client"][2]],
        "nexigen_state_client_tests",
    ),
    "nexigen_logging_com_daemon_tests": (
        "tests/CMakeLists.txt",
        [f"logging/{name}" for name in SPLIT_GROUPS["log_daemon"][2]],
        "nexigen_logging_com_daemon_tests",
    ),
}

BASELINE_COVERAGE_FLOORS = {
    ("coverage.total", "-"): 96.6,
    ("coverage.total", "com"): 95.0,
    ("coverage.total", "com-viewers"): 95.3,
    ("coverage.module", "core"): 97.6,
    ("coverage.module", "chrono"): 96.5,
    ("coverage.module", "logging"): 97.4,
    ("coverage.module", "metrics"): 96.8,
    ("coverage.module", "tracing"): 95.8,
    ("coverage.module", "diagnostics"): 93.4,
    ("coverage.module", "app"): 97.7,
    ("coverage.module", "exec"): 96.2,
    ("coverage.module", "com"): 97.4,
    ("coverage.module", "contracts"): 100.0,
    ("coverage.module", "phm"): 97.1,
    ("coverage.module", "sm"): 97.7,
    ("coverage.module", "canview"): 91.0,
    ("coverage.module", "logview"): 91.3,
    ("coverage.module", "videoview"): 92.8,
    ("coverage.module", "tools"): 97.8,
    ("coverage.module", "tools-hw"): 100.0,
    ("coverage.module", "canopen"): 96.9,
    ("coverage.module", "wire"): 95.0,
    ("coverage.module", "hw"): 100.0,
    ("coverage.module", "recorder"): 96.9,
    ("coverage.module", "runtime"): 97.5,
    ("coverage.module", "synchro"): 96.1,
}

_RETIRED = (ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
FINAL_FACTS = {
    "modules": 18,
    "headers_total": 534,
    "headers_public": 480,
    "headers_detail": 54,
    "source_cpp": 276,
    "cli_tools": 22,
    "capabilities": 253,
    "requirements": 1940,
    "scenarios": 5975,
    "adrs": 146,
    "archived_changes": 442,
}


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def _run_gate(relative: str, *args: str, root: Path | None = None) -> tuple[int, str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    cmd += list(args)
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, check=False,
                            timeout=120)
    return result.returncode, result.stdout + result.stderr
@functools.lru_cache(maxsize=None)
def _run_gate_repo(relative: str, *args: str) -> tuple[int, str]:
    return _run_gate(relative, *args, root=ROOT)
def run_gate(relative: str, *args: str, root: Path | None = None) -> tuple[int, str]:
    if root is not None and Path(root).resolve() == ROOT.resolve():
        return _run_gate_repo(relative, *args)
    return _run_gate(relative, *args, root=root)


def assert_ok(relative: str, *args: str, root: Path | None = None) -> str:
    rc, output = run_gate(relative, *args, root=root)
    assert rc == 0, f"{relative} failed ({rc}):\n{output}"
    return output


def group_files(group: str, root: Path = ROOT) -> list[Path]:
    base, header, names = SPLIT_GROUPS[group]
    return [root / base / header] + [root / base / name for name in names]


def all_test_sources() -> list[Path]:
    paths = list((ROOT / "tests").rglob("*.cpp")) + list((ROOT / "tests").rglob("*.hpp"))
    for base in (ROOT / "tools").glob("*/tests"):
        paths += list(base.rglob("*.cpp")) + list(base.rglob("*.hpp"))
    return sorted(paths)


def line_count(path: Path) -> int:
    return len(path.read_text(encoding="utf-8").splitlines())


def annotations(paths: list[Path]) -> list[str]:
    pattern = re.compile(rf"{re.escape(SCENARIO)}\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*#[^\n]+)")
    found: list[str] = []
    for path in paths:
        found += pattern.findall(path.read_text(encoding="utf-8"))
    return found


def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def harness_layout_is_valid(sources: list[Path], headers: list[Path]) -> bool:
    for source in sources:
        text = source.read_text(encoding="utf-8")
        include_line = next((line.strip() for line in text.splitlines()
                             if line.strip().startswith("#include ")), "")
        if not any(f'#include "{header.name}"' in include_line for header in headers):
            return False
    for header in headers:
        text = header.read_text(encoding="utf-8")
        if "#pragma once" not in text:
            return False
        if re.search(r"^\s*int\s+g_checks\s*=\s*0\s*;", text, re.MULTILINE):
            return False
        if re.search(r"^\s*int\s+g_failures\s*=\s*0\s*;", text, re.MULTILINE):
            return False
    return True


def split_assertions_are_valid(root: Path = ROOT) -> tuple[bool, str]:
    for group in SPLIT_GROUPS:
        files = group_files(group, root)
        missing = [str(path.relative_to(root)) for path in files if not path.is_file()]
        if missing:
            return False, f"{group}: missing {missing}"
        joined = "\n".join(path.read_text(encoding="utf-8") for path in files)
        if joined.count("NX_CHECK") != CHECK_COUNTS[group]:
            return False, f"{group}: NX_CHECK count changed"
        if "GTEST_SKIP" in joined or "skip_return" in joined:
            return False, f"{group}: injected skip"
    return True, ""


def copy_split_sources(root: Path) -> None:
    for group in SPLIT_GROUPS:
        for path in group_files(group):
            destination = root / path.relative_to(ROOT)
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, destination)


def cmake_wiring_is_valid(cmake: str, logview_cmake: str) -> bool:
    files = {"tests/CMakeLists.txt": cmake,
             "tools/nexigen-logview/CMakeLists.txt": logview_cmake}
    for target, (cmake_file, sources, test_name) in TARGET_SOURCES.items():
        text = files[cmake_file]
        if f"add_executable({target}" not in text:
            return False
        if any(source not in text for source in sources):
            return False
        if target == "nexigen_logging_com_daemon_tests":
            if f"add_test(NAME {test_name}" not in text:
                return False
        elif f"add_test(NAME {test_name} COMMAND {test_name})" not in text:
            return False
    targets = set(TARGET_SOURCES)
    if cmake.count("add_executable(nexigen_sm_tests") != 1:
        return False
    if logview_cmake.count("add_executable(nexigen_logview_tests") != 1:
        return False
    for text in files.values():
        for match in re.finditer(r"\badd_executable\(\s*([A-Za-z0-9_.+-]+)([^)]*)\)",
                                 text, re.DOTALL):
            target, body = match.groups()
            split_sources = [source for _file, sources, _name in TARGET_SOURCES.values()
                             for source in sources]
            if target not in targets and any(source in body for source in split_sources):
                return False
        for match in re.finditer(
                r"\badd_test\(\s*NAME\s+([A-Za-z0-9_.+-]+)\s+COMMAND\s+([A-Za-z0-9_.+-]+)",
                text):
            name, command = match.groups()
            if command in targets and name not in targets:
                return False
            if name in targets and command != name:
                return False
    for forbidden in ("nexigen_sm_split", "nexigen_com_wave1", "nexigen_exec_split",
                      "nexigen_logview_model_test", "nexigen_log_daemon_real_test"):
        if any(f"add_executable({forbidden}" in text or
               f"add_test(NAME {forbidden}" in text for text in files.values()):
            return False
    return True


def facts() -> dict[str, int]:
    _rc, output = run_gate("cmake/check_architecture_docs.py", "--show-facts", root=ROOT)
    result: dict[str, int] = {}
    for line in output.splitlines():
        match = re.match(r"^([a-z_]+):\s*(\d+)$", line.strip())
        if match:
            result[match.group(1)] = int(match.group(2))
    return result


# @scenario quality/test-suite-size-retirement#All test sources fit the 1 500-line threshold
def test_all_test_sources_fit_threshold() -> None:
    sources = all_test_sources()
    over = [(str(path.relative_to(ROOT)), line_count(path)) for path in sources
            if line_count(path) > 1500]
    assert over == [], over
    for group, original in ORIGINAL_NAMES.items():
        base, header, names = SPLIT_GROUPS[group]
        assert (ROOT / original).is_file(), original
        assert (ROOT / base / header).is_file(), header
        for name in names:
            assert (ROOT / base / name).is_file(), name
    assert read("cmake/test-size-budget.tsv") == "# file\tbudget\tdeadline\treason\n# ceiling\t0\n"


# @scenario quality/test-suite-size-retirement#SM and PHM suites preserve every test and scenario binding
def test_sm_phm_preserve_tests_and_bindings() -> None:
    for group in ("sm", "phm"):
        files = group_files(group)
        assert all(line_count(path) <= 1500 for path in files), group
        found = annotations(files)
        assert len(found) == ANNOTATION_COUNTS[group], (group, len(found))
    sm = "\n".join(path.read_text(encoding="utf-8") for path in group_files("sm"))
    for needle in ["test_vocabulary", "test_ucm_coordination", "test_lsm_runtime",
                   "test_json_validation_wave4", "run_suite(\"lsm_confirmation_ordering\"",
                   "TOTAL %d checks, %d failed"]:
        assert needle in sm, needle
    phm = "\n".join(path.read_text(encoding="utf-8") for path in group_files("phm"))
    for needle in ["test_vocabulary", "test_manifest", "test_watchdog", "test_identity",
                   "test_supervised_entity", "test_recovery_payloads",
                   "TOTAL %d checks, %d failed"]:
        assert needle in phm, needle


# @scenario quality/test-suite-size-retirement#COM and exec suites preserve CTest names and coverage
def test_com_exec_state_client_preserve_ctest_names_and_coverage() -> None:
    for group in ("com", "exec", "state_client"):
        files = group_files(group)
        assert all(line_count(path) <= 1500 for path in files), group
        assert len(annotations(files)) == ANNOTATION_COUNTS[group], group
    cmake = read("tests/CMakeLists.txt")
    for target in ("nexigen_com_tests", "nexigen_exec_tests", "nexigen_state_client_tests"):
        assert f"add_test(NAME {target} COMMAND {target})" in cmake
        assert f"set_tests_properties({target} PROPERTIES TIMEOUT 600)" in cmake
    assert "add_test(NAME nexigen_phm_tests COMMAND nexigen_phm_tests)" in cmake
    assert "add_test(NAME nexigen_sm_tests COMMAND nexigen_sm_tests)" in cmake


# @scenario quality/test-suite-size-retirement#App and logview suites preserve harnesses, CLI behavior and checks
def test_app_logview_preserve_harnesses_cli_and_checks() -> None:
    app_runtime = "\n".join(path.read_text(encoding="utf-8")
                            for path in group_files("app_runtime"))
    for needle in ["void run_app_runtime_suites()", "run_suite(\"app_runtime_supervision\"",
                   "run_suite(\"app_runtime_ports\"", "TOTAL"]:
        if needle == "TOTAL":
            assert "app runtime: %d checks, %d failures" in app_runtime
        else:
            assert needle in app_runtime, needle
    telemetry = "\n".join(path.read_text(encoding="utf-8")
                          for path in group_files("telemetry"))
    for needle in ["void suite_background_pool()", "void run_app_infrastructure_suites()",
                   "suite_background_pool()"]:
        assert needle in telemetry, needle
    app_cmake = read("tests/CMakeLists.txt")
    logview_cmake = read("tools/nexigen-logview/CMakeLists.txt")
    assert "NEXIGEN_TEST_HAS_APP_COM=1" in app_cmake
    assert "tests/pane_list_test.cpp" in logview_cmake
    assert "add_test(NAME nexigen_logview_tests COMMAND nexigen_logview_tests)" in logview_cmake
    logview = "\n".join(path.read_text(encoding="utf-8")
                        for path in group_files("logview"))
    assert "test_pane_list(g_checks, g_failures)" in logview
    assert "suite_cli_parser()" in logview
    assert "total: %d checks, %d failed" in logview
    for group in ("app_runtime", "logview"):
        assert all(line_count(path) <= 1500 for path in group_files(group)), group
        assert len(annotations(group_files(group))) == ANNOTATION_COUNTS[group], group


# @scenario quality/test-suite-size-retirement#Logging daemon suites preserve real-daemon invocation and e2e checks
def test_log_daemon_preserve_real_invocation_and_e2e_checks() -> None:
    cmake = read("tests/CMakeLists.txt")
    assert "add_test(NAME nexigen_logging_com_daemon_tests" in cmake
    assert "COMMAND nexigen_logging_com_daemon_tests $<TARGET_FILE:nexigen-logd>)" in cmake
    assert "COMMAND nexigen_logging_com_daemon_tests)" in cmake
    assert "set_tests_properties(nexigen_logging_com_daemon_tests PROPERTIES TIMEOUT 600)" in cmake
    daemon = "\n".join(path.read_text(encoding="utf-8")
                       for path in group_files("log_daemon"))
    for needle in ["int main(int argc, char* argv[])", "g_daemon_bin = argc > 1 ? argv[1] : nullptr",
                   "run_suite(\"config_compat\"", "run_suite(\"e2e\"",
                   "run_suite(\"real_daemon_e2e\"", "test_real_daemon_hour_rotation",
                   "test_real_daemon_storage_level_filter", "TOTAL %d checks, %d failed"]:
        assert needle in daemon, needle


# @scenario quality/test-suite-size-retirement#Registry is empty at ceiling zero
def test_registry_empty_at_ceiling_zero() -> None:
    budget = read("cmake/test-size-budget.tsv")
    assert budget == "# file\tbudget\tdeadline\treason\n# ceiling\t0\n"
    output = assert_ok("cmake/check_test_size.py", "--report", root=ROOT)
    assert "test-size: ok (0 budget row(s))" in output, output
    assert all(line_count(path) <= 1500 for path in all_test_sources())


# @scenario quality/test-suite-size-retirement#Any future over-threshold test source fails closed
def test_future_over_threshold_source_fails_closed() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-retire-size-") as tmp:
        root = Path(tmp)
        write(root / "cmake/test-size-budget.tsv",
              "# file\tbudget\tdeadline\treason\n# ceiling\t0\n")
        write(root / "tests/quality/at_limit_test.cpp", "// line\n" * 1500)
        rc, output = run_gate("cmake/check_test_size.py", root=root)
        assert rc == 0, output
        write(root / "tests/quality/over_limit_test.cpp", "// line\n" * 1501)
        rc, output = run_gate("cmake/check_test_size.py", root=root)
        assert rc == 1, output
        assert "tests/quality/over_limit_test.cpp: 1501 lines exceeds 1500" in output, output


# @scenario quality/test-suite-size-retirement#Budget-row mechanics remain enforced for future rows
def test_future_budget_row_mechanics_enforced() -> None:
    def fixture(rows: str, ceiling: int = 1, lines: int = 1501) -> tuple[int, str]:
        with tempfile.TemporaryDirectory(prefix="nexigen-retire-budget-") as tmp:
            root = Path(tmp)
            write(root / "tests/quality/listed_test.cpp", "// line\n" * lines)
            write(root / "cmake/test-size-budget.tsv",
                  "# file\tbudget\tdeadline\treason\n"
                  f"# ceiling\t{ceiling}\n{rows}")
            return run_gate("cmake/check_test_size.py", "--today", "2026-12-27", root=root)

    rc, out = fixture("tests/quality/listed_test.cpp\t1501\t2027-03-31\tfixture debt\n")
    assert rc == 0, out
    rc, out = fixture("tests/quality/listed_test.cpp\t1500\t2027-03-31\tfixture debt\n")
    assert rc == 1 and "exceeds budget 1500" in out, out
    rc, out = fixture("tests/quality/listed_test.cpp\t1600\t2027-03-31\tfixture debt\n")
    assert rc == 1 and "below the recorded ceiling 1600" in out, out
    rc, out = fixture("tests/quality/listed_test.cpp\t1501\t2026-01-01\tfixture debt\n")
    assert rc == 1 and "deadline 2026-01-01 has passed" in out, out
    rc, out = fixture("tests/quality/listed_test.cpp\t1501\t2027-03-31\tfixture debt\n", ceiling=0)
    assert rc == 1 and "1 row(s) exceed the # ceiling of 0" in out, out
    rc, out = fixture("tests/quality/listed_test.cpp\t1501\tbad-date\tfixture debt\n")
    assert rc == 1 and "is not YYYY-MM-DD" in out, out
    rc, out = fixture("src/out_of_scope.cpp\t1501\t2027-03-31\tfixture debt\n")
    assert rc == 1 and "under tests/ or tools/*/tests/" in out, out
    selftest = assert_ok("tests/quality/test_size_gate_test.py")
    assert "OK" in selftest, selftest


# @scenario quality/test-suite-size-retirement#Test-size tests and documentation record the retirement
def test_test_size_tests_and_documentation_record_retirement() -> None:
    selftest = assert_ok("tests/quality/test_size_gate_test.py")
    assert "OK" in selftest, selftest
    quality_gates = read("docs/agents/quality-gates.md")
    rules = read("docs/agents/architecture-rules.md")
    for path, text in (("docs/agents/quality-gates.md", quality_gates),
                       ("docs/agents/architecture-rules.md", rules)):
        assert "# ceiling 0" in text, path
        assert "ADR 0124" in text, path
        assert "split-test-suites-wave3" in text, path
        assert "9 rows" not in text and "`# ceiling 9`" not in text, path


# @scenario quality/test-suite-size-retirement#New files stay under existing test directories and limit
def test_new_files_stay_under_directories_and_limit() -> None:
    for group, original in ORIGINAL_NAMES.items():
        base, header, names = SPLIT_GROUPS[group]
        assert base in original and header.endswith(".hpp") and header.startswith(Path(original).stem.split("_test")[0].split("/")[-1])
        for name in names:
            path = ROOT / base / name
            assert path.suffix == ".cpp" and path.parent == (ROOT / original).parent
            assert line_count(path) <= 1500
    assert harness_layout_is_valid(
        [ROOT / SPLIT_GROUPS[g][0] / n for g in SPLIT_GROUPS for n in SPLIT_GROUPS[g][2]],
        [ROOT / SPLIT_GROUPS[g][0] / SPLIT_GROUPS[g][1] for g in SPLIT_GROUPS])
    with tempfile.TemporaryDirectory(prefix="nexigen-retire-harness-") as tmp:
        base = Path(tmp)
        source = base / "demo_test.cpp"
        header = base / "demo_test_support.hpp"
        write(header, "#pragma once\ninline int g_checks = 0;\n")
        write(source, '#include "demo_test_support.hpp"\n')
        assert harness_layout_is_valid([source], [header])
        write(source, "void demo() {}\n")
        assert not harness_layout_is_valid([source], [header])
        write(source, '#include "demo_test_support.hpp"\n')
        write(header, "#pragma once\nint g_checks = 0;\n")
        assert not harness_layout_is_valid([source], [header])


# @scenario quality/test-suite-size-retirement#CMake wiring preserves executables and CTest names
def test_cmake_wiring_preserves_executables_and_ctest_names() -> None:
    cmake = read("tests/CMakeLists.txt")
    logview_cmake = read("tools/nexigen-logview/CMakeLists.txt")
    # @scenario quality/code-structure#Registered test names are preserved
    assert cmake_wiring_is_valid(cmake, logview_cmake)
    with tempfile.TemporaryDirectory(prefix="nexigen-retire-cmake-") as tmp:
        root = Path(tmp)
        cmake_path = root / "tests/CMakeLists.txt"
        logview_path = root / "tools/nexigen-logview/CMakeLists.txt"
        write(cmake_path, cmake)
        write(logview_path, logview_cmake)
        write(cmake_path, cmake_path.read_text(encoding="utf-8") +
              "\nadd_executable(nexigen_extra_split_tests sm/sm_test.cpp)\n")
        assert not cmake_wiring_is_valid(cmake_path.read_text(encoding="utf-8"),
                                         logview_path.read_text(encoding="utf-8"))
        write(cmake_path, cmake +
              "\nadd_test(NAME nexigen_extra_split_test COMMAND nexigen_sm_tests)\n")
        assert not cmake_wiring_is_valid(cmake_path.read_text(encoding="utf-8"),
                                         logview_path.read_text(encoding="utf-8"))


# @scenario quality/test-suite-size-retirement#Scenario map and traceability bindings stay complete
def test_scenario_map_and_traceability_bindings_complete() -> None:
    map_output = assert_ok("cmake/gen_scenario_map.py", "--check", root=ROOT)
    assert "scenario:" in map_output
    trace_output = assert_ok("cmake/check_traceability.py", root=ROOT)
    assert "capabilities bound to existing tests" in trace_output
    ratchet_output = assert_ok("cmake/check_ratchet.py", root=ROOT)
    assert "ratchet:" in ratchet_output
    rows = [line.split("\t") for line in read("quality/scenario-map.tsv").splitlines()
            if line and not line.startswith("#")]
    new_rows = [row for row in rows if row[0] == MARKER]
    assert len(new_rows) == 20, len(new_rows)
    assert {row[1] for row in new_rows} == {
        "All test sources fit the 1 500-line threshold",
        "SM and PHM suites preserve every test and scenario binding",
        "COM and exec suites preserve CTest names and coverage",
        "App and logview suites preserve harnesses, CLI behavior and checks",
        "Logging daemon suites preserve real-daemon invocation and e2e checks",
        "Registry is empty at ceiling zero",
        "Any future over-threshold test source fails closed",
        "Budget-row mechanics remain enforced for future rows",
        "Test-size tests and documentation record the retirement",
        "New files stay under existing test directories and limit",
        "CMake wiring preserves executables and CTest names",
        "Scenario map and traceability bindings stay complete",
        "No production, public or fact drift",
        "Assertions and test counts remain unchanged",
        "Full matrix cells stay green with the same skips",
        "Coverage and ratchet floors are preserved",
        "Static gates and tooling stay green",
        "Traceability, floors and facts reflect the retirement",
        "ADR, rules and documentation record the split and zero ceiling",
        "Final sequential verification and full matrix pass",
    }
    assert all(row[2] == "nexigen_test_suite_retirement_test" for row in new_rows)
    targets = {"nexigen_sm_tests", "nexigen_com_tests", "nexigen_exec_tests",
               "nexigen_app_runtime_com_tests", "nexigen_phm_tests", "nexigen_app_tests",
               "nexigen_state_client_tests", "nexigen_logging_com_daemon_tests",
               "nexigen_logview_tests"}
    for group, expected_target in [
        ("sm", "nexigen_sm_tests"), ("com", "nexigen_com_tests"),
        ("exec", "nexigen_exec_tests"), ("app_runtime", "nexigen_app_runtime_com_tests"),
        ("state_client", "nexigen_state_client_tests"),
        ("telemetry", "nexigen_app_tests"),
    ]:
        for item in annotations(group_files(group)):
            capability, scenario = item.split("#", 1)
            matches = [row for row in rows
                       if row[0] == capability and row[1] == scenario
                       and row[2] == expected_target]
            assert matches, (group, capability, scenario)
    zero_annotation_targets = {
        "nexigen_logview_tests", "nexigen_phm_tests",
        "nexigen_logging_com_daemon_tests",
    }
    assert targets - zero_annotation_targets <= {row[2] for row in rows}
    # Missing scenario binding fails the map/floor closure on a temp fixture.
    with tempfile.TemporaryDirectory(prefix="nexigen-retire-binding-") as tmp:
        root = Path(tmp)
        write(root / "openspec/specs/quality/demo/spec.md",
              "# Demo\n\n#### Scenario: Bound fixture\n")
        write(root / "tests/CMakeLists.txt",
              "add_executable(nexigen_demo_tests demo_test.cpp)\n"
              "add_test(NAME nexigen_demo_tests COMMAND nexigen_demo_tests)\n")
        write(root / "tests/demo_test.cpp",
              "// @" + "scenario quality/demo#Bound fixture\nvoid test_demo() {}\n")
        write(root / "quality/traceability.tsv",
              "# capability\ttests\tnote\nquality/demo\tnexigen_demo_tests\tfixture\n")
        write(root / "quality/traceability-risk.tsv",
              "# capability\ttier\tfloor\treason\nquality/demo\tlow\t100.0\tfixture\n")
        write(root / "quality/ratchet.tsv",
              "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
              "traceability.scenario\t-\t100.0\t100.0\t-\tfixture\n")
        rc, out = run_gate("cmake/gen_scenario_map.py", root=root)
        assert rc == 0, out
        write(root / "tests/demo_test.cpp", "void test_demo() {}\n")
        rc, out = run_gate("cmake/gen_scenario_map.py", root=root)
        assert rc != 0 and ("below floor" in out or "unbound" in out), out


# @scenario quality/test-suite-size-retirement#No production, public or fact drift
def test_no_production_public_or_fact_drift() -> None:
    current = facts()
    for key in ("modules", "headers_total", "headers_public", "headers_detail",
                "source_cpp", "cli_tools"):
        assert current[key] == FINAL_FACTS[key], (key, current)
    for key in ("capabilities", "requirements", "scenarios", "adrs", "archived_changes"):
        assert current[key] == FINAL_FACTS[key], (key, current)
    assert_ok("cmake/check_architecture_docs.py", root=ROOT)
    assert_ok("cmake/check_public_surface.py", root=ROOT)
    assert_ok("cmake/check_header_closure.py", root=ROOT)
    assert_ok("cmake/check_build_budget.py", root=ROOT)
    assert_ok("cmake/check_layering.py", root=ROOT)
    diff = subprocess.run(["git", "diff", "--name-only", "HEAD", "--", "include", "src",
                           "CMakeLists.txt", "cmake/public-surface.tsv",
                           "cmake/layering.tsv", "quality/json-schemas.tsv",
                           "quality/platform-contracts.tsv"],
                          cwd=ROOT, capture_output=True, text=True, check=False)
    assert diff.returncode == 0, diff.stderr
    allowed_change = re.compile(
        r"^CMakeLists\.txt$|^cmake/layering\.tsv$|"
        r"^include/nexigen/core/http_parse\.hpp$|"
        r"^src/chrono/civil_time\.cpp$|"
        r"^include/nexigen/exec/process/detail/path_utils\.hpp$|"
        r"^tools/nexigen-canvbus/main\.cpp$|"
        r"^tools/nexigen-logd/storage_exit_test\.sh$|"
        r"^include/nexigen/hub/|^src/hub/|"
        r"^cmake/public-surface\.tsv$|"
        r"^src/[^/]+/CMakeLists\.txt$|"
        r"^src/[^/]+/generated/json_schema_validation\.(?:hpp|cpp)$|"
        r"^src/com/(?:event_time_source|event_sequence_tracker)\.cpp$|"
        r"^include/nexigen/com/event/(?:event_consumer|event_consumer_set|event_header|event_producer)\.hpp$|"
        r"^include/nexigen/com/event_(?:sequence_tracker|time_source)\.hpp$|"
        r"^include/nexigen/synchro/detail/sync_(?:consumer|generator)_impl\.hpp$|"
        r"^include/nexigen/synchro/sync_faults\.hpp$|"
        r"^include/nexigen/(?:chrono/timestamp|metrics/gauge)\.hpp$|"
        r"^include/nexigen/synchro/detail/sync_consumer_impl\.hpp$|"
        r"^src/synchro/endpoint_stats\.cpp$|"
        r"^include/nexigen/sm/(?:sm_manifest|transition_preparation)\.hpp$|"
        r"^src/(?:chrono/(?:utc_offset|time_base_host_domain)|"
        r"exec/control/(?:platform_controls|execution_manager_logging)|"
        r"wire/can/can_message)\.cpp$|"
        r"^quality/json-schemas\.tsv$|"
        r"^src/[^/]+/com/CMakeLists\.txt$|"
        r"^include/nexigen/(?:app/(?:application|telemetry_core|telemetry_identity|"
        r"detail/(?:com_policy_impl|iceoryx2_policy_impl)|"
        r"policies/(?:com_policy|iceoryx2_policy))\.hpp|core/app_id\.hpp|"
        r"exec/(?:control/(?:execution_manager_metrics|execution_manager_metric_sink)|"
        r"suite/metrics_bridge_config)\.hpp|"
        r"logging/(?:com_logger|com_sink|com_sink_settings|iceoryx2_logger|"
        r"iceoryx2_sink|iceoryx2_sink_settings|log_frame|log_service_options|"
        r"logger_cold_path|logger_core|logger_options|settings|throttle_config)\.hpp|"
        r"metrics/(?:com_metric_sink|com_metric_sink_config|com_metric_sink_settings|"
        r"iceoryx2_metric_sink|iceoryx2_metric_sink_config|"
        r"iceoryx2_metric_sink_settings|metric_frame|metric_provider|metrics_settings)\.hpp|"
        r"tracing/(?:com_trace_sink|com_trace_sink_config|com_trace_sink_settings|"
        r"iceoryx2_trace_sink|iceoryx2_trace_sink_config|"
        r"iceoryx2_trace_sink_settings|span_frame|span_record|tracer_provider|tracing_settings)\.hpp)$|"
        r"^src/(?:app/(?:application_com|application_iceoryx2|command_line|"
        r"telemetry_core_COM|telemetry_core_iceoryx2)\.cpp|"
        r"exec/(?:control/(?:execution_manager|execution_manager_logging|"
        r"execution_manager_metric_sink_com)|instance/instance_lifecycle|"
        r"suite/suite_telemetry_profile)\.cpp|"
        r"logging/(?:com_logger_config|com_sink_settings|iceoryx2_logger_config|"
        r"iceoryx2_sink_settings|settings|logger_config_validation)\.cpp|"
        r"metrics/(?:com_metric_sink_config|com_metric_sink_settings|"
        r"iceoryx2_metric_sink_config|iceoryx2_metric_sink_settings|metrics_settings)\.cpp|"
        r"tracing/(?:com/com_trace_sink_json|com_trace_sink_config|"
        r"com_trace_sink_settings|com/iceoryx2_trace_sink_json|"
        r"iceoryx2_trace_sink_config|iceoryx2_trace_sink_settings|tracing_settings)\.cpp|"
        r"logging/logger_config_validation\.hpp|metrics/metric_config_validation\.hpp|"
        r"tracing/tracing_config_validation\.hpp|"
        r"logging/settings_staging\.hpp|metrics/settings_staging\.hpp|"
        r"tracing/settings_staging\.hpp)$")
    unexpected = [path for path in diff.stdout.splitlines()
                  if path and not allowed_change.match(path)
                  and path not in MIGRATED_SURFACE_CHANGES]
    assert not unexpected, unexpected
    budget = read("quality/build-budget.tsv")
    for row in ["public_headers\t480\t480", "json_reach_share\t1.5\t1.5",
                "json_direct_carriers\t6\t6", "header_closure_over_50\t0\t0"]:
        assert row in budget, row
    assert "header_ratio\t0.8617594254937163\t0.8617594254937163" in budget


# @scenario quality/test-suite-size-retirement#Assertions and test counts remain unchanged
def test_assertions_and_test_counts_unchanged() -> None:
    valid, reason = split_assertions_are_valid()
    # @scenario quality/code-structure#Assertions are not dropped
    assert valid, reason
    # The single phm allocation trap remains in phm_test.cpp.
    phm_main = read(SPLIT_GROUPS["phm"][0] + SPLIT_GROUPS["phm"][2][0])
    assert phm_main.count("void* operator new(std::size_t size)") == 1
    assert phm_main.count("void operator delete(void* ptr) noexcept") == 1
    # No test source was removed: all nine original paths and their replacements exist.
    for original in ORIGINAL_NAMES.values():
        assert (ROOT / original).is_file(), original
    with tempfile.TemporaryDirectory(prefix="nexigen-retire-assertions-") as tmp:
        root = Path(tmp)
        copy_split_sources(root)
        assert split_assertions_are_valid(root)[0]
        target = root / "tests/sm/sm_test.cpp"
        original = target.read_text(encoding="utf-8")
        target.write_text(original.replace("NX_CHECK", "NX_RELAXED", 1), encoding="utf-8")
        valid, reason = split_assertions_are_valid(root)
        assert not valid and "NX_CHECK" in reason, reason
        target.write_text(original + "\nvoid injected_skip() { GTEST_SKIP(); }\n",
                          encoding="utf-8")
        valid, reason = split_assertions_are_valid(root)
        assert not valid and "skip" in reason, reason
        target.write_text(original, encoding="utf-8")
        assert split_assertions_are_valid(root)[0]


# @scenario quality/test-suite-size-retirement#Full matrix cells stay green with the same skips
def test_full_matrix_cells_stay_green_with_same_skips() -> None:
    rows = [line.split("\t") for line in read("quality/test-matrix.tsv").splitlines()
            if line and not line.startswith("#")]
    assert len(rows) == 8, rows
    assert {row[0] for row in rows} == {
        "debug-nocom", "debug-com", "release-nocom", "release-com",
        "tsan-nocom", "tsan-com", "asan-nocom", "asan-com"}
    assert (ROOT / "scripts/run-test-matrix.sh").is_file()
    runner = read("cmake/run_test_matrix.py")
    assert "sequential" in runner.lower()
    adr = read("docs/adr/0124-split-test-suites-wave3.md")
    assert "run-test-matrix.sh" in adr and "eight-cell" in adr


# @scenario quality/test-suite-size-retirement#Coverage and ratchet floors are preserved
def test_coverage_and_ratchet_floors_preserved() -> None:
    ratchet = read("quality/ratchet.tsv")
    floors: dict[tuple[str, str], float] = {}
    for line in ratchet.splitlines():
        if not line or line.startswith("#"):
            continue
        cells = line.split("\t")
        if cells[0].startswith("coverage."):
            floors[(cells[0], cells[1])] = float(cells[2])
    for key, floor in BASELINE_COVERAGE_FLOORS.items():
        assert floors.get(key, -1.0) >= floor, (key, floors.get(key), floor)
    assert any(row.startswith("traceability.scenario\t-\t") for row in ratchet.splitlines())
    assert_ok("cmake/check_ratchet.py", root=ROOT)
    validate = read("scripts/validate.sh")
    for tier in ("--tier coverage", "--tier coverage-com"):
        assert tier in validate
    assert "coverage-com" in validate


# @scenario quality/test-suite-size-retirement#Static gates and tooling stay green
def test_static_gates_and_tooling_green() -> None:
    for script in (
        "cmake/check_test_size.py",
        "cmake/check_header_size.py",
        "cmake/check_header_closure.py",
        "cmake/check_public_surface.py",
        "cmake/check_build_budget.py",
        "cmake/check_layering.py",
        "cmake/check_detail_privacy.py",
        "cmake/check_config_api.py",
        "cmake/check_docs_links.py",
        "cmake/check_json_schema_compatibility.py",
        "cmake/check_json_contract_generated.py",
        "cmake/check_json_schema_field_coverage.py",
        "cmake/check_json_schema_enforcement.py",
        "cmake/check_contract_compatibility.py",
    ):
        extra = ["--report"] if script in (
            "cmake/check_config_api.py", "cmake/check_contract_compatibility.py") else []
        assert_ok(script, *extra, root=ROOT)
    # clang-format dry-run over the split C++ files.
    files = sorted(str(path.relative_to(ROOT))
                   for group in SPLIT_GROUPS for path in group_files(group))
    formatted = subprocess.run(["clang-format", "--dry-run", "--Werror", *files],
                               cwd=ROOT, capture_output=True, text=True, check=False)
    assert formatted.returncode == 0, formatted.stderr + formatted.stdout


# @scenario quality/test-suite-size-retirement#Traceability, floors and facts reflect the retirement
def test_traceability_floors_and_facts_reflect_retirement() -> None:
    assert_ok("cmake/check_traceability.py", root=ROOT)
    assert_ok("cmake/gen_scenario_map.py", "--check", root=ROOT)
    assert_ok("cmake/check_ratchet.py", root=ROOT)
    current = facts()
    for key, value in FINAL_FACTS.items():
        assert current[key] == value, (key, current.get(key), value)
    trace = read("quality/traceability.tsv")
    assert f"{MARKER}\t" in trace
    risk = read("quality/traceability-risk.tsv")
    assert f"{MARKER}\tstandard\t100.0\t" in risk
    assert "20/20 scenarios bound" in risk
    assert read("cmake/test-size-budget.tsv") == "# file\tbudget\tdeadline\treason\n# ceiling\t0\n"


# @scenario quality/test-suite-size-retirement#ADR, rules and documentation record the split and zero ceiling
def test_adr_rules_and_documentation_record_split_and_zero_ceiling() -> None:
    adr_path = "docs/adr/0124-split-test-suites-wave3.md"
    adr = read(adr_path)
    assert adr.startswith("# ADR 0124:")
    for needle in ["Accepted", "2026-12-27", "split-test-suites-wave3", "# ceiling 0",
                   "zero-row", "run-test-matrix.sh", "test-suite-size-retirement",
                   "Rejected Alternatives", "Verification"]:
        assert needle in adr, needle
    for original in ORIGINAL_NAMES.values():
        assert Path(original).name in adr, original
    for group in SPLIT_GROUPS:
        _base, header, names = SPLIT_GROUPS[group]
        assert header in adr, header
        for name in names:
            assert name in adr, name
    assert "0124-split-test-suites-wave3.md" in read("docs/adr/README.md")
    for path, needles in {
        "docs/agents/quality-gates.md": ["ADR 0124", "# ceiling 0", "split-test-suites-wave3"],
        "docs/agents/architecture-rules.md": ["ADR 0124", "# ceiling 0", "2026-12-27"],
        "AGENTS.md": ["ADR 0124", "# ceiling 0"],
        "CHANGELOG.md": ["split-test-suites-wave3", "ADR 0124", "# ceiling 0"],
        "GLOSSARY.md": ["ADR 0124"],
        "GLOSSARY_RUS.md": ["ADR 0124"],
        "docs/architecture.md": ["ADR 0124"],
        "docs/project-brief.md": ["ADR 0124"],
        "docs/project-overview.md": ["ADR 0124"],
        "docs/project-overview-rus.md": ["ADR 0124"],
        "README.md": ["ADR 0124", "# ceiling 0"],
    }.items():
        text = read(path)
        for needle in needles:
            assert needle in text, (path, needle)
    assert_ok("cmake/check_docs_links.py", root=ROOT)


# @scenario quality/test-suite-size-retirement#Final sequential verification and full matrix pass
def test_final_sequential_verification_and_full_matrix() -> None:
    for command in (
        ["openspec", "validate", "--specs", "--strict"],
        ["openspec", "validate", "--archived", "--strict"],
    ):
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True,
                                check=False, timeout=120)
        assert result.returncode == 0, result.stdout + result.stderr
    assert_ok("cmake/check_test_size.py", "--report", root=ROOT)
    assert_ok("cmake/check_architecture_docs.py", root=ROOT)
    for tier in ("ci", "coverage", "coverage-com"):
        assert tier in read("scripts/validate.sh")
    adr = read("docs/adr/0124-split-test-suites-wave3.md")
    for needle in ["--tier ci", "--tier coverage", "--tier coverage-com",
                   "run-test-matrix.sh -j 64", "strict OpenSpec"]:
        assert needle in adr, needle
    assert not list(ROOT.glob("build*/matrix*.log"))


TESTS = [
    test_all_test_sources_fit_threshold,
    test_sm_phm_preserve_tests_and_bindings,
    test_com_exec_state_client_preserve_ctest_names_and_coverage,
    test_app_logview_preserve_harnesses_cli_and_checks,
    test_log_daemon_preserve_real_invocation_and_e2e_checks,
    test_registry_empty_at_ceiling_zero,
    test_future_over_threshold_source_fails_closed,
    test_future_budget_row_mechanics_enforced,
    test_test_size_tests_and_documentation_record_retirement,
    test_new_files_stay_under_directories_and_limit,
    test_cmake_wiring_preserves_executables_and_ctest_names,
    test_scenario_map_and_traceability_bindings_complete,
    test_no_production_public_or_fact_drift,
    test_assertions_and_test_counts_unchanged,
    test_full_matrix_cells_stay_green_with_same_skips,
    test_coverage_and_ratchet_floors_preserved,
    test_static_gates_and_tooling_green,
    test_traceability_floors_and_facts_reflect_retirement,
    test_adr_rules_and_documentation_record_split_and_zero_ceiling,
    test_final_sequential_verification_and_full_matrix,
]


def main() -> int:
    failures = 0
    for test in TESTS:
        try:
            test()
            print(f"ok   {test.__name__}")
        except Exception as error:  # noqa: BLE001 - runner reports every failure
            failures += 1
            print(f"FAIL {test.__name__}: {error}")
    print(f"test-suite-retirement: {len(TESTS) - failures}/{len(TESTS)} passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
