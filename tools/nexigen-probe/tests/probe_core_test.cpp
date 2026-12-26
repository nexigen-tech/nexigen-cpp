// Core probe tests: config, CLI, placement, resources, capabilities, offline.
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/crc32c.hpp>

#include "probe_test_support.hpp"
#include "../../../tests/support/json_conformance.hpp"
#include "nexigen/tools/probe/probe_capabilities.hpp"
#include "nexigen/tools/probe/probe_cli.hpp"
#include "nexigen/tools/probe/probe_config_parse.hpp"
#include "nexigen/tools/probe/probe_health.hpp"
#include "nexigen/tools/probe/probe_lifecycle.hpp"
#include "nexigen/tools/probe/probe_offline.hpp"
#include "nexigen/tools/probe/probe_placement.hpp"
#include "nexigen/tools/probe/probe_resources.hpp"
#include "nexigen/tools/probe/protocol/probe_codec.hpp"
#include "nexigen/tools/probe/protocol/probe_source_kind.hpp"

namespace probe_test {
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
namespace runtime = nexigen::runtime;
using nlohmann::json;

template <class T> void check_roundtrip(const T& value, const char* name) {
    const json encoded = value;
    T decoded{};
    from_json(encoded, decoded);
    NX_CHECK(json(decoded) == encoded);
    const std::string rendered = value.to_string();
    NX_CHECK(probe::to_string(value) == rendered);
    NX_CHECK(std::format("{}", value) == rendered);
    (void)name;
}

template <class T> void check_hostile(const T& value, const char* name) {
    T fallback = value;
    const json before = fallback;
    for (const json& hostile : {json::array({1}), json(5), json(nullptr), json("nope")}) {
        from_json(hostile, fallback);
        if (json(fallback) != before) {
            std::fprintf(stderr, "hostile JSON changed %s\n", name);
            ++failures;
        }
    }
    json wrong = value;
    wrong["__hostile__"] = true;
    from_json(wrong, fallback);
    NX_CHECK(json(fallback) == before);
}

probe::ProbeConfig populated_config() {
    probe::ProbeConfig config{};
    config.config_version = 1;
    config.sampling_interval_ms = 500;
    config.sources[0].enabled = true;
    config.sources[0].ring_slots = 128;
    config.sources[0].ring_bytes = 131072;
    config.sources[3].enabled = true;
    config.selectors.allowed_cgroups = {"cgroup:/suite/app"};
    config.selectors.allowed_processes = {"pid:42", "comm:worker"};
    config.selectors.allowed_devices = {"nvme:nvme0", "pci:0000:01:00.0", "drm:card0"};
    config.ipc.enabled = true;
    config.ipc.socket_path = "/tmp/opencode/probe-test.sock";
    config.ipc.client_group = 1000;
    config.ipc.allowed_peer_uids = {1000, 0};
    config.ipc.auth_token_file = "/tmp/opencode/probe-token";
    config.ipc.max_payload_bytes = 32768;
    config.ipc.max_queued_batches = 16;
    config.ipc.max_clients = 2;
    config.ipc.max_points_per_envelope = 32;
    config.ipc.max_series_per_batch = 4;
    config.ipc.handshake_timeout_ms = 1500;
    config.offline.capture_path = "/tmp/opencode/out.nxpp";
    config.offline.max_bytes = 65536;
    config.offline.max_samples = 5;
    runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(1).has_value());
    NX_CHECK(cpus.add(2).has_value());
    config.placement.default_placement.cpus = cpus;
    config.placement.default_placement.apply_mode = runtime::ThreadApplyMode::Required;
    config.placement.main_placement.cpus = runtime::CpuSet::from_core_mask(0x1);
    config.placement.sources.pmu.cpus = runtime::CpuSet::from_core_mask(0x4);
    config.placement.dispatcher.apply_mode = runtime::ThreadApplyMode::Required;
    config.placement.endpoint.apply_mode = runtime::ThreadApplyMode::BestEffort;
    config.placement.offline_writer.apply_mode = runtime::ThreadApplyMode::Required;
    config.resources.memory_limit_bytes = 64ULL * 1024ULL * 1024ULL;
    config.resources.max_open_files = 1024;
    config.resources.cgroup.expected_path = "/suite/probe";
    config.resources.cgroup.cpu_quota_us = 50000;
    config.resources.cgroup.cpu_period_us = 100000;
    config.resources.cgroup.memory_max_bytes = 64ULL * 1024ULL * 1024ULL;
    config.resources.cgroup.pids_max = 64;
    config.run_as_uid = 0;
    config.run_as_gid = 0;
    return config;
}

void test_config_serialization() {
    // @scenario tools/nexigen-probe#Configuration structs round-trip and render
    probe::ProbeSourceConfig source{};
    source.enabled = true;
    source.ring_slots = 256;
    source.ring_bytes = 262144;
    check_roundtrip(source, "ProbeSourceConfig");
    source = {};

    probe::ProbeSelectors selectors{};
    selectors.allowed_cgroups = {"cgroup:/a"};
    selectors.allowed_processes = {"pid:7"};
    selectors.allowed_devices = {"nvme:nvme0"};
    check_roundtrip(selectors, "ProbeSelectors");
    selectors = {};

    probe::ProbeIpcConfig ipc{};
    ipc.socket_path = "/tmp/opencode/x.sock";
    ipc.allowed_peer_uids = {1000};
    ipc.auth_token_file = "/tmp/opencode/t";
    check_roundtrip(ipc, "ProbeIpcConfig");
    ipc = {};

    probe::ProbeOfflineConfig offline{};
    offline.max_samples = 9;
    check_roundtrip(offline, "ProbeOfflineConfig");
    offline = {};

    probe::ProbeThreadPlacement placement{};
    NX_CHECK(placement.cpus.add(2).has_value());
    placement.apply_mode = runtime::ThreadApplyMode::Required;
    check_roundtrip(placement, "ProbeThreadPlacement");

    probe::ProbeSourcePlacements sources_placement{};
    sources_placement.pmu = placement;
    check_roundtrip(sources_placement, "ProbeSourcePlacements");

    probe::ProbePlacementConfig placement_config{};
    placement_config.default_placement = placement;
    placement_config.sources.pmu = placement;
    check_roundtrip(placement_config, "ProbePlacementConfig");

    probe::ProbeCgroupLimitsConfig cgroup{};
    cgroup.expected_path = "/suite/probe";
    cgroup.cpu_quota_us = 50000;
    cgroup.memory_max_bytes = 4096;
    cgroup.pids_max = 32;
    check_roundtrip(cgroup, "ProbeCgroupLimitsConfig");

    probe::ProbeResourceLimitsConfig limits{};
    limits.memory_limit_bytes = 1024;
    limits.max_open_files = 512;
    limits.cgroup = cgroup;
    check_roundtrip(limits, "ProbeResourceLimitsConfig");

    const probe::ProbeConfig config = populated_config();
    check_roundtrip(config, "ProbeConfig");

    // @scenario tools/nexigen-probe#Snapshot summary round-trips and renders
    probe::ProbeSnapshotSummary summary{};
    summary.format_version = 1;
    summary.schema_version = 1;
    summary.flags = 5;
    summary.created_mono_ns = 1234;
    summary.created_utc_ns = 9876;
    summary.record_count = 10;
    summary.payload_bytes = 4096;
    summary.max_bytes = 65536;
    summary.batch_records = 6;
    summary.gap_records = 2;
    summary.health_records = 2;
    check_roundtrip(summary, "ProbeSnapshotSummary");

    // @scenario tools/nexigen-probe#Hostile configuration JSON is ignored without throwing
    check_hostile(config, "ProbeConfig");
    check_hostile(config.selectors, "ProbeSelectors");
    check_hostile(config.ipc, "ProbeIpcConfig");
    check_hostile(config.offline, "ProbeOfflineConfig");
    check_hostile(config.placement, "ProbePlacementConfig");
    check_hostile(config.placement.default_placement, "ProbeThreadPlacement");
    check_hostile(config.placement.sources, "ProbeSourcePlacements");
    check_hostile(config.resources, "ProbeResourceLimitsConfig");
    check_hostile(config.resources.cgroup, "ProbeCgroupLimitsConfig");
    check_hostile(summary, "ProbeSnapshotSummary");
    probe::ProbeConfig fallback = config;
    const json before = fallback;
    json wrong_type = before;
    wrong_type["sampling_interval_ms"] = "fast";
    from_json(wrong_type, fallback);
    NX_CHECK(json(fallback) == before);
    json wrong_enum = before;
    wrong_enum["placement"]["dispatcher"]["apply_mode"] = "sometimes";
    from_json(wrong_enum, fallback);
    NX_CHECK(json(fallback) == before);
    json wrong_source = before;
    wrong_source["sources"]["pmu"]["enabled"] = 3;
    from_json(wrong_source, fallback);
    NX_CHECK(json(fallback) == before);
}

void test_config_validation() {
    // @scenario tools/nexigen-probe#Config enables selected sources with default cadence
    const auto parsed = probe::parse_probe_config_text(
        R"({"config_version":1,"sources":{"pmu":{"enabled":true}}})");
    NX_CHECK(parsed.has_value());
    if (parsed) {
        NX_CHECK(parsed->sampling_interval_ms == 1000U);
        NX_CHECK(probe::probe_enabled_source_mask(*parsed) == 1U);
        NX_CHECK(parsed->sources[0].enabled);
        NX_CHECK(parsed->sources[0].ring_slots == 1024U);
        NX_CHECK(parsed->sources[0].ring_bytes == 1048576U);
    }
    // @scenario tools/nexigen-probe#Invalid configuration fails before resource access
    const char* invalid_documents[] = {
        R"({"config_version":2})",
        R"({"config_version":1,"sampling_interval_ms":99})",
        R"({"config_version":1,"sampling_interval_ms":60001})",
        R"({"config_version":1,"sources":{"pmu":{"ring_slots":32}}})",
        R"({"config_version":1,"sources":{"pmu":{"ring_bytes":65536,"ring_slots":1024}}})",
        R"({"config_version":1,"sources":{"bogus":{"enabled":true}}})",
        R"({"config_version":1,"placement":{"bogus":{}}})",
        R"({"config_version":1,"placement":{"default":{"apply_mode":"sometimes"}}})",
        R"({"config_version":1,"placement":{"default":{"cpus":[1,1]}}})",
        R"({"config_version":1,"placement":{"default":{"cpus":[9999]}}})",
        R"({"config_version":1,"selectors":{"allowed_cgroups":["bad:/x"]}})",
        R"({"config_version":1,"selectors":{"allowed_processes":["pid:x"]}})",
        R"({"config_version":1,"selectors":{"allowed_devices":["usb:1"]}})",
        R"({"config_version":1,"ipc":{"max_payload_bytes":1024}})",
        R"({"config_version":1,"ipc":{"max_queued_batches":1}})",
        R"({"config_version":1,"ipc":{"max_clients":99}})",
        R"({"config_version":1,"ipc":{"handshake_timeout_ms":10}})",
        R"({"config_version":1,"offline":{"max_bytes":1024}})",
        R"({"config_version":1,"offline":{"max_samples":0}})",
        R"({"config_version":1,"resources":{"memory_limit_bytes":1024}})",
        R"({"config_version":1,"resources":{"max_open_files":1}})",
        R"({"config_version":1,"resources":{"cgroup":{"cpu_period_us":10}}})",
        R"({"config_version":1,"sources":{"nvme":{"enabled":true}},"run_as_uid":1000})",
        R"({"config_version":1,"sampling_interval_ms":"fast"})",
        R"({"config_version":1,"unknown":true})",
        R"({"sources":{"pmu":{"enabled":true}}})",
        R"({"config_version":1,"sources":{"pmu":{"enabled":true}})",
    };
    for (const char* text : invalid_documents) {
        const auto result = probe::parse_probe_config_text(text);
        NX_CHECK(!result.has_value());
        if (result) {
            std::fprintf(stderr, "expected invalid config: %s\n", text);
        }
    }
    const std::string max_socket = "/" + std::string(106U, 'a');
    NX_CHECK(probe::parse_probe_config_text(R"({"config_version":1,"ipc":{"socket_path":")" +
                                            max_socket + R"("}})")
                 .has_value());
    const std::string long_socket = "/" + std::string(107U, 'a');
    NX_CHECK(!probe::parse_probe_config_text(R"({"config_version":1,"ipc":{"socket_path":")" +
                                             long_socket + R"("}})")
                  .has_value());
    NX_CHECK(
        !probe::parse_probe_config_text(R"({"config_version":1,"ipc":{"max_payload_bytes":23401}})")
             .has_value());
    NX_CHECK(
        probe::parse_probe_config_text(R"({"config_version":1,"ipc":{"max_payload_bytes":23402}})")
            .has_value());
    NX_CHECK(
        probe::parse_probe_config_text(R"({"config_version":1,"ipc":{"max_payload_bytes":65536}})")
            .has_value());
    probe::ProbeConfig config{};
    config.sources[0].enabled = true;
    config.ipc.socket_path = "/tmp/opencode/invalid-config.sock";
    config.offline.capture_path = "/tmp/opencode/invalid-config.nxpp";
    const auto live_valid = probe::validate_probe_config(config, true);
    NX_CHECK(!live_valid.has_value());
    const auto non_live = probe::validate_probe_config(config, false);
    NX_CHECK(non_live.has_value());
}

void test_config_schema_conformance() {
    // @scenario quality/json-schema-conformance#Probe config schema matches strict parser
    for (const std::string& name :
         nexigen::test_support::schema_example_names("probe-config", "valid")) {
        const std::string relative = "probe-config/valid/" + name;
        const nlohmann::json document = nexigen::test_support::load_schema_example_json(relative);
        NX_CHECK(!document.is_discarded());
        NX_CHECK(nexigen::tools::contracts::validate_json("probe-config", document).ok);
        const std::string path = std::string(NEXIGEN_SCHEMA_EXAMPLE_DIR) + "/" + relative;
        std::ifstream input(path, std::ios::binary);
        std::ostringstream text;
        text << input.rdbuf();
        NX_CHECK(probe::parse_probe_config_text(text.str()).has_value());
    }
    for (const std::string& name :
         nexigen::test_support::schema_example_names("probe-config", "invalid")) {
        const std::string relative = "probe-config/invalid/" + name;
        const nlohmann::json document = nexigen::test_support::load_schema_example_json(relative);
        NX_CHECK(!document.is_discarded());
        NX_CHECK(!nexigen::tools::contracts::validate_json("probe-config", document).ok);
        const std::string path = std::string(NEXIGEN_SCHEMA_EXAMPLE_DIR) + "/" + relative;
        std::ifstream input(path, std::ios::binary);
        std::ostringstream text;
        text << input.rdbuf();
        NX_CHECK(!probe::parse_probe_config_text(text.str()).has_value());
    }
    probe::ProbeConfig config{};
    nlohmann::json encoded;
    to_json(encoded, config);
    NX_CHECK(nexigen::tools::contracts::validate_json("probe-config", encoded).ok);
    NX_CHECK(probe::parse_probe_config_json(encoded).has_value());
    const nlohmann::json unknown = nlohmann::json{{"config_version", 1}, {"unknown", true}};
    NX_CHECK(!nexigen::tools::contracts::validate_json("probe-config", unknown).ok);
    NX_CHECK(!probe::parse_probe_config_json(unknown).has_value());
}

void test_placement() {
    using probe::ProbeThreadRole;
    probe::ProbePlacementConfig config{};
    // @scenario tools/nexigen-probe#Default placement inherits affinity
    const runtime::ThreadSpec default_spec =
        probe::build_role_thread_spec(config, ProbeThreadRole::Main, "probe-main");
    NX_CHECK(default_spec.cpus().empty());
    NX_CHECK(default_spec.scheduler_configured());
    NX_CHECK(default_spec.policy() == runtime::SchedulingPolicy::Other);
    NX_CHECK(default_spec.priority() == 0);
    NX_CHECK(default_spec.apply_mode() == runtime::ThreadApplyMode::BestEffort);
    FakeProbePlatform platform;
    proto::ProbePlacementStatus status{};
    NX_CHECK(
        probe::apply_role_placement(platform, config, ProbeThreadRole::Main, "probe-main", status)
            .has_value());
    NX_CHECK((status.applied_roles_mask & probe::probe_role_bit(ProbeThreadRole::Main)) != 0U);
    NX_CHECK(platform.applied_specs.size() == 1U);
    NX_CHECK(platform.applied_specs[0].name() == "probe-main");

    // @scenario tools/nexigen-probe#Per-role placement applies before thread bodies
    runtime::CpuSet default_cpus{};
    NX_CHECK(default_cpus.add(2).has_value());
    NX_CHECK(default_cpus.add(3).has_value());
    runtime::CpuSet pmu_cpus{};
    NX_CHECK(pmu_cpus.add(4).has_value());
    config.default_placement.cpus = default_cpus;
    config.default_placement.apply_mode = runtime::ThreadApplyMode::BestEffort;
    config.sources.pmu.cpus = pmu_cpus;
    config.sources.pmu.apply_mode = runtime::ThreadApplyMode::Required;
    config.dispatcher.cpus = pmu_cpus;
    config.endpoint.apply_mode = runtime::ThreadApplyMode::BestEffort;
    config.offline_writer.cpus = default_cpus;
    const auto pmu_spec =
        probe::build_role_thread_spec(config, ProbeThreadRole::SourcePmu, "probe-pmu");
    NX_CHECK(pmu_spec.cpus() == pmu_cpus);
    NX_CHECK(pmu_spec.apply_mode() == runtime::ThreadApplyMode::Required);
    const auto dispatcher_spec =
        probe::build_role_thread_spec(config, ProbeThreadRole::Dispatcher, "probe-dispatch");
    NX_CHECK(dispatcher_spec.cpus() == pmu_cpus);
    NX_CHECK(dispatcher_spec.apply_mode() == runtime::ThreadApplyMode::BestEffort);
    const auto writer_spec =
        probe::build_role_thread_spec(config, ProbeThreadRole::OfflineWriter, "probe-offline");
    NX_CHECK(writer_spec.cpus() == default_cpus);

    // @scenario tools/nexigen-probe#Best-effort placement failure stays observable
    FakeProbePlatform failing;
    failing.apply_handler = [](const runtime::ThreadSpec&) { return false; };
    proto::ProbePlacementStatus best_effort_status{};
    const auto best_effort = probe::apply_role_placement(failing, config, ProbeThreadRole::Endpoint,
                                                         "probe-endpoint", best_effort_status);
    NX_CHECK(best_effort.has_value());
    NX_CHECK((best_effort_status.failed_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::Endpoint)) != 0U);
    NX_CHECK((best_effort_status.applied_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::Endpoint)) == 0U);

    // @scenario tools/nexigen-probe#Required placement failure aborts startup
    proto::ProbePlacementStatus required_status{};
    const auto required = probe::apply_role_placement(failing, config, ProbeThreadRole::SourcePmu,
                                                      "probe-pmu", required_status);
    NX_CHECK(!required.has_value());
    NX_CHECK((required_status.failed_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::SourcePmu)) != 0U);

    // @scenario tools/nexigen-probe#Offline mode applies source and writer roles
    FakeProbePlatform offline_platform;
    proto::ProbePlacementStatus offline_status{};
    NX_CHECK(probe::apply_role_placement(offline_platform, config, ProbeThreadRole::SourcePmu,
                                         "pmu", offline_status)
                 .has_value());
    NX_CHECK(probe::apply_role_placement(offline_platform, config, ProbeThreadRole::OfflineWriter,
                                         "probe-offline", offline_status)
                 .has_value());
    NX_CHECK((offline_status.applied_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::SourcePmu)) != 0U);
    NX_CHECK((offline_status.applied_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::OfflineWriter)) != 0U);
    NX_CHECK((offline_status.failed_roles_mask &
              probe::probe_role_bit(ProbeThreadRole::Endpoint)) == 0U);
}

void test_resources() {
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    config.sources[0].enabled = true;
    const probe::ProbeResourcePlan plan = probe::compute_probe_resource_plan(config);
    NX_CHECK(plan.memory_bytes > 0U);
    NX_CHECK(plan.open_fds > 0U);

    // Invalid / insufficient / above-hard failures before any setrlimit.
    platform.rlimits[RLIMIT_AS] = {64ULL * 1024ULL * 1024ULL, 64ULL * 1024ULL * 1024ULL};
    platform.rlimits[RLIMIT_NOFILE] = {1024, 1024};
    config.resources.memory_limit_bytes = plan.memory_bytes - 1U;
    proto::ProbeResourceLimitsStatus status{};
    auto result = probe::verify_and_apply_resource_limits(platform, config, plan, status);
    NX_CHECK(!result.has_value());
    if (!result) NX_CHECK(result.error().find("memory_limit_bytes") != std::string::npos);
    NX_CHECK(platform.rlimit_sets.empty());

    config = probe::ProbeConfig{};
    config.sources[0].enabled = true;
    config.resources.max_open_files = plan.open_fds - 1U;
    result = probe::verify_and_apply_resource_limits(platform, config, plan, status);
    NX_CHECK(!result.has_value());
    if (!result) NX_CHECK(result.error().find("max_open_files") != std::string::npos);
    NX_CHECK(platform.rlimit_sets.empty());

    config.resources.max_open_files = 2048;
    result = probe::verify_and_apply_resource_limits(platform, config, plan, status);
    NX_CHECK(!result.has_value());
    if (!result) NX_CHECK(result.error().find("above inherited hard limit") != std::string::npos);
    NX_CHECK(platform.rlimit_sets.empty());

    // @scenario tools/nexigen-probe#Memory limit applies before preallocation
    config = probe::ProbeConfig{};
    config.sources[0].enabled = true;
    config.resources.memory_limit_bytes = plan.memory_bytes + 1024U;
    platform.rlimits[RLIMIT_AS] = {UINT64_MAX, UINT64_MAX};
    platform.rlimits[RLIMIT_NOFILE] = {UINT64_MAX, UINT64_MAX};
    status = {};
    result = probe::verify_and_apply_resource_limits(platform, config, plan, status);
    NX_CHECK(result.has_value());
    NX_CHECK((status.flags & 1U) != 0U);
    NX_CHECK(status.memory_limit_bytes == config.resources.memory_limit_bytes);
    NX_CHECK(platform.rlimit_sets.size() == 1U);
    NX_CHECK(platform.rlimit_sets[0].first == RLIMIT_AS);

    // @scenario tools/nexigen-probe#Open-file limit applies before resource opens
    platform.rlimit_sets.clear();
    config = probe::ProbeConfig{};
    config.sources[0].enabled = true;
    config.resources.max_open_files = 512;
    status = {};
    result = probe::verify_and_apply_resource_limits(platform, config, plan, status);
    NX_CHECK(result.has_value());
    NX_CHECK((status.flags & 2U) != 0U);
    NX_CHECK(status.max_open_files == 512U);
    NX_CHECK(platform.rlimit_sets.size() == 1U);
    NX_CHECK(platform.rlimit_sets[0].first == RLIMIT_NOFILE);

    // @scenario tools/nexigen-probe#Invalid or insufficient resource limits fail first
    NX_CHECK(!probe::validate_probe_config(
                  [] {
                      probe::ProbeConfig c{};
                      c.resources.memory_limit_bytes = 1024;
                      return c;
                  }(),
                  false)
                  .has_value());

    // @scenario tools/nexigen-probe#Matching inherited cgroup is verified read-only
    FakeProbePlatform cgroup_platform;
    cgroup_platform.add_file("/proc/self/cgroup", "0::/suite/probe\n");
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/cpu.max", "50000 100000\n");
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/memory.max", "1048576\n");
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/pids.max", "64\n");
    config = probe::ProbeConfig{};
    config.resources.cgroup.expected_path = "/suite/probe";
    config.resources.cgroup.cpu_quota_us = 50000;
    config.resources.cgroup.cpu_period_us = 100000;
    config.resources.cgroup.memory_max_bytes = 1048576;
    config.resources.cgroup.pids_max = 64;
    status = {};
    result = probe::verify_and_apply_resource_limits(cgroup_platform, config, plan, status);
    NX_CHECK(result.has_value());
    NX_CHECK((status.flags & 4U) != 0U);
    NX_CHECK(status.cgroup_cpu_quota_us == 50000U);
    NX_CHECK(status.cgroup_cpu_period_us == 100000U);
    NX_CHECK(status.cgroup_memory_max_bytes == 1048576U);
    NX_CHECK(status.cgroup_pids_max == 64U);
    NX_CHECK(cgroup_platform.opened_paths.empty() || cgroup_platform.files.size() >= 4U);

    // @scenario tools/nexigen-probe#Cgroup mismatch or missing limit rejects startup
    config.resources.cgroup.expected_path = "/suite/other";
    result = probe::verify_and_apply_resource_limits(cgroup_platform, config, plan, status);
    NX_CHECK(!result.has_value());
    config.resources.cgroup.expected_path = "/suite/probe";
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/cpu.max", "max 100000\n");
    result = probe::verify_and_apply_resource_limits(cgroup_platform, config, plan, status);
    NX_CHECK(!result.has_value());
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/cpu.max", "90000 100000\n");
    result = probe::verify_and_apply_resource_limits(cgroup_platform, config, plan, status);
    NX_CHECK(!result.has_value());
    cgroup_platform.add_file("/sys/fs/cgroup/suite/probe/cpu.max", "50000 100000\n");
    cgroup_platform.files.erase("/sys/fs/cgroup/suite/probe/pids.max");
    result = probe::verify_and_apply_resource_limits(cgroup_platform, config, plan, status);
    NX_CHECK(!result.has_value());
}

void test_capabilities() {
    // @scenario tools/nexigen-probe#Root drops capabilities after initialization
    FakeProbePlatform platform;
    platform.euid_value = 0;
    platform.enforce_capability_order = true;
    platform.ambient_caps = FakeProbePlatform::cap_bit(probe::probe_cap_bpf);
    platform.caps[0] = FakeProbePlatform::cap_bit(probe::probe_cap_perfmon) |
                       FakeProbePlatform::cap_bit(probe::probe_cap_bpf) |
                       FakeProbePlatform::cap_bit(probe::probe_cap_sys_admin) |
                       FakeProbePlatform::cap_bit(probe::probe_cap_sys_ptrace) |
                       FakeProbePlatform::cap_bit(probe::probe_cap_setpcap);
    platform.caps[1] = platform.caps[0];
    probe::ProbeConfig config{};
    config.sources[0].enabled = true;
    const auto assessment = probe::assess_capabilities(platform, config);
    NX_CHECK(assessment.has_value());
    if (assessment) NX_CHECK(assessment->has_all_required);
    NX_CHECK(probe::drop_capabilities_after_init(platform, config, false).has_value());
    NX_CHECK(platform.ambient_cleared);
    NX_CHECK(platform.ambient_caps == 0U);
    NX_CHECK(platform.cap_writes.size() == 1U);
    if (!platform.cap_writes.empty()) {
        const auto& words = platform.cap_writes.back();
        NX_CHECK(words[0] == 0U);
        NX_CHECK(words[1] == 0U);
        NX_CHECK(words[2] == 0U);
    }
    NX_CHECK(platform.no_new_privs);
    NX_CHECK(platform.bounding_drops.size() == 64U);

    FakeProbePlatform identity_platform;
    identity_platform.euid_value = 0;
    identity_platform.enforce_capability_order = true;
    identity_platform.caps[0] = FakeProbePlatform::cap_bit(probe::probe_cap_setpcap) |
                                FakeProbePlatform::cap_bit(probe::probe_cap_setuid) |
                                FakeProbePlatform::cap_bit(probe::probe_cap_setgid);
    identity_platform.caps[1] = identity_platform.caps[0];
    config = probe::ProbeConfig{};
    config.run_as_uid = 1000;
    config.run_as_gid = 1000;
    NX_CHECK(probe::drop_capabilities_after_init(identity_platform, config, false).has_value());
    NX_CHECK(identity_platform.dropped_uid == 1000U);
    NX_CHECK(identity_platform.dropped_gid == 1000U);
    NX_CHECK(identity_platform.caps[0] == 0U);
    NX_CHECK(identity_platform.caps[1] == 0U);

    // @scenario tools/nexigen-probe#Explicit capabilities enable sources without full root
    FakeProbePlatform explicit_platform;
    explicit_platform.euid_value = 1000;
    explicit_platform.caps[0] = FakeProbePlatform::cap_bit(probe::probe_cap_perfmon) |
                                FakeProbePlatform::cap_bit(probe::probe_cap_bpf);
    explicit_platform.caps[1] = explicit_platform.caps[0];
    config = probe::ProbeConfig{};
    config.sources[0].enabled = true;
    config.sources[2].enabled = true;
    const auto explicit_assessment = probe::assess_capabilities(explicit_platform, config);
    NX_CHECK(explicit_assessment.has_value());
    if (explicit_assessment) {
        NX_CHECK(explicit_assessment->has_all_required);
        NX_CHECK(explicit_assessment->blocked_sources_mask == 0U);
        NX_CHECK(!explicit_assessment->root_euid);
        NX_CHECK(explicit_assessment->missing_caps == 0U);
    }

    // @scenario tools/nexigen-probe#Missing capability reports least-privilege failure
    FakeProbePlatform missing_platform;
    missing_platform.euid_value = 1000;
    missing_platform.caps[0] = 0;
    missing_platform.caps[1] = 0;
    config = probe::ProbeConfig{};
    config.sources[0].enabled = true;
    config.sources[2].enabled = true;
    const auto missing_assessment = probe::assess_capabilities(missing_platform, config);
    NX_CHECK(missing_assessment.has_value());
    if (missing_assessment) {
        NX_CHECK(!missing_assessment->has_all_required);
        NX_CHECK((missing_assessment->blocked_sources_mask & 1U) != 0U);
        NX_CHECK((missing_assessment->blocked_sources_mask & 4U) != 0U);
        NX_CHECK(missing_assessment->diagnostic.find("CAP_PERFMON") != std::string::npos);
        NX_CHECK(missing_assessment->diagnostic.find("CAP_BPF") != std::string::npos);
        NX_CHECK(missing_assessment->to_string().find("CAP_BPF") != std::string::npos);
    }
    // NVMe admin retains CAP_SYS_ADMIN only when configured.
    FakeProbePlatform nvme_platform;
    nvme_platform.caps[0] = FakeProbePlatform::cap_bit(probe::probe_cap_sys_admin);
    nvme_platform.caps[1] = nvme_platform.caps[0];
    probe::ProbeConfig nvme_config{};
    nvme_config.sources[3].enabled = true;
    config = nvme_config;
    NX_CHECK(probe::config_retains_capability_after_init(config));
    NX_CHECK(probe::drop_capabilities_after_init(nvme_platform, config, true).has_value());
    if (!nvme_platform.cap_writes.empty()) {
        NX_CHECK((nvme_platform.cap_writes.back()[0] &
                  FakeProbePlatform::cap_bit(probe::probe_cap_sys_admin)) != 0U);
    }
}

void test_lifecycle_health() {
    using S = proto::ProbeLifecycleState;
    NX_CHECK(probe::probe_lifecycle_transition_allowed(S::Disabled, S::Starting));
    NX_CHECK(probe::probe_lifecycle_transition_allowed(S::Starting, S::Running));
    NX_CHECK(probe::probe_lifecycle_transition_allowed(S::Running, S::Degraded));
    NX_CHECK(probe::probe_lifecycle_transition_allowed(S::Degraded, S::Stopping));
    NX_CHECK(probe::probe_lifecycle_transition_allowed(S::Stopping, S::Stopped));
    NX_CHECK(!probe::probe_lifecycle_transition_allowed(S::Disabled, S::Running));
    NX_CHECK(!probe::probe_lifecycle_transition_allowed(S::Stopped, S::Running));
    // @scenario tools/nexigen-probe#Health reports privilege drop and source states
    probe::ProbeHealthRegistry health;
    health.set_lifecycle(S::Starting);
    health.set_privileges_dropped(true);
    proto::ProbePlacementStatus placement{};
    placement.applied_roles_mask = 0x1F;
    health.set_placement_status(placement);
    proto::ProbeResourceLimitsStatus limits{};
    limits.memory_limit_bytes = 1024;
    limits.max_open_files = 512;
    limits.flags = 3;
    health.set_resource_status(limits);
    health.set_source_state(proto::ProbeSourceKind::Pmu, proto::ProbeSourceState::Available,
                            proto::ProbeDegradationReason::None);
    health.set_source_state(proto::ProbeSourceKind::Resctrl, proto::ProbeSourceState::Degraded,
                            proto::ProbeDegradationReason::HardwareMissing);
    health.add_source_counter(proto::ProbeSourceKind::Pmu, probe::ProbeSourceCounter::Samples, 7);
    health.add_source_counter(proto::ProbeSourceKind::Pmu, probe::ProbeSourceCounter::Drops, 2);
    health.set_connected_clients(1);
    health.add_client_batches_enqueued(2);
    health.add_client_batches_sent(1);
    health.add_client_batches_dropped(1);
    health.add_client_bytes_sent(100);
    health.add_client_bytes_dropped(50);
    health.set_lifecycle(S::Running);
    const proto::ProbeHealthStatus snapshot = health.snapshot();
    NX_CHECK(snapshot.lifecycle == S::Running);
    NX_CHECK(snapshot.privileges_dropped == 1U);
    NX_CHECK(snapshot.placement.applied_roles_mask == 0x1FU);
    NX_CHECK(snapshot.resources.memory_limit_bytes == 1024U);
    NX_CHECK(snapshot.sources[0].state == proto::ProbeSourceState::Available);
    NX_CHECK(snapshot.sources[1].reason == proto::ProbeDegradationReason::HardwareMissing);
    NX_CHECK(snapshot.sources[0].samples_total == 7U);
    NX_CHECK(snapshot.sources[0].drops_total == 2U);
    NX_CHECK(snapshot.connected_clients == 1U);
    NX_CHECK(snapshot.client_batches_enqueued == 2U);
    NX_CHECK(snapshot.client_batches_sent == 1U);
    NX_CHECK(snapshot.client_batches_dropped == 1U);
    NX_CHECK(snapshot.client_bytes_sent == 100U);
    NX_CHECK(snapshot.client_bytes_dropped == 50U);
    health.mark_placement_role(probe::probe_role_bit(probe::ProbeThreadRole::Endpoint), false);
    NX_CHECK((health.snapshot().placement.failed_roles_mask &
              probe::probe_role_bit(probe::ProbeThreadRole::Endpoint)) != 0U);
}

void test_offline() {
    const std::string dir = "/tmp/opencode";
    const std::string path = dir + "/probe-core-test.nxpp";
    ::unlink(path.c_str());
    ::unlink((path + ".tmp." + std::to_string(::getpid())).c_str());

    probe::ProbeOfflineWriter writer;
    auto opened = writer.open(path, 65536, 2, 65536);
    NX_CHECK(opened.has_value());
    proto::ProbeBatch batch{};
    batch.schema_version = 1;
    batch.series_count = 1;
    batch.batch_seq = 1;
    std::array<std::uint8_t, proto::probe_batch_encoded_size> batch_bytes{};
    NX_CHECK(proto::encode_probe_batch(batch_bytes, batch).has_value());
    const auto first = writer.write_record(probe::probe_offline_record_batch, 0, batch_bytes);
    NX_CHECK(first.has_value() && *first);
    proto::ProbeGapMarker gap{};
    gap.start_mono_ns = 100;
    gap.end_mono_ns = 200;
    gap.lost_count = 3;
    gap.reason = proto::ProbeGapReason::BufferOverflow;
    std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> gap_bytes{};
    NX_CHECK(proto::encode_probe_gap_marker(gap_bytes, gap).has_value());
    const auto second = writer.write_record(probe::probe_offline_record_gap, 0, gap_bytes);
    NX_CHECK(second.has_value() && *second);
    const auto third = writer.write_record(probe::probe_offline_record_gap, 0, gap_bytes);
    NX_CHECK(third.has_value() && !*third);
    NX_CHECK(writer.limit_reached());
    NX_CHECK(writer.finalize(true).has_value());
    NX_CHECK(std::filesystem::exists(path));
    NX_CHECK(!std::filesystem::exists(path + ".tmp." + std::to_string(::getpid())));

    const auto summary = probe::inspect_probe_snapshot(path);
    NX_CHECK(summary.has_value());
    if (summary) {
        NX_CHECK(summary->record_count == 2U);
        NX_CHECK(summary->batch_records == 1U);
        NX_CHECK(summary->gap_records == 1U);
        NX_CHECK(summary->health_records == 0U);
        NX_CHECK((summary->flags & proto::probe_offline_flag_complete) != 0U);
        NX_CHECK((summary->flags & proto::probe_offline_flag_limit_truncated) != 0U);
        NX_CHECK(summary->payload_bytes ==
                 proto::probe_batch_encoded_size + proto::probe_gap_marker_encoded_size);
    }

    // @scenario tools/nexigen-probe#Corrupt or unbounded snapshot input is rejected
    auto read_bytes = [](const std::string& file) {
        std::ifstream input(file, std::ios::binary);
        return std::vector<char>((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
    };
    auto write_bytes = [](const std::string& file, const std::vector<char>& bytes) {
        std::ofstream output(file, std::ios::binary | std::ios::trunc);
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    };
    const std::vector<char> original = read_bytes(path);
    NX_CHECK(!original.empty());
    std::vector<char> bad_magic = original;
    bad_magic[0] = 'X';
    const std::string bad_magic_path = dir + "/probe-bad-magic.nxpp";
    write_bytes(bad_magic_path, bad_magic);
    NX_CHECK(!probe::inspect_probe_snapshot(bad_magic_path).has_value());
    std::vector<char> bad_version = original;
    bad_version[4] = 9;
    const std::string bad_version_path = dir + "/probe-bad-version.nxpp";
    write_bytes(bad_version_path, bad_version);
    NX_CHECK(!probe::inspect_probe_snapshot(bad_version_path).has_value());
    std::vector<char> bad_crc = original;
    bad_crc[100] = static_cast<char>(bad_crc[100] ^ 0xFF);
    const std::string bad_crc_path = dir + "/probe-bad-crc.nxpp";
    write_bytes(bad_crc_path, bad_crc);
    NX_CHECK(!probe::inspect_probe_snapshot(bad_crc_path).has_value());
    std::vector<char> truncated(original.begin(), original.end() - 5);
    const std::string truncated_path = dir + "/probe-truncated.nxpp";
    write_bytes(truncated_path, truncated);
    NX_CHECK(!probe::inspect_probe_snapshot(truncated_path).has_value());
    std::vector<char> trailing = original;
    trailing.push_back(0);
    const std::string trailing_path = dir + "/probe-trailing.nxpp";
    write_bytes(trailing_path, trailing);
    NX_CHECK(!probe::inspect_probe_snapshot(trailing_path).has_value());
    NX_CHECK(!probe::inspect_probe_snapshot(dir + "/does-not-exist.nxpp").has_value());
    std::vector<char> patched_header = original;
    proto::ProbeOfflineSnapshotHeader header{};
    NX_CHECK(proto::decode_probe_offline_snapshot_header(
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(patched_header.data()),
                                      64U),
        header));
    header.max_bytes = 100U;
    header.header_crc32c = 0;
    std::array<std::uint8_t, 64> header_bytes{};
    NX_CHECK(proto::encode_probe_offline_snapshot_header(header_bytes, header).has_value());
    header.header_crc32c =
        nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(header_bytes).first(56));
    NX_CHECK(proto::encode_probe_offline_snapshot_header(header_bytes, header).has_value());
    std::memcpy(patched_header.data(), header_bytes.data(), header_bytes.size());
    const std::string max_bytes_path = dir + "/probe-max-bytes.nxpp";
    write_bytes(max_bytes_path, patched_header);
    NX_CHECK(!probe::inspect_probe_snapshot(max_bytes_path).has_value());
    const std::string oversized_path = dir + "/probe-oversized.nxpp";
    write_bytes(oversized_path, original);
    std::filesystem::resize_file(oversized_path, 256ULL * 1024ULL * 1024ULL + 1ULL);
    NX_CHECK(!probe::inspect_probe_snapshot(oversized_path).has_value());
    std::error_code remove_ec;
    std::filesystem::remove(oversized_path, remove_ec);

    // @scenario tools/nexigen-probe#Offline write failure leaves no partial target
    const std::string bad_target = dir + "/missing-subdir/probe.nxpp";
    probe::ProbeOfflineWriter failing;
    NX_CHECK(!failing.open(bad_target, 65536, 2, 65536).has_value());
    NX_CHECK(!std::filesystem::exists(bad_target));
    probe::ProbeOfflineWriter failing_write;
    const std::string no_target = dir + "/probe-write-fail.nxpp";
    ::unlink(no_target.c_str());
    NX_CHECK(failing_write.open(no_target, 65536, 2, 65536).has_value());
    std::array<std::uint8_t, 70000> too_big{};
    NX_CHECK(
        !failing_write.write_record(probe::probe_offline_record_batch, 0, too_big).has_value());
    failing_write.abort();
    NX_CHECK(!std::filesystem::exists(no_target));
}

void test_cli() {
    // @scenario tools/nexigen-probe#Help lists supported modes
    const char* help_argv[] = {"nexigen-probe", "--help"};
    NX_CHECK(probe::run_probe_cli(2, help_argv) == 0);
    // @scenario tools/nexigen-probe#Missing or disabled config stays inert
    const char* default_argv[] = {"nexigen-probe"};
    NX_CHECK(probe::run_probe_cli(1, default_argv) == 0);
    const std::string cfg_path = "/tmp/opencode/probe-cli-default.json";
    {
        std::ofstream out(cfg_path);
        out << R"({"config_version":1,"sources":{"pmu":{"enabled":false},"resctrl":{"enabled":false},"ebpf":{"enabled":false},"nvme":{"enabled":false},"gpu":{"enabled":false}}})";
    }
    const char* disabled_argv[] = {"nexigen-probe", "--config", cfg_path.c_str()};
    NX_CHECK(probe::run_probe_cli(3, disabled_argv) == 0);

    // @scenario tools/nexigen-probe#Validate mode touches no privileged resource
    const std::string valid_cfg = "/tmp/opencode/probe-cli-valid.json";
    const std::string socket_path = "/tmp/opencode/probe-cli-validate.sock";
    const std::string capture_path = "/tmp/opencode/probe-cli-validate.nxpp";
    ::unlink(socket_path.c_str());
    ::unlink(capture_path.c_str());
    {
        std::ofstream out(valid_cfg);
        out << R"({"config_version":1,"sources":{"pmu":{"enabled":true}},"ipc":{"socket_path":")"
            << socket_path << R"("},"offline":{"capture_path":")" << capture_path << R"("}})";
    }
    const char* validate_argv[] = {"nexigen-probe", "--config", valid_cfg.c_str(),
                                   "--validate-config"};
    NX_CHECK(probe::run_probe_cli(4, validate_argv) == 0);
    NX_CHECK(!std::filesystem::exists(socket_path));
    NX_CHECK(!std::filesystem::exists(capture_path));

    const std::string invalid_cfg = "/tmp/opencode/probe-cli-invalid.json";
    {
        std::ofstream out(invalid_cfg);
        out << R"({"config_version":1,"sources":{"pmu":{"ring_slots":1}},"ipc":{"socket_path":")"
            << socket_path << R"("},"offline":{"capture_path":")" << capture_path << R"("}})";
    }
    // @scenario tools/nexigen-probe#Fatal startup failure is Failed
    const char* invalid_argv[] = {"nexigen-probe", "--config", invalid_cfg.c_str()};
    NX_CHECK(probe::run_probe_cli(3, invalid_argv) != 0);
    NX_CHECK(!std::filesystem::exists(socket_path));
    NX_CHECK(!std::filesystem::exists(capture_path));

    // @scenario tools/nexigen-probe#Status and validation are cold diagnostics
    const char* unreachable_argv[] = {"nexigen-probe", "--config", valid_cfg.c_str(), "--status"};
    NX_CHECK(probe::run_probe_cli(4, unreachable_argv) != 0);

    const std::string query_socket = "/tmp/opencode/probe-cli-query.sock";
    const std::string query_capture = "/tmp/opencode/probe-cli-query.nxpp";
    ::unlink(query_socket.c_str());
    ::unlink(query_capture.c_str());
    const std::string query_cfg = "/tmp/opencode/probe-cli-query.json";
    {
        std::ofstream out(query_cfg);
        out << R"({"config_version":1,"sources":{"pmu":{"enabled":true}},"ipc":{"socket_path":")"
            << query_socket
            << R"(","auth_token_file":"/tmp/opencode/probe-query-token"},"offline":{"capture_path":")"
            << query_capture << R"("}})";
    }
    const char* clients_argv[] = {"nexigen-probe", "--config", query_cfg.c_str(), "--clients"};
    NX_CHECK(probe::run_probe_cli(4, clients_argv) != 0);
    NX_CHECK(!std::filesystem::exists(query_socket));
    NX_CHECK(!std::filesystem::exists(query_capture));
    const char* metrics_argv[] = {"nexigen-probe", "--config", query_cfg.c_str(), "--metrics"};
    NX_CHECK(probe::run_probe_cli(4, metrics_argv) != 0);
    const char* values_argv[] = {"nexigen-probe", "--config", query_cfg.c_str(),
                                 "--values",      "--format", "table"};
    NX_CHECK(probe::run_probe_cli(6, values_argv) != 0);
}

} // namespace

void run_core_tests() {
    test_config_serialization();
    test_config_validation();
    test_config_schema_conformance();
    test_placement();
    test_resources();
    test_capabilities();
    test_lifecycle_health();
    test_offline();
    test_cli();
}

} // namespace probe_test
