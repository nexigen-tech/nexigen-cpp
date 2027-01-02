#!/usr/bin/env python3
"""Scenario tests for quality/public-surface-compression (ADR 0122).

Verifies the 500-header installed surface, the exact 77-header inventory, PCH
demotion, lowered budget/JSON metrics, documentation/ADR/authority sync,
contract preservation, and fail-closed negative fixtures for the budget and
stale lists.
"""

from __future__ import annotations

import functools
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

REMOVED = [
    "app/policies/policies.hpp", "app/command_line_diagnostic.hpp",
    "canopen/decode/emcy_decoder.hpp", "canopen/decode/nmt_decoder.hpp",
    "canopen/decode/pdo_decoder.hpp", "canopen/emcy_code.hpp",
    "canopen/heartbeat_timeout.hpp", "canopen/pdo_decode.hpp",
    "canopen/sdo_abort_code.hpp", "canopen/eds_diagnostic.hpp",
    "canopen/eds_limits.hpp", "canopen/eds_parse_result.hpp",
    "canopen/eds_mapping_entry.hpp", "canopen/eds_cob_id_entry.hpp",
    "canopen/eds_data_type_info.hpp", "canopen/eds_object_type.hpp",
    "canopen/cob_id_binding.hpp", "canopen/cob_id_conflict.hpp",
    "canopen/cob_id_route.hpp", "canopen/sdo_completed_write.hpp",
    "canopen/pdo_config_write.hpp", "canopen/pdo_signal.hpp",
    "canopen/eds_pdo_mapping.hpp", "chrono/tai_deadline.hpp",
    "chrono/utc_offset.hpp", "chrono/concepts/logger_concept.hpp",
    "chrono/concepts/sink_concept.hpp", "chrono/concepts/stamper_concept.hpp",
    "com/concepts/event_payload_concept.hpp",
    "com/concepts/bounded_payload_concept.hpp", "com/pubsub/safe_id.hpp",
    "com/event/event_options.hpp", "com/event/event_time.hpp",
    "com/pubsub/variable_payload_options.hpp", "com/video/video_frame_schema.hpp",
    "com/pubsub/empty_payload.hpp", "core/pch.hpp",
    "core/integrity/digest_compare.hpp",
    "core/concepts/diagnostic_logger_concept.hpp",
    "core/concepts/level_logger_concept.hpp", "core/concepts/message_concept.hpp",
    "core/concepts/sink_concept.hpp", "core/sink_binding.hpp",
    "core/null_diagnostic_logger.hpp", "diagnostics/lap_snapshot.hpp",
    "exec/process/executable_digest.hpp", "exec/instance/instance_lifecycle.hpp",
    "exec/suite/app_suite.hpp", "exec/resource/admission_control.hpp",
    "exec/instance/instance_layout.hpp", "exec/instance/settings_digest.hpp",
    "exec/suite/suite_paths.hpp", "exec/control/root_function_group.hpp",
    "exec/suite/suite_control.hpp", "hub/web_assets.hpp",
    "hw/can/can_channel_name.hpp", "hw/can/can_channel_set.hpp",
    "hw/can/can_service_names.hpp", "hw/can/com/can_channel_status_schema.hpp",
    "hw/can/com/can_message_batch_schema.hpp", "logging/log_service_capacity.hpp",
    "logging/concepts/quiescable_logger_concept.hpp",
    "logging/concepts/suspendable_logger_concept.hpp",
    "metrics/concurrency_policy.hpp", "phm/security_event_schema.hpp",
    "recorder/builtin_schemas.hpp", "recorder/segment_info.hpp",
    "recorder/video_subscription.hpp", "recorder/video_drain_stats.hpp",
    "runtime/affinity.hpp", "runtime/thread_spec_settings_json.hpp",
    "runtime/worker_thread_json.hpp", "synchro/start_policy.hpp",
    "synchro/sync_channel_config.hpp", "synchro/sync_payload_schema.hpp",
    "tracing/span_enums.hpp", "wire/can/can_event_code.hpp",
]
assert len(REMOVED) == 77


def _run_gate(script: str, *args: str, root: Path | None = None) -> tuple[int, str]:
    cmd = [sys.executable, str(ROOT / "cmake" / script)]
    if root is not None:
        cmd += ["--root", str(root)]
    cmd += list(args)
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, check=False)
    return result.returncode, result.stdout + result.stderr
@functools.lru_cache(maxsize=None)
def _run_gate_repo(script: str, *args: str) -> tuple[int, str]:
    return _run_gate(script, *args, root=ROOT)
def run_gate(script: str, *args: str, root: Path | None = None) -> tuple[int, str]:
    if root is not None and Path(root).resolve() == ROOT.resolve():
        return _run_gate_repo(script, *args)
    return _run_gate(script, *args, root=root)


def assert_ok(script: str, *args: str, root: Path | None = None) -> str:
    rc, output = run_gate(script, *args, root=root)
    assert rc == 0, f"{script} failed ({rc}):\n{output}"
    return output


def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


def public_headers() -> list[Path]:
    base = ROOT / "include" / "nexigen"
    return sorted(p for p in base.rglob("*.hpp") if "detail" not in p.relative_to(base).parts)


def detail_headers() -> list[Path]:
    base = ROOT / "include" / "nexigen"
    return sorted(p for p in base.rglob("*.hpp") if "detail" in p.relative_to(base).parts)


def write_budget_fixture(root: Path, n_headers: int, ceiling: int,
                         extra: tuple[str, ...] = ()) -> None:
    inc = root / "include" / "nexigen"
    inc.mkdir(parents=True)
    for i in range(n_headers):
        (inc / f"h{i:04d}.hpp").write_text("#pragma once\n", encoding="utf-8")
    for rel in extra:
        path = inc / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n", encoding="utf-8")
    (root / "src").mkdir()
    (root / "src" / "unit.cpp").write_text("int fixture_unit;\n", encoding="utf-8")
    (root / "quality").mkdir()
    (root / "quality" / "foundational-headers.txt").write_text(
        "# header\treason\n", encoding="utf-8")
    (root / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.25)\nproject(fixture)\n", encoding="utf-8")
    ratio = float(n_headers + len(extra))
    (root / "quality" / "build-budget.tsv").write_text(
        "# metric\tvalue\ttarget\ttarget_date\tadr\n"
        f"public_headers\t{ceiling}\t{ceiling}\t-\t-\n"
        f"header_ratio\t{ratio:g}\t{ratio:g}\t-\t-\n"
        "json_reach_share\t0\t0\t-\t-\n"
        "json_direct_carriers\t0\t0\t-\t-\n"
        "header_closure_over_50\t0\t0\t-\t-\n"
        "incremental_p95_ms\t-\t-\t-\t-\n",
        encoding="utf-8")


# @scenario quality/public-surface-compression#Public surface meets the 500-header ceiling
def test_public_surface_face_count_and_components() -> None:
    assert len(public_headers()) == 480
    assert len(detail_headers()) == 54
    assert len(public_headers()) + len(detail_headers()) == 534
    modules = sorted(p.name for p in (ROOT / "include" / "nexigen").iterdir() if p.is_dir())
    assert len(modules) == 18
    assert len(list((ROOT / "src").rglob("*.cpp"))) == 276
    cli_tools = [p for p in (ROOT / "tools").iterdir()
                 if p.is_dir() and p.name.startswith("nexigen-")]
    assert len(cli_tools) == 22


# @scenario quality/public-surface-compression#Removed inventory covers exactly 77 public headers
def test_removed_inventory_exact() -> None:
    for rel in REMOVED:
        assert not (ROOT / "include" / "nexigen" / rel).exists(), rel
    adr = read("docs/adr/0122-compress-public-surface.md")
    rows = re.findall(r"^\| (\d+) \| `([^`]+)` \|", adr, re.MULTILINE)
    assert len(rows) == 77
    assert {path for _, path in rows} == set(REMOVED)
    assert {int(n) for n, _ in rows} == set(range(1, 78))
    groups = {"app": 2, "canopen": 21, "chrono": 5, "com": 8, "core": 8,
              "diagnostics": 1, "exec": 9, "hub": 1, "hw": 5, "logging": 3,
              "metrics": 1, "phm": 1, "recorder": 4, "runtime": 3,
              "synchro": 3, "tracing": 1, "wire": 1}
    for module, count in groups.items():
        actual = sum(1 for rel in REMOVED if rel.split("/", 1)[0] == module)
        assert actual == count, (module, actual, count)


# @scenario quality/public-surface-compression#Frozen-value grouping follows the amended layout rule
def test_frozen_value_grouping_layout_rule() -> None:
    for path, needles in [
        ("openspec/config.yaml", ["ADR 0122", "frozen value", "net-zero", "480"]),
        ("docs/agents/architecture-rules.md", ["ADR 0122", "frozen value/vocabulary", "net-zero-or-smaller", "480-header", "zero data rows"]),
        ("AGENTS.md", ["ADR 0122", "frozen", "net-zero-or-smaller", "480"]),
    ]:
        text = read(path)
        for needle in needles:
            assert needle in text, (path, needle)
    config_api = read("quality/config-api.tsv")
    assert "# config_api 3" in config_api
    for rel in REMOVED:
        assert rel not in config_api, rel


# @scenario quality/public-surface-compression#No compatibility shims remain for removed headers
def test_no_compatibility_shims() -> None:
    shim_budget = read("quality/shim-budget.tsv")
    for line in shim_budget.splitlines():
        if not line or line.startswith("#"):
            continue
        cells = line.split("\t")
        assert int(cells[1]) == 0, line
    for rel in REMOVED:
        assert not (ROOT / "include" / "nexigen" / rel).exists(), rel
    for path in (ROOT / "include" / "nexigen").rglob("*.hpp"):
        text = path.read_text(encoding="utf-8", errors="ignore")
        assert not text.lstrip().startswith("// nexigen-shim:"), path
    for path in ["docs/adr/0122-compress-public-surface.md", "CHANGELOG.md"]:
        text = read(path)
        assert "BREAKING" in text and "shim" in text


# @scenario quality/public-surface-compression#Removed public headers disappear from includes and install sets
def test_removed_headers_disappear() -> None:
    self_path = Path(__file__).resolve()
    for folder in ["include", "src", "tests", "tools", "examples"]:
        for path in (ROOT / folder).rglob("*"):
            if not path.is_file() or path.suffix not in {".hpp", ".cpp", ".h", ".py", ".sh", ".tsv", ".txt"}:
                continue
            if path.resolve() == self_path:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            for rel in REMOVED:
                assert f"nexigen/{rel}" not in text, (path, rel)
    for path in ROOT.rglob("CMakeLists.txt"):
        if any(part.startswith("build") for part in path.parts):
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for rel in REMOVED:
            assert f"include/nexigen/{rel}" not in text, (path, rel)
    assert len(public_headers()) == 480
    definitions = read("cmake/definitions-support.tsv")
    assert len([l for l in definitions.splitlines()
                if l and not l.startswith("#")]) == 12


# @scenario quality/public-surface-compression#PCH prelude leaves the installed surface
def test_pch_prelude_left_installed_tree() -> None:
    assert not (ROOT / "include" / "nexigen" / "core" / "pch.hpp").exists()
    pch = read("src/core/pch.hpp")
    assert "#include <nlohmann/json.hpp>" in pch
    assert "#pragma GCC diagnostic ignored \"-Wnull-dereference\"" in pch
    assert "#include <array>" in pch and "#include <vector>" in pch
    pch_cmake = read("cmake/Pch.cmake")
    assert "${CMAKE_SOURCE_DIR}/src/core/pch.hpp" in pch_cmake
    assert "include/nexigen/core/pch.hpp" not in pch_cmake
    assert "pch.hpp" not in read("src/core/CMakeLists.txt")
    for fixture in ["tests/quality/fixtures/configure-baseline-com.tsv",
                    "tests/quality/fixtures/configure-baseline-nocom.tsv"]:
        text = read(fixture)
        assert "${SOURCE}/src/core/pch.hpp" in text
        assert "include/nexigen/core/pch.hpp" not in text
    for path in (ROOT / "include" / "nexigen").rglob("*.hpp"):
        assert "core/pch.hpp" not in path.read_text(encoding="utf-8", errors="ignore"), path


# @scenario quality/public-surface-compression#JSON reach and direct carriers lower to the measured values
def test_json_reach_and_direct_carriers() -> None:
    output = assert_ok("check_build_budget.py", root=ROOT)
    assert "json reach 1.5% (7 of 480 headers)" in output, output
    assert "json direct 6 of 480 headers" in output, output
    json_free = assert_ok("check_json_free.py", root=ROOT)
    assert "209 header(s)" in json_free, json_free
    entries = [l.strip() for l in read("cmake/json-free-headers.txt").splitlines()
               if l.strip() and not l.startswith("#")]
    assert len(entries) == 209
    assert "runtime/thread_management_json.hpp" not in entries
    for rel in REMOVED:
        assert rel not in entries, rel
    direct = []
    for path in public_headers():
        text = path.read_text(encoding="utf-8", errors="ignore")
        if re.search(r'#\s*include\s*[<"]nlohmann/json\.hpp[>"]', text):
            direct.append(path.relative_to(ROOT / "include" / "nexigen").as_posix())
    assert len(direct) == 6, direct
    assert "core/pch.hpp" not in direct and "runtime/thread_management_json.hpp" in direct


# @scenario quality/public-surface#Consolidation lowers the ceiling
# @scenario quality/public-surface#The reviewed ratio target is met
# @scenario app/compile-surface#Policy headers stay lightweight
# @scenario quality/public-surface-compression#Header ratio and closure ceilings are lowered to measurement
def test_ratio_and_closure_ceilings() -> None:
    output = assert_ok("check_build_budget.py", root=ROOT)
    assert "480 public header(s)" in output
    assert "header ratio 0.8618 (480 headers / 557 cpp)" in output
    assert "0 closure(s) over 50" in output
    budget = read("quality/build-budget.tsv")
    assert "public_headers\t480\t" in budget
    assert "header_ratio\t0.8617594254937163\t" in budget
    assert "json_reach_share\t1.5\t1.5" in budget
    assert "json_direct_carriers\t6\t6" in budget
    assert "header_closure_over_50\t0\t0" in budget
    assert "0122-compress-public-surface.md" in budget
    assert "0132-close-wide-header-closures.md" in budget
    assert "0133-retire-nexigen-hub.md" in budget
    assert_ok("check_header_closure.py", root=ROOT)
    assert_ok("check_header_size.py", root=ROOT)
    assert_ok("check_json_free.py", root=ROOT)
    rows = [l for l in read("cmake/header-closure-budget.tsv").splitlines()
            if l and not l.startswith("#")]
    assert len(rows) == 42


# @scenario quality/public-surface-compression#Authorities and tests match the new measured values
def test_authorities_and_tests_match() -> None:
    result = subprocess.run([sys.executable, str(ROOT / "tests/quality/spec_consistency_test.py"),
                             "--root", str(ROOT)], cwd=ROOT, capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    for path, needles in [
        ("openspec/specs/quality/public-surface/spec.md", ["at most 480", "below 1.00", "at least 97"]),
        ("openspec/specs/app/compile-surface/spec.md", ["json_direct_carriers` is at most 6", "header_closure_over_50` is at most 0", "ceiling (480)"]),
        ("docs/agents/quality-gates.md", ["public_headers` 480", "0.8618", "1.5 % (7 / 480)", "209", "0 data rows for 480"]),
        ("tests/quality/config_api_gate_test.py", ["len(public_headers), 480"]),
        ("tests/quality/json_contract_generated_gate_test.py", ['"headers_public: 480"', '"headers_total: 534"']),
    ]:
        text = read(path)
        for needle in needles:
            assert needle in text, (path, needle)


# @scenario quality/public-surface-compression#Merged symbols preserve behavior and layout
def test_merged_symbols_present_and_preserved() -> None:
    checks = {
        "app/command_line_error.hpp": ["struct CommandLineDiagnostic", "CommandLineDiagnostic"],
        "diagnostics/stopwatch_state.hpp": ["struct LapSnapshot"],
        "chrono/timestamp.hpp": ["tai_deadline", "sleep_until_tai", "sample_utc_offset", "utc_from_mono_ns"],
        "chrono/concepts/provider_concept.hpp": ["concept Logger", "concept Sink", "concept Stamper", "concept Provider"],
        "com/concepts/message_concept.hpp": ["concept Message", "concept EventPayload", "concept BoundedPayload"],
        "com/pubsub/service_naming.hpp": ["kSafeIdMaxBytes", "is_safe_id", "is_safe_stream_name"],
        "com/pubsub/channel_config.hpp": ["struct EventOptions", "struct ChannelConfig"],
        "com/event/event_header.hpp": ["struct EventTime", "struct alignas(8) EventHeader"],
        "com/pubsub/publish_subscribe_options.hpp": ["struct VariablePayloadOptions"],
        "com/video/video_frame.hpp": ["video_frame_schema_json", "make_video_frame_schema_descriptor"],
        "com/event/event_producer.hpp": ["struct EmptyPayload", "class EventProducer"],
        "core/concepts/logger_concept.hpp": ["concept Logger", "concept DiagnosticLogger", "concept LevelLogger", "concept Message", "concept Sink", "concept LifecycleSink"],
        "core/sink_io.hpp": ["struct SinkBinding"],
        "core/diagnostic_binding.hpp": ["struct NullDiagnosticLogger", "struct DiagnosticBinding"],
        "exec/resource/host_capacity.hpp": ["validate_admission", "struct HostCapacity"],
        "exec/instance/instance_settings.hpp": ["instance_file_path", "create_instance_dir", "create_artifact_dir", "struct SettingsDigest"],
        "exec/suite/suite_manifest.hpp": ["struct SuiteManifest", "validate_root_function_group", "suite_dir_path", "attempt_dir_path", "start_suite", "stop_suite"],
        "hw/can/can_channel_config.hpp": ["validate_channel_name", "validate_channels", "rx_service", "vbus_tx_service"],
        "hw/can/com/can_transport.hpp": ["can_channel_status_schema", "can_message_batch_schema"],
        "logging/log_service_options.hpp": ["kLogServiceMaxSubscribers", "log_service_options"],
        "logging/concepts/logger_concept.hpp": ["concept Logger", "concept QuiescableLogger", "concept SuspendableLogger"],
        "metrics/policy_enums.hpp": ["using core::ConcurrencyPolicy", "access_policy.hpp", "metric_kind.hpp", "reset_policy.hpp"],
        "phm/security_event.hpp": ["security_event_code", "security_event_schema"],
        "recorder/schema_declare.hpp": ["builtin_schemas"],
        "recorder/session_manifest.hpp": ["struct SegmentInfo", "struct SessionManifest"],
        "recorder/video_drain.hpp": ["struct VideoSubscription", "struct VideoDrainStats", "class VideoDrain"],
        "runtime/thread_management.hpp": ["namespace nexigen::runtime::affinity", "pin_self", "self_affinity", "class alignas(64) ThreadSpec", "static_assert(sizeof(CpuSet) == 128"],
        "runtime/thread_management_json.hpp": ["nlohmann/json.hpp", "read_core_mask_into", "read_worker_spec", "read_env_core_mask", "WorkerThread"],
        "synchro/sync_config.hpp": ["struct SyncConfig", "struct SyncChannelConfig", "struct StartPolicy"],
        "synchro/sync_payload.hpp": ["sync_payload_schema", "struct alignas(8) SyncPayload"],
        "wire/can/can_message.hpp": ["event_rx", "event_status", "struct alignas(8) CanMessage"],
        "canopen/decode/canopen_decoder.hpp": ["decode_emcy", "render_nmt_event", "decode_nmt", "decode_heartbeat", "decode_pdo"],
        "canopen/eds_dictionary.hpp": ["class EdsDictionary", "struct EdsPdoMapping", "struct EdsMappingEntry", "struct EdsCobIdEntry", "heartbeat_timeout_ns"],
        "canopen/eds_object.hpp": ["enum class EdsObjectType", "struct EdsObject"],
        "canopen/eds_data_kind.hpp": ["enum class EdsDataKind", "struct EdsDataTypeInfo"],
        "canopen/eds_parser.hpp": ["struct EdsDiagnostic", "struct EdsLimits", "struct EdsParseResult", "class EdsParser"],
        "canopen/cob_id_router.hpp": ["struct CobIdBinding", "struct CobIdConflict", "struct CobIdRoute", "class CobIdRouter"],
        "canopen/sdo_assembler.hpp": ["struct SdoCompletedWrite", "class SdoAssembler"],
        "canopen/pdo_config_tracker.hpp": ["struct PdoConfigWrite", "class PdoConfigTracker"],
        "canopen/pdo_decode_result.hpp": ["struct PdoSignal", "struct PdoDecodeResult", "decode_pdo"],
    }
    for path, needles in checks.items():
        text = read("include/nexigen/" + path)
        for needle in needles:
            assert needle in text, (path, needle)
    sha = read("include/nexigen/core/integrity/sha256.hpp")
    assert "namespace sha256_detail" in sha and "namespace detail" not in sha
    assert "sizeof(EventHeader) == 80" in read("include/nexigen/com/event/event_header.hpp")
    assert "sizeof(SyncPayload) == 32" in read("include/nexigen/synchro/sync_payload.hpp")


# @scenario quality/public-surface-compression#CMake ownership and install surface match the compressed tree
def test_cmake_ownership_and_install_surface() -> None:
    listed: set[str] = set()
    for path in (ROOT / "src").rglob("CMakeLists.txt"):
        text = path.read_text(encoding="utf-8", errors="ignore")
        for match in re.findall(r'"\.\./.*?include/nexigen/([^"]+\.hpp)"', text):
            listed.add(match)
    public = {p.relative_to(ROOT / "include" / "nexigen").as_posix()
              for p in public_headers()}
    assert len(listed & public) == 480
    assert listed >= public
    assert_ok("check_definitions_support.py", root=ROOT)
    assert_ok("check_link_graph.py", root=ROOT)
    assert_ok("check_public_surface.py", root=ROOT)
    assert_ok("check_layering.py", root=ROOT)
    assert_ok("check_detail_privacy.py", root=ROOT)
    assert len([l for l in read("cmake/com-groups.tsv").splitlines()
                if l and not l.startswith("#")]) == 64
    assert len([l for l in read("cmake/public-surface.tsv").splitlines()
                if l and not l.startswith("#")]) == 0


# @scenario quality/public-surface-compression#Config API and external contracts stay unchanged
def test_config_api_and_external_contracts() -> None:
    config_api = assert_ok("check_config_api.py", "--report", root=ROOT)
    assert "types=72" in config_api and "members=258" in config_api and "headers=23" in config_api
    assert "raw_members=0" in config_api
    schema = assert_ok("check_json_schema_compatibility.py", root=ROOT)
    assert "28 schema(s)" in schema and "migration_candidates=0" in schema
    generated = assert_ok("check_json_contract_generated.py", root=ROOT)
    assert "28 schema(s)" in generated
    assert_ok("check_json_schema_field_coverage.py", root=ROOT)
    assert_ok("check_json_schema_enforcement.py", root=ROOT)
    contracts = assert_ok("check_contract_compatibility.py", root=ROOT)
    assert "14 contract(s)" in contracts
    for rel in REMOVED:
        for registry in ["quality/config-api.tsv", "quality/json-schemas.tsv",
                         "quality/platform-contracts.tsv", "cmake/definitions-support.tsv"]:
            assert rel not in read(registry), (registry, rel)


# @scenario core/runtime-boundary#Worker thread no longer pulls JSON
# @scenario quality/public-surface-compression#Existing runtime and hot paths remain unchanged
def test_runtime_and_hot_path_invariants() -> None:
    assert "static_assert(sizeof(CpuSet) == 128" in read("include/nexigen/runtime/thread_management.hpp")
    assert "static_assert(sizeof(CpuSet) == 128" in read("include/nexigen/runtime/thread_management.hpp")
    assert "static_assert(sizeof(Timestamp) == 8" in read("include/nexigen/chrono/timestamp.hpp")
    assert "sizeof(EventHeader) == 80U" in read("include/nexigen/com/event/event_header.hpp")
    assert "sizeof(SyncPayload) == 32U" in read("include/nexigen/synchro/sync_payload.hpp")
    assert "static_assert(sizeof(CpuSet) == 128" in read("include/nexigen/runtime/thread_management.hpp")
    entries = [l.strip() for l in read("cmake/json-free-headers.txt").splitlines()
               if l.strip() and not l.startswith("#")]
    for rel in ["runtime/thread_management.hpp", "runtime/worker_thread.hpp",
                "runtime/spsc_ring_buffer.hpp"]:
        assert rel in entries, rel
    assert "nlohmann/json.hpp" not in read("include/nexigen/runtime/thread_management.hpp")
    assert "nlohmann/json.hpp" not in read("include/nexigen/runtime/worker_thread.hpp")
    assert "nlohmann/json.hpp" not in read("include/nexigen/com/event/event_header.hpp")
    # The merged declarations preserve the no-allocation hot-path value types.
    assert "struct alignas(8) SchemaDescriptor" in read("include/nexigen/com/schema/schema_descriptor.hpp")


# @scenario quality/public-surface#A new public header raises the count
# @scenario quality/public-surface-compression#New public header fails closed above the ceiling
def test_501st_public_header_fails_closed() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_budget_fixture(root, 501, ceiling=500)
        rc, output = run_gate("check_build_budget.py", root=root)
        assert rc == 1, output
        assert "public_headers 501 exceeds the recorded ceiling 500" in output, output


# @scenario quality/public-surface#A stale ceiling fails
# @scenario quality/public-surface-compression#Lowering below the ceiling requires the same-change ratchet
def test_stale_ceiling_after_removal_fails() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_budget_fixture(root, 499, ceiling=500)
        rc, output = run_gate("check_build_budget.py", root=root)
        assert rc == 1, output
        assert "public_headers 499 is below the recorded ceiling 500" in output, output
        assert "lower the ceiling in the same change" in output, output
        assert "header_ratio" not in output, output


# @scenario quality/public-surface-compression#Net-shrink rule and layout exception are documented
def test_net_shrink_rule_documented() -> None:
    combined = "\n".join(read(p) for p in [
        "docs/agents/architecture-rules.md", "docs/agents/config-api.md",
        "AGENTS.md", "docs/agents/quality-gates.md",
        "docs/adr/0122-compress-public-surface.md"])
    for needle in ["net-zero-or-smaller", "frozen value", "480-header", "zero data rows",
                   "ADR 0122", "public_headers", "header_ratio", "json_reach_share",
                   "json_direct_carriers", "header_closure_over_50"]:
        assert needle in combined, needle
    adr = read("docs/adr/0122-compress-public-surface.md")
    for value in ["500", "0.984251968503937", "1.4", "7", "6", "2"]:
        assert value in adr, value


# @scenario quality/public-surface-compression#Removed-header reintroduction and stale lists fail closed
def test_reintroduction_and_stale_lists_fail_closed() -> None:
    # Reintroducing a removed public header adds an unlisted public declaration
    # header; check_public_surface must fail naming it.
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        path = root / "include" / "nexigen" / "core" / "pch.hpp"
        path.parent.mkdir(parents=True)
        path.write_text("#pragma once\nnamespace nexigen::core::detail {\ninline int removed_helper() noexcept { return 1; }\n}\n", encoding="utf-8")
        (root / "cmake").mkdir()
        (root / "cmake" / "public-surface.tsv").write_text(
            "# header\tmodule\treason\tdeadline\n", encoding="utf-8")
        rc, output = run_gate("check_public_surface.py", root=root)
        assert rc == 1, output
        assert "core/pch.hpp" in output, output
    # A stale removed path in json-free-headers.txt fails naming the path.
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        header = root / "include" / "nexigen" / "core" / "a.hpp"
        header.parent.mkdir(parents=True)
        header.write_text("#pragma once\n", encoding="utf-8")
        (root / "cmake").mkdir()
        (root / "cmake" / "json-free-headers.txt").write_text(
            "# header\ncore/pch.hpp\n", encoding="utf-8")
        rc, output = run_gate("check_json_free.py", root=root)
        assert rc == 1, output
        assert "stale entry, header not found: core/pch.hpp" in output, output
    # The working tree's CMake lists and json-free list contain no stale path.
    assert "include/nexigen/core/pch.hpp" not in read("tests/quality/fixtures/configure-baseline-com.tsv")
    assert_ok("check_public_surface.py", root=ROOT)
    assert_ok("check_json_free.py", root=ROOT)


# @scenario quality/public-surface-compression#Traceability and facts reflect the compressed tree
def test_traceability_and_facts() -> None:
    rc, out = run_gate("check_traceability.py", root=ROOT)
    assert rc == 0, out
    rc, out = run_gate("gen_scenario_map.py", "--check", root=ROOT)
    assert rc == 0, out
    rc, out = run_gate("check_ratchet.py", root=ROOT)
    assert rc == 0, out
    rc, facts = run_gate("check_architecture_docs.py", "--show-facts", root=ROOT)
    assert rc == 0, facts
    closed = (ROOT / "openspec/specs/quality/public-surface-exception-closure/spec.md").is_file()
    wide = (ROOT / "openspec/specs/quality/wide-header-closure/spec.md").is_file()
    retired = (ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
    expected = {
        "modules": 18, "headers_total": 534, "headers_public": 480,
        "headers_detail": 54, "source_cpp": 276, "cli_tools": 22,
        "capabilities": 253, "requirements": 1940, "scenarios": 5975,
        "adrs": 146, "archived_changes": 442,
    }
    for key, value in expected.items():
        assert f"{key}: {value}" in facts, (key, facts)
    assert_ok("check_architecture_docs.py", root=ROOT)


# @scenario quality/public-surface-compression#ADR and documentation record the compression and migration
def test_adr_and_documentation_record_compression() -> None:
    adr = read("docs/adr/0122-compress-public-surface.md")
    for needle in ["BREAKING", "77", "migration", "File-per-entity", "net-zero-or-smaller",
                   "public_headers", "header_ratio", "json_reach_share",
                   "json_direct_carriers", "header_closure_over_50", "500", "0.984251968503937",
                   "1.4", "6", "2", "run-test-matrix.sh"]:
        assert needle in adr, needle
    assert "0122-compress-public-surface.md" in read("docs/adr/README.md")
    assert "BREAKING" in read("CHANGELOG.md")
    assert "ADR 0122" in read("GLOSSARY.md")
    assert "ADR 0122" in read("GLOSSARY_RUS.md")
    assert_ok("check_docs_links.py", root=ROOT)


# @scenario quality/public-surface-compression#Final sequential verification and full matrix pass
def test_final_sequential_matrix_contract() -> None:
    rows = [l for l in read("quality/test-matrix.tsv").splitlines()
            if l and not l.startswith("#")]
    assert len(rows) == 8, rows
    configs = {r.split("\t")[0] for r in rows}
    assert configs == {"debug-nocom", "debug-com", "release-nocom", "release-com",
                       "tsan-nocom", "tsan-com", "asan-nocom", "asan-com"}
    runner = ROOT / "scripts" / "run-test-matrix.sh"
    assert runner.is_file()
    assert (ROOT / "scripts" / "validate.sh").is_file()
    validate = read("scripts/validate.sh")
    assert "--tier" in validate and "coverage" in validate


# @scenario core/runtime-boundary#The runtime module depends only on core
def test_thread_management_ccn_budget() -> None:
    rc, output = run_gate(
        "check_complexity.py", "--threshold", "15",
        "include/nexigen/runtime/thread_management.hpp")
    # @scenario core/thread-management#Post-refactor lizard report
    assert rc == 0, f"thread-management complexity gate failed ({rc}):\n{output}"
    assert "Complexity gate passed" in output or "no C++ function" in output


def test_runtime_module_depends_only_on_core() -> None:
    text = read("src/runtime/CMakeLists.txt")
    match = re.search(r"target_link_libraries\(\s*nexigen_runtime\b([^)]*)\)", text, re.S)
    assert match is not None, "runtime target_link_libraries call missing"
    nexigen_deps = {token for token in match.group(1).split()
                    if token.startswith("nexigen_") and token != "nexigen_runtime"}
    assert nexigen_deps == {"nexigen_core"}, nexigen_deps
    assert "PUBLIC nexigen_core" in match.group(1)


# @scenario core/runtime-boundary#A module using runtime primitives ranks above them
def test_runtime_consumers_rank_above_runtime() -> None:
    ranks = {}
    for line in read("cmake/layering.tsv").splitlines():
        if line and not line.startswith("#"):
            cells = line.split("\t")
            ranks[cells[0]] = int(cells[1])
    assert ranks["runtime"] > ranks["core"]
    for module in ("logging", "metrics", "tracing", "chrono", "app", "exec"):
        assert ranks[module] > ranks["runtime"], module
    assert "#include <nexigen/runtime/worker_thread.hpp>" in read(
        "include/nexigen/logging/async_worker.hpp")
    assert_ok("check_layering.py", root=ROOT)


# @scenario core/runtime-boundary#Core carries no runtime type
def test_core_headers_declare_no_runtime_type() -> None:
    output = assert_ok("check_layering.py", root=ROOT)
    assert "layering: ok" in output
    core_headers = sorted((ROOT / "include" / "nexigen" / "core").rglob("*.hpp"))
    assert core_headers
    for path in core_headers:
        text = path.read_text(encoding="utf-8")
        for declaration in ("class ThreadSpec", "struct ThreadSpec", "class WorkerThread",
                            "struct WorkerThread", "class SpscRingBuffer",
                            "class ShardPool", "struct WorkerTuning"):
            assert declaration not in text, (path, declaration)

PUBLIC_SURFACE_LIST_HEADER = "# header\tmodule\treason\tdeadline\n"


def write_public_surface_fixture(root: Path, headers: dict[str, str],
                                 rows: list[str] | None = None) -> None:
    base = root / "include" / "nexigen"
    for relative, content in headers.items():
        path = base / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
    listing = root / "cmake" / "public-surface.tsv"
    listing.parent.mkdir(parents=True, exist_ok=True)
    listing.write_text(PUBLIC_SURFACE_LIST_HEADER + "".join(rows or []),
                       encoding="utf-8")


def run_public_surface_fixture(root: Path) -> tuple[int, str]:
    return run_gate("check_public_surface.py", "--today", "2027-01-02", root=root)


# @scenario quality/public-surface#A signature type is promoted
def test_public_surface_signature_type_is_promoted() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/signature.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct SignatureType { int value; }; }\n"),
            "demo/user.hpp": (
                "#pragma once\n#include <nexigen/demo/signature.hpp>\n"
                "namespace nexigen::demo { detail::SignatureType make_public(); }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output
        assert "2 public header(s), 0 listed" in output, output


# @scenario quality/public-surface#An inline-body-only helper is not promoted
def test_public_surface_inline_body_helper_is_not_promoted() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/body.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct InlineHelper { int value; }; }\n"
                "namespace nexigen::demo { inline int use() { "
                "detail::InlineHelper helper{}; return helper.value; } }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 1, output
        assert "nexigen/demo/body.hpp is not backed by a public declaration" in output, output
        # The fixed layout keeps the helper in detail/ and puts the body in a
        # compiled unit, so the public header parses without the detail type.
        write_public_surface_fixture(root, {
            "demo/detail/inline.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct InlineHelper { int value; }; }\n"),
            "demo/body.hpp": (
                "#pragma once\nnamespace nexigen::demo { int use(); }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output
        assert "1 public header(s), 0 listed" in output, output


# @scenario quality/public-surface#A member-only type is made opaque
def test_public_surface_member_only_type_is_made_opaque() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/member.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct MemberOnly { int value; }; }\n"),
            "demo/holder.hpp": (
                "#pragma once\n#include <nexigen/demo/member.hpp>\n"
                "namespace nexigen::demo {\n"
                "class Holder {\n"
                "public:\n"
                "    Holder();\n"
                "private:\n"
                "    detail::MemberOnly value_;\n"
                "};\n"
                "}\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 1, output
        assert "nexigen/demo/member.hpp is not backed by a public declaration" in output, output
        (root / "include" / "nexigen" / "demo" / "member.hpp").unlink()
        write_public_surface_fixture(root, {
            "demo/detail/member.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct MemberOnly { int value; }; }\n"),
            "demo/holder.hpp": (
                "#pragma once\nnamespace nexigen::demo { class Holder { "
                "public: Holder(); struct Impl; private: struct Impl* impl_; }; }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output


# @scenario quality/public-surface#A header-only template may be promoted
def test_public_surface_template_base_may_be_promoted() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/template_base.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct TemplateBase { int value; }; }\n"),
            "demo/widget.hpp": (
                "#pragma once\n#include <nexigen/demo/template_base.hpp>\n"
                "namespace nexigen::demo { template <class T> struct Widget : "
                "public detail::TemplateBase { T payload; }; }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output
        assert "2 public header(s), 0 listed" in output, output


# @scenario quality/public-surface#Hot-path template state stays public
def test_public_surface_hot_path_template_state_stays_public() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/hot.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { template <class T> struct HotState "
                "{ T value; }; }\nnamespace nexigen::demo { template <class T> inline "
                "void record(T& value) { detail::HotState<T> state{value}; (void)state; } }\n"),
        }, rows=["nexigen/demo/hot.hpp\tdemo\trecording path needs inline state\t2027-12-31\n"])
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output
        assert "1 public header(s), 1 listed" in output, output
        listing = root / "cmake" / "public-surface.tsv"
        text = listing.read_text(encoding="utf-8")
        assert "recording path needs inline state" in text
        assert "2027-12-31" in text


# @scenario quality/public-surface#An unlisted helper fails
def test_public_surface_unlisted_helper_fails() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/helper.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct UnlistedHelper { int value; }; }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 1, output
        assert "nexigen/demo/helper.hpp is not backed by a public declaration" in output, output
        assert "public-surface.tsv" in output, output


# @scenario quality/public-surface#An expired row fails
def test_public_surface_expired_row_fails() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/helper.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct ExpiringHelper { int value; }; }\n"),
        }, rows=["nexigen/demo/helper.hpp\tdemo\ttemporary helper\t2026-01-01\n"])
        rc, output = run_public_surface_fixture(root)
        assert rc == 1, output
        assert "row expired on 2026-01-01" in output, output


# @scenario quality/public-surface#The list only shrinks
def test_public_surface_list_only_shrinks() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/helper.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct ShrinkingHelper { int value; }; }\n"),
            "demo/user.hpp": (
                "#pragma once\n#include <nexigen/demo/helper.hpp>\n"
                "namespace nexigen::demo { detail::ShrinkingHelper make_helper(); }\n"),
        }, rows=["nexigen/demo/helper.hpp\tdemo\tnow signature backed\t2027-12-31\n"])
        rc, output = run_public_surface_fixture(root)
        assert rc == 1, output
        assert "stale row, header is now signature-backed: nexigen/demo/helper.hpp" in output, output
        write_public_surface_fixture(root, {
            "demo/helper.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo::detail { struct ShrinkingHelper { int value; }; }\n"),
            "demo/user.hpp": (
                "#pragma once\n#include <nexigen/demo/helper.hpp>\n"
                "namespace nexigen::demo { detail::ShrinkingHelper make_helper(); }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output


# @scenario quality/public-surface#A public-namespace header needs no row
def test_public_surface_public_namespace_header_needs_no_row() -> None:
    with tempfile.TemporaryDirectory(prefix="nexigen-surface-") as tmp:
        root = Path(tmp)
        write_public_surface_fixture(root, {
            "demo/api.hpp": (
                "#pragma once\n"
                "namespace nexigen::demo { struct PublicApi { int value; }; }\n"),
        })
        rc, output = run_public_surface_fixture(root)
        assert rc == 0, output
        assert "1 public header(s), 0 listed" in output, output


TESTS = [
    test_public_surface_face_count_and_components,
    test_removed_inventory_exact,
    test_frozen_value_grouping_layout_rule,
    test_no_compatibility_shims,
    test_removed_headers_disappear,
    test_pch_prelude_left_installed_tree,
    test_json_reach_and_direct_carriers,
    test_ratio_and_closure_ceilings,
    test_authorities_and_tests_match,
    test_merged_symbols_present_and_preserved,
    test_cmake_ownership_and_install_surface,
    test_config_api_and_external_contracts,
    test_runtime_and_hot_path_invariants,
    test_501st_public_header_fails_closed,
    test_stale_ceiling_after_removal_fails,
    test_net_shrink_rule_documented,
    test_reintroduction_and_stale_lists_fail_closed,
    test_traceability_and_facts,
    test_adr_and_documentation_record_compression,
    test_final_sequential_matrix_contract,
    test_thread_management_ccn_budget,
    test_runtime_module_depends_only_on_core,
    test_runtime_consumers_rank_above_runtime,
    test_core_headers_declare_no_runtime_type,
    test_public_surface_signature_type_is_promoted,
    test_public_surface_inline_body_helper_is_not_promoted,
    test_public_surface_member_only_type_is_made_opaque,
    test_public_surface_template_base_may_be_promoted,
    test_public_surface_hot_path_template_state_stays_public,
    test_public_surface_unlisted_helper_fails,
    test_public_surface_expired_row_fails,
    test_public_surface_list_only_shrinks,
    test_public_surface_public_namespace_header_needs_no_row,
]


def main() -> int:
    failures = 0
    for test in TESTS:
        try:
            test()
            print(f"ok   {test.__name__}")
        except Exception as error:  # noqa: BLE001 - test runner reports every failure
            failures += 1
            print(f"FAIL {test.__name__}: {error}")
    print(f"public-surface-compression: {len(TESTS) - failures}/{len(TESTS)} passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
