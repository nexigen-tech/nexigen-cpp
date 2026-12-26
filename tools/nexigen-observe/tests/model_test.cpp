// nexigen-observe — model vocabulary, configuration, CLI, and redaction tests.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>
#include "../../../tests/support/schema_example.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/observe/api_error.hpp>
#include <nexigen/observe/gap_reason.hpp>
#include <nexigen/observe/host_snapshot.hpp>
#include <nexigen/observe/host_source_status.hpp>
#include <nexigen/observe/json_helpers.hpp>
#include <nexigen/observe/host_warning.hpp>
#include <nexigen/observe/host_warning_kind.hpp>
#include <nexigen/observe/live_ring_config.hpp>
#include <nexigen/observe/liveness_assessment.hpp>
#include <nexigen/observe/liveness_state.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_degradation.hpp>
#include <nexigen/observe/observe_envelope.hpp>
#include <nexigen/observe/observe_log_record.hpp>
#include <nexigen/observe/observe_run_mode.hpp>
#include <nexigen/observe/series_gap.hpp>
#include <nexigen/observe/source_summary.hpp>
#include <nexigen/observe/sse_event_type.hpp>
#include <nexigen/observe/time_base_info.hpp>
#include <nexigen/observe/time_series.hpp>

namespace observe = nexigen::observe;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

template <class Enum, std::size_t N> void check_enum_roundtrip(const Enum (&values)[N]) {
    for (const Enum value : values) {
        const std::string_view text = observe::to_string(value);
        NX_CHECK(!text.empty());
        Enum parsed{};
        NX_CHECK(observe::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json encoded;
        observe::to_json(encoded, value);
        NX_CHECK(encoded.is_string() && encoded.get<std::string>() == text);
        Enum decoded{};
        observe::from_json(encoded, decoded);
        NX_CHECK(decoded == value);
        const Enum before = decoded;
        observe::from_json(nlohmann::json::array(), decoded);
        NX_CHECK(decoded == before);
        observe::from_json(nlohmann::json(42), decoded);
        NX_CHECK(decoded == before);
    }
}

void test_enum_roundtrips() {
    // @scenario tools/nexigen-observe#Run mode conversion round-trips
    // @scenario observe/live-data#Liveness state round-trips
    // @scenario observe/live-data#Degradation round-trips
    // @scenario observe/host-hardware#Host warning kind round-trips
    // @scenario observe/http-api#SSE event type conversion round-trips
    const observe::ObserveRunMode modes[] = {observe::ObserveRunMode::Live,
                                             observe::ObserveRunMode::Offline,
                                             observe::ObserveRunMode::Snapshot};
    check_enum_roundtrip(modes);
    const observe::LivenessState liveness[] = {
        observe::LivenessState::Alive, observe::LivenessState::Stale,
        observe::LivenessState::Absent, observe::LivenessState::Unknown,
        observe::LivenessState::Conflict};
    check_enum_roundtrip(liveness);
    const observe::ObserveDegradation degradations[] = {
        observe::ObserveDegradation::TimeBaseLost,
        observe::ObserveDegradation::UtcUnresolved,
        observe::ObserveDegradation::SmUnavailable,
        observe::ObserveDegradation::SmStale,
        observe::ObserveDegradation::PhmUnavailable,
        observe::ObserveDegradation::RecorderUnavailable,
        observe::ObserveDegradation::EmUnavailable,
        observe::ObserveDegradation::EmStale,
        observe::ObserveDegradation::ProbeUnavailable};
    check_enum_roundtrip(degradations);
    const observe::GapReason gaps[] = {observe::GapReason::IoxRingOverflow,
                                       observe::GapReason::StreamDiscontinuity,
                                       observe::GapReason::LiveRingOverflow,
                                       observe::GapReason::RecorderUnavailable,
                                       observe::GapReason::ClientResync,
                                       observe::GapReason::MetricBufferOverflow,
                                       observe::GapReason::MetricSourceUnavailable,
                                       observe::GapReason::MetricCounterReset,
                                       observe::GapReason::MetricBackpressure,
                                       observe::GapReason::MetricResync,
                                       observe::GapReason::MetricInvalidSample,
                                       observe::GapReason::MetricOverflow,
                                       observe::GapReason::MetricInternalError,
                                       observe::GapReason::Unknown};
    check_enum_roundtrip(gaps);
    const observe::SseEventType events[] = {
        observe::SseEventType::EntityDelta, observe::SseEventType::MetricBatch,
        observe::SseEventType::LogBatch,    observe::SseEventType::Event,
        observe::SseEventType::AppPhase,    observe::SseEventType::ObserveLog,
        observe::SseEventType::Gap,         observe::SseEventType::ResyncRequired};
    check_enum_roundtrip(events);
    const observe::HostWarningKind warnings[] = {
        observe::HostWarningKind::IrqRate, observe::HostWarningKind::IrqImbalance,
        observe::HostWarningKind::SoftirqRate, observe::HostWarningKind::RtCoreOverlap,
        observe::HostWarningKind::SensorThreshold};
    check_enum_roundtrip(warnings);
}

void test_struct_conversions() {
    // @scenario tools/nexigen-observe#Configuration conversion and diagnostics
    // @scenario observe/http-api#ApiError conversions round-trip and render
    // @scenario observe/http-api#Gaps carry reason and bounds
    // @scenario observe/http-api#Series arrays stay aligned
    // @scenario observe/http-api#Statistics arrays stay aligned
    // @scenario observe/http-api#UTC-unresolved series uses null timestamps
    // @scenario observe/http-api#Unresolved UTC is represented honestly
    // @scenario observe/live-data#Health reported flag is distinct
    // @scenario observe/live-data#Hostile live JSON is ignored
    // @scenario observe/live-data#Liveness assessment round-trips and renders
    // @scenario observe/live-data#No separate application heartbeat exists
    // @scenario observe/live-data#PHM lifecycle remains distinct
    // @scenario observe/http-api#Envelope and time-base conversions round-trip
    // @scenario observe/http-api#Series and gap conversions round-trip
    // @scenario observe/live-data#Live ring configuration converts safely
    // @scenario observe/host-hardware#Host snapshot round-trips and rejects hostile JSON
    observe::ObserveConfig config{};
    config.listen_host = "127.0.0.1";
    config.listen_port = 8091;
    config.auth_token = "super-secret-token";
    config.tls_cert = "/tmp/cert";
    config.tls_key = "/tmp/key";
    config.run_dir = "/tmp/run";
    config.session_path = "/tmp/session";
    config.snapshot_out = "/tmp/out.json";
    config.sample_interval_ms = 500;
    config.live_window_minutes = 30;
    config.max_series = 64;
    config.logging.directory = "/tmp/observe-logs";
    config.logging.file_name = "own.jsonl";
    config.logging.level = nexigen::core::LogLevel::Debug;
    config.logging.max_file_size_bytes = 1024ULL * 1024ULL;
    config.logging.max_files = 4;
    config.logging.max_total_bytes = 16ULL * 1024ULL * 1024ULL;
    NX_CHECK(config.threads.main.set_name("obs-main").has_value());
    NX_CHECK(config.threads.collector.set_name("obs-collector").has_value());
    NX_CHECK(config.threads.http.set_name("obs-http").has_value());
    NX_CHECK(config.threads.file_logger.set_name("obs-file").has_value());
    config.threads.collector.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    config.resources.memory_limit_bytes = 64ULL * 1024ULL * 1024ULL;
    config.resources.max_open_files = 1024;
    config.resources.allow_rt_priority = true;
    config.resources.cgroup.expected_path = "/suite";
    config.resources.cgroup.cpu_quota_us = 200000;
    config.resources.cgroup.cpu_period_us = 100000;
    NX_CHECK(config.validate().has_value());
    NX_CHECK(config.to_string().find("super-secret-token") == std::string::npos);
    NX_CHECK(config.to_string().find("<redacted>") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config.to_string());
    nlohmann::json encoded;
    observe::to_json(encoded, config);
    NX_CHECK(encoded.is_object());
    NX_CHECK(encoded["auth_token"] == "super-secret-token");
    NX_CHECK(config.to_string().find("super-secret-token") == std::string::npos);
    observe::ObserveConfig parsed{};
    NX_CHECK(observe::from_json_strict(encoded, parsed));
    NX_CHECK(parsed.auth_token == config.auth_token);
    NX_CHECK(parsed.listen_host == config.listen_host);
    NX_CHECK(parsed.listen_port == config.listen_port);
    NX_CHECK(parsed.logging.file_name == config.logging.file_name);
    NX_CHECK(parsed.logging.max_files == config.logging.max_files);
    NX_CHECK(parsed.threads.main.name() == "obs-main");
    NX_CHECK(parsed.threads.collector.name() == "obs-collector");
    NX_CHECK(parsed.threads.http.name() == "obs-http");
    NX_CHECK(parsed.threads.file_logger.name() == "obs-file");
    NX_CHECK(parsed.resources.cgroup.cpu_quota_us == 200000);
    NX_CHECK(parsed.sample_interval_ms == 500);
    NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), parsed));
    nlohmann::json bad = encoded;
    bad["unknown_key"] = true;
    NX_CHECK(!observe::from_json_strict(bad, parsed));

    observe::LiveRingConfig ring{};
    NX_CHECK(ring.validate().has_value());
    NX_CHECK(ring.window_samples() == 3600U);
    nlohmann::json ring_json;
    observe::to_json(ring_json, ring);
    observe::LiveRingConfig ring_round{};
    observe::from_json(ring_json, ring_round);
    NX_CHECK(ring_round.sample_interval_ms == ring.sample_interval_ms);
    NX_CHECK(observe::to_string(ring_round) == ring.to_string());
    NX_CHECK(std::format("{}", ring_round) == ring.to_string());
    nlohmann::json hostile_ring = ring_json;
    hostile_ring["max_series"] = "wrong";
    NX_CHECK(!observe::from_json_strict(hostile_ring, ring_round));
    const observe::LiveRingConfig before = ring_round;
    observe::from_json(nlohmann::json::array(), ring_round);
    NX_CHECK(ring_round.max_series == before.max_series);

    observe::LivenessAssessment assessment{};
    assessment.subject = "app";
    assessment.state = observe::LivenessState::Alive;
    assessment.derived_reason = "fresh em and matching proc";
    assessment.em_state = "running";
    assessment.em_present = true;
    assessment.em_fresh = true;
    assessment.proc_present = true;
    assessment.pid = 1234;
    assessment.start_ticks = 99;
    assessment.phm_state = "supervised";
    assessment.phm_present = true;
    assessment.phm_fresh = true;
    assessment.phm_supervised = true;
    assessment.supervision = "Ok";
    assessment.health = "Ok";
    assessment.health_reported = true;
    assessment.claim_required = true;
    assessment.claim_verified = true;
    assessment.checkpoint_rejections_total = 2;
    assessment.has_checkpoint = true;
    assessment.checkpoints_accepted_total = 7;
    assessment.last_checkpoint_id = 3;
    assessment.last_checkpoint_mono_ns = 1000;
    assessment.last_checkpoint_age_ms = 50;
    assessment.application_phase = "Running";
    assessment.degradations = {observe::ObserveDegradation::ProbeUnavailable};
    nlohmann::json assessment_json;
    observe::to_json(assessment_json, assessment);
    observe::LivenessAssessment restored{};
    observe::from_json(assessment_json, restored);
    NX_CHECK(restored.subject == "app");
    NX_CHECK(restored.state == observe::LivenessState::Alive);
    NX_CHECK(restored.health_reported);
    NX_CHECK(restored.claim_verified);
    NX_CHECK(restored.checkpoint_rejections_total == 2);
    NX_CHECK(restored.phm_state == "supervised");
    NX_CHECK(restored.application_phase == "Running");
    NX_CHECK(observe::to_string(restored).find("heartbeat") == std::string::npos);
    NX_CHECK(restored.checkpoints_accepted_total == 7);
    NX_CHECK(restored.last_checkpoint_id == 3);
    NX_CHECK(restored.last_checkpoint_age_ms.has_value() && *restored.last_checkpoint_age_ms == 50);
    NX_CHECK(restored.degradations.size() == 1U);
    NX_CHECK(observe::to_string(restored) == restored.to_string());
    NX_CHECK(std::format("{}", restored) == restored.to_string());
    const observe::LivenessAssessment immutable = restored;
    observe::from_json(nlohmann::json::array(), restored);
    NX_CHECK(restored.subject == immutable.subject);
    observe::from_json(nlohmann::json{{"state", 5}}, restored);
    NX_CHECK(restored.subject == immutable.subject);

    observe::TimeSeries series{};
    series.t_mono_ns = {100, 200};
    series.t_utc_ns = {observe::kObserveUtcUnresolved, 500};
    series.values = {1.5, 2.5};
    series.min_values = std::vector<double>{1.0, 2.0};
    series.max_values = std::vector<double>{2.0, 3.0};
    series.stddev_values = std::vector<double>{0.5, 0.4};
    series.count_values = std::vector<std::uint64_t>{4, 5};
    observe::SeriesGap gap{};
    gap.reason = observe::GapReason::LiveRingOverflow;
    gap.start_mono_ns = 150;
    gap.end_mono_ns = 180;
    series.gaps.push_back(gap);
    NX_CHECK(series.aligned());
    nlohmann::json series_json;
    observe::to_json(series_json, series);
    NX_CHECK(series_json["t_utc_ns"][0].is_null());
    NX_CHECK(series_json["min_values"].size() == 2U);
    observe::TimeSeries restored_series{};
    observe::from_json(series_json, restored_series);
    NX_CHECK(restored_series.aligned());
    NX_CHECK(restored_series.values.size() == 2U);
    NX_CHECK(restored_series.t_utc_ns[0] == observe::kObserveUtcUnresolved);
    NX_CHECK(restored_series.gaps.size() == 1U);
    NX_CHECK(restored_series.gaps[0].reason == observe::GapReason::LiveRingOverflow);
    observe::from_json(nlohmann::json{{"t_mono_ns", nlohmann::json::array({1})},
                                      {"t_utc_ns", nlohmann::json::array({2})},
                                      {"values", nlohmann::json::array({3})},
                                      {"min_values", nlohmann::json::array({1, 2})}},
                       restored_series);
    NX_CHECK(restored_series.aligned());

    observe::ObserveEnvelope envelope{};
    envelope.generated_mono_ns = 123;
    envelope.time_base.resolved = true;
    envelope.time_base.utc_offset_ns = 10;
    envelope.time_base.status = "ready";
    envelope.time_base.sync_mode = "ptp_synced";
    envelope.time_base.generation = 9;
    envelope.payload = nlohmann::json{{"value", 42}};
    nlohmann::json envelope_json;
    observe::to_json(envelope_json, envelope);
    NX_CHECK(envelope_json["schema_version"] == "observe.v1");
    NX_CHECK(envelope_json["value"] == 42);
    observe::ObserveEnvelope restored_envelope{};
    observe::from_json(envelope_json, restored_envelope);
    NX_CHECK(restored_envelope.time_base.resolved);
    NX_CHECK(restored_envelope.payload["value"] == 42);
    NX_CHECK(observe::to_string(restored_envelope) == restored_envelope.to_string());
    NX_CHECK(std::format("{}", restored_envelope) == restored_envelope.to_string());

    observe::TimeBaseInfo unresolved{};
    nlohmann::json tb_json;
    observe::to_json(tb_json, unresolved);
    NX_CHECK(tb_json["utc_offset_ns"].is_null());
    observe::TimeBaseInfo tb_restored{};
    observe::from_json(tb_json, tb_restored);
    NX_CHECK(!tb_restored.resolved);

    observe::HostSnapshot host{};
    host.generated_mono_ns = 77;
    observe::HostSourceStatus source{};
    source.id = "cpu";
    source.path = "/proc/cpuinfo";
    source.available = true;
    source.error_class = "none";
    host.sources.push_back(source);
    observe::HostWarning warning{};
    warning.kind = observe::HostWarningKind::IrqRate;
    warning.subject = "interrupts";
    warning.detail = "rate high";
    warning.cpu = 1;
    warning.value = 60000;
    warning.threshold = 50000;
    warning.mono_ns = 77;
    host.warnings.push_back(warning);
    nlohmann::json host_json;
    observe::to_json(host_json, host);
    observe::HostSnapshot host_restored{};
    observe::from_json(host_json, host_restored);
    NX_CHECK(host_restored.sources.size() == 1U);
    NX_CHECK(host_restored.find_source("cpu") != nullptr);
    NX_CHECK(host_restored.warnings.size() == 1U);
    NX_CHECK(observe::to_string(host_restored) == host_restored.to_string());
    NX_CHECK(std::format("{}", host_restored) == host_restored.to_string());
    const observe::HostSnapshot host_before = host_restored;
    observe::from_json(nlohmann::json::array(), host_restored);
    NX_CHECK(host_restored.generated_mono_ns == host_before.generated_mono_ns);

    observe::ObserveLogRecord record{};
    record.seq = 5;
    record.shard = 1;
    record.slot = 2;
    record.mono_ns = 500;
    record.utc_ns = INT64_MIN;
    record.level = nexigen::core::LogLevel::Warning;
    record.file_line = 44;
    record.message = "hello";
    nlohmann::json record_json;
    observe::to_json(record_json, record);
    NX_CHECK(record_json["utc_ns"].is_null());
    observe::ObserveLogRecord record_restored{};
    NX_CHECK(observe::from_json_strict(record_json, record_restored));
    NX_CHECK(record_restored.message == "hello");
    NX_CHECK(!record_restored.utc_resolved());
    NX_CHECK(observe::to_string(record_restored) == record_restored.to_string());
    NX_CHECK(std::format("{}", record_restored) == record_restored.to_string());

    observe::ApiError api_error{404, "not_found", "missing"};
    nlohmann::json error_json;
    observe::to_json(error_json, api_error);
    observe::ApiError error_restored{};
    observe::from_json(error_json, error_restored);
    NX_CHECK(error_restored.status == 404 && error_restored.code == "not_found");
    NX_CHECK(observe::to_string(error_restored) == error_restored.to_string());
    NX_CHECK(std::format("{}", error_restored) == error_restored.to_string());
}

void test_cli_and_redaction() {
    // @scenario tools/nexigen-observe#CLI overrides config and defaults
    // @scenario tools/nexigen-observe#Non-loopback binding requires a token
    // @scenario tools/nexigen-observe#Omitted thread roles keep inherited placement
    // @scenario tools/nexigen-observe#Invalid configuration fails startup
    // @scenario tools/nexigen-observe#Defaults are bounded and local
    // @scenario tools/nexigen-observe#Token is redacted
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "nexigen-observe-model-test";
    std::error_code code;
    fs::remove_all(dir, code);
    fs::create_directories(dir, code);
    const fs::path config_path = dir / "config.json";
    {
        std::ofstream file(config_path);
        file << R"({
          "listen": "127.0.0.1:18080",
          "mode": "live",
          "sample_interval_ms": 2000,
          "logging": {"max_files": 3, "max_file_size_bytes": 2097152},
          "threads": {"collector": {"name": "c"}},
          "resources": {"allow_rt_priority": false}
        })";
    }
    const std::string token_file = (dir / "token").string();
    {
        std::ofstream file(token_file);
        file << "file-token-123\n";
    }
    const std::string args_storage[] = {"nexigen-observe",
                                        "--config",
                                        config_path.string(),
                                        "--listen",
                                        "127.0.0.1:18081",
                                        "--log-dir",
                                        (dir / "logs").string(),
                                        "--log-max-files",
                                        "5",
                                        "--auth-token-file",
                                        token_file};
    std::vector<char*> argv;
    for (const std::string& arg : args_storage) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    observe::ObserveConfig config{};
    std::string error;
    NX_CHECK(
        observe::parse_cli(static_cast<int>(argv.size()), argv.data(), config, error).has_value());
    NX_CHECK(config.listen_port == 18081);
    NX_CHECK(config.logging.max_files == 5U);
    NX_CHECK(config.logging.max_file_size_bytes == 2097152U);
    NX_CHECK(config.logging.directory == (dir / "logs").string());
    NX_CHECK(config.threads.collector.name() == "c");
    NX_CHECK(config.auth_token == "file-token-123");
    NX_CHECK(config.to_string().find("file-token-123") == std::string::npos);

    const std::string bad_config = (dir / "bad.json").string();
    {
        std::ofstream file(bad_config);
        file << R"({"unknown_key": 1})";
    }
    observe::ObserveConfig bad{};
    const std::string args_bad[] = {"nexigen-observe", "--config", bad_config};
    std::vector<char*> bad_argv;
    for (const std::string& arg : args_bad) {
        bad_argv.push_back(const_cast<char*>(arg.c_str()));
    }
    NX_CHECK(!observe::parse_cli(static_cast<int>(bad_argv.size()), bad_argv.data(), bad, error)
                  .has_value());
    NX_CHECK(!fs::exists(dir / "logs-never-created"));
    const nlohmann::json l3_config =
        nlohmann::json{{"listen", "127.0.0.1:18082"}, {"l3_endpoint", "redfish://host"}};
    observe::ObserveConfig l3_out{};
    NX_CHECK(!observe::from_json_strict(l3_config, l3_out));

    const std::string args_invalid[] = {"nexigen-observe", "--listen", "0.0.0.0:8090"};
    std::vector<char*> invalid_argv;
    for (const std::string& arg : args_invalid) {
        invalid_argv.push_back(const_cast<char*>(arg.c_str()));
    }
    observe::ObserveConfig invalid{};
    NX_CHECK(!observe::parse_cli(static_cast<int>(invalid_argv.size()), invalid_argv.data(),
                                 invalid, error)
                  .has_value());
    NX_CHECK(error.find("non-loopback") != std::string::npos);

    observe::ObserveConfig defaults{};
    NX_CHECK(defaults.listen_host == "127.0.0.1");
    NX_CHECK(defaults.listen_port == 8090U);
    NX_CHECK(defaults.sample_interval_ms == 1000U);
    NX_CHECK(defaults.live_window_minutes == 60U);
    NX_CHECK(defaults.max_series == 128U);
    NX_CHECK(defaults.logging.directory == "./logs/observe");
    NX_CHECK(defaults.logging.file_name == "observe.jsonl");
    NX_CHECK(defaults.logging.max_file_size_bytes == 64ULL * 1024ULL * 1024ULL);
    NX_CHECK(defaults.logging.max_files == 8U);
    NX_CHECK(defaults.logging.max_total_bytes == 512ULL * 1024ULL * 1024ULL);
    NX_CHECK(!defaults.threads.main.has_requests());
    NX_CHECK(!defaults.threads.collector.has_requests());
    NX_CHECK(!defaults.threads.http.has_requests());
    NX_CHECK(!defaults.threads.file_logger.has_requests());
    NX_CHECK(defaults.validate().has_value());
    fs::remove_all(dir, code);
}

void test_schema_example_bindings() {
    // @scenario quality/json-schema-contracts#Observe config schema matches strict parser
    // @scenario quality/json-schema-contracts#Config schemas reject unknown keys where parsers do
    const nlohmann::json minimal = load_schema_example("observe-config/valid/minimal.json");
    const nlohmann::json full = load_schema_example("observe-config/valid/full.json");
    NX_CHECK(!minimal.is_discarded() && !full.is_discarded());
    observe::ObserveConfig minimal_out{};
    observe::ObserveConfig full_out{};
    NX_CHECK(observe::from_json_strict(minimal, minimal_out));
    NX_CHECK(observe::from_json_strict(full, full_out));
    NX_CHECK(full_out.listen_host == "127.0.0.1");
    NX_CHECK(full_out.listen_port == 8090U);
    NX_CHECK(full_out.sample_interval_ms == 1000U);
    NX_CHECK(full_out.threads.collector.name() == "obs-col");
    NX_CHECK(full_out.threads.collector.priority() == 10);
    NX_CHECK(full_out.resources.allow_rt_priority);
    NX_CHECK(full_out.resources.cgroup.cpu_quota_us == 200000U);
    for (const char* name : {"unknown_key", "wrong_type", "out_of_range", "unknown_logging_key",
                             "bad_thread_priority", "logging_level_off"}) {
        const nlohmann::json bad =
            load_schema_example(std::string("observe-config/invalid/") + name + ".json");
        NX_CHECK(!bad.is_discarded());
        observe::ObserveConfig rejected{};
        NX_CHECK(!observe::from_json_strict(bad, rejected));
    }
}

void test_model_and_config_error_paths() {
    // --- types.cpp: diagnostics, UTF-8 bounding and hostile JSON -----------
    {
        observe::LivenessAssessment multi{};
        multi.degradations = {observe::ObserveDegradation::TimeBaseLost,
                              observe::ObserveDegradation::UtcUnresolved};
        NX_CHECK(observe::to_string(multi).find("TimeBaseLost,UtcUnresolved") != std::string::npos);

        std::string utf8_message(255, 'a');
        utf8_message += "\xC2\xA9";
        utf8_message += std::string(20, 'b');
        observe::ApiError long_error{400, "bad", utf8_message};
        observe::from_json(
            nlohmann::json{{"status", 400}, {"code", "bad"}, {"message", utf8_message}},
            long_error);
        NX_CHECK(long_error.message.size() == 255U);
        observe::ApiError ascii_long{400, "bad", std::string(300, 'c')};
        observe::from_json(
            nlohmann::json{{"status", 422}, {"code", "bad"}, {"message", std::string(300, 'c')}},
            ascii_long);
        NX_CHECK(ascii_long.message.size() == 256U);
        observe::ApiError api_error_fallback{500, "x", "keep"};
        observe::from_json(nlohmann::json::array(), api_error_fallback);
        observe::from_json(nlohmann::json{{"status", 99}, {"code", "x"}, {"message", "m"}},
                           api_error_fallback);
        observe::from_json(nlohmann::json{{"status", 400}, {"code", 7}, {"message", "m"}},
                           api_error_fallback);
        observe::from_json(nlohmann::json{{"status", 400}, {"code", "x"}}, api_error_fallback);
        NX_CHECK(api_error_fallback.status == 500 && api_error_fallback.message == "keep");

        observe::SeriesGap series_gap{};
        series_gap.reason = observe::GapReason::ClientResync;
        series_gap.start_mono_ns = 10;
        series_gap.end_mono_ns = 20;
        NX_CHECK(series_gap.to_string().find("start_mono_ns=10") != std::string::npos);
        observe::SeriesGap gap_fallback = series_gap;
        observe::from_json(nlohmann::json::array(), gap_fallback);
        observe::from_json(
            nlohmann::json{{"reason", "Bogus"}, {"start_mono_ns", 1}, {"end_mono_ns", 2}},
            gap_fallback);
        observe::from_json(
            nlohmann::json{{"reason", "ClientResync"}, {"start_mono_ns", "x"}, {"end_mono_ns", 2}},
            gap_fallback);
        NX_CHECK(gap_fallback.start_mono_ns == 10 && gap_fallback.end_mono_ns == 20);

        observe::TimeBaseInfo tb_fallback{};
        tb_fallback.status = "keep";
        observe::from_json(nlohmann::json::array(), tb_fallback);
        observe::from_json(nlohmann::json{{"resolved", false},
                                          {"status", "keep"},
                                          {"sync_mode", "none"},
                                          {"generation", "bad"}},
                           tb_fallback);
        NX_CHECK(tb_fallback.status == "keep");

        observe::ObserveLogRecord record{};
        record.seq = 1;
        record.shard = 2;
        record.slot = 3;
        record.mono_ns = 4;
        record.utc_ns = 123456;
        record.level = nexigen::core::LogLevel::Info;
        record.file_line = 5;
        record.message = "ok";
        nlohmann::json record_json;
        observe::to_json(record_json, record);
        observe::ObserveLogRecord parsed_record{};
        NX_CHECK(observe::from_json_strict(record_json, parsed_record));
        NX_CHECK(parsed_record.utc_resolved() && parsed_record.utc_ns == 123456);
        NX_CHECK(!observe::from_json_strict(nlohmann::json::object(), parsed_record));
        observe::ObserveLogRecord record_fallback = parsed_record;
        // Missing shard / utc / bad level / out-of-range line / bad shard / bad utc.
        auto bad_record = record_json;
        bad_record.erase("utc_ns");
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["utc_ns"] = "bad";
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["shard"] = 256;
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["shard"] = "bad";
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["level"] = "Bogus";
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["file_line"] = -1;
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["file_line"] = 0x80000000LL;
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["slot"] = 70000;
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        bad_record = record_json;
        bad_record["message"] = 42;
        NX_CHECK(!observe::from_json_strict(bad_record, record_fallback));
        NX_CHECK(record_fallback.message == "ok");

        observe::HostWarning warning_fallback{};
        warning_fallback.subject = "keep";
        observe::from_json(nlohmann::json::array(), warning_fallback);
        observe::from_json(
            nlohmann::json{
                {"kind", "IrqRate"}, {"subject", "x"}, {"detail", "d"}, {"value", "bad"}},
            warning_fallback);
        NX_CHECK(warning_fallback.subject == "keep");
        observe::HostSourceStatus source_fallback{};
        source_fallback.id = "keep";
        observe::from_json(nlohmann::json::array(), source_fallback);
        observe::from_json(nlohmann::json{{"id", "x"}, {"path", "/p"}, {"available", "bad"}},
                           source_fallback);
        NX_CHECK(source_fallback.id == "keep");

        observe::SourceSummary summary{};
        summary.id = "em";
        summary.state = "fresh";
        summary.fresh = true;
        summary.last_update_mono_ns = 11;
        summary.last_update_utc_ns = INT64_MIN;
        summary.age_ns = 2;
        summary.ttl_ns = 100;
        summary.degradation = "none";
        NX_CHECK(summary.to_string().find("id=em") != std::string::npos);
        NX_CHECK(std::format("{}", summary) == observe::to_string(summary));
        nlohmann::json summary_json;
        observe::to_json(summary_json, summary);
        NX_CHECK(summary_json["last_update_utc_ns"].is_null());
        summary.last_update_utc_ns = 777;
        observe::to_json(summary_json, summary);
        NX_CHECK(summary_json["last_update_utc_ns"] == 777);
        observe::SourceSummary summary_round{};
        observe::from_json(summary_json, summary_round);
        NX_CHECK(summary_round.id == "em" && summary_round.fresh);
        NX_CHECK(summary_round.last_update_utc_ns == 777);
        summary_json["last_update_utc_ns"] = nullptr;
        observe::from_json(summary_json, summary_round);
        NX_CHECK(summary_round.last_update_utc_ns == INT64_MIN);
        observe::SourceSummary summary_fallback = summary;
        observe::from_json(nlohmann::json::array(), summary_fallback);
        observe::from_json(nlohmann::json{{"id", "x"}}, summary_fallback);
        auto bad_summary = summary_json;
        bad_summary.erase("last_update_utc_ns");
        observe::from_json(bad_summary, summary_fallback);
        bad_summary = summary_json;
        bad_summary["last_update_utc_ns"] = "bad";
        observe::from_json(bad_summary, summary_fallback);
        NX_CHECK(summary_fallback.id == "em");

        // Liveness assessment: missing/null/bad checkpoint age and bad degradations.
        observe::LivenessAssessment assessment{};
        assessment.subject = "app";
        assessment.state = observe::LivenessState::Alive;
        assessment.derived_reason = "fresh";
        assessment.em_state = "running";
        assessment.phm_state = "ok";
        assessment.supervision = "Ok";
        assessment.health = "Ok";
        assessment.application_phase = "Running";
        assessment.last_checkpoint_age_ms = 5;
        nlohmann::json ajson;
        observe::to_json(ajson, assessment);
        observe::LivenessAssessment assessment_round{};
        observe::from_json(ajson, assessment_round);
        auto ajson_no_age = ajson;
        ajson_no_age.erase("last_checkpoint_age_ms");
        observe::from_json(ajson_no_age, assessment_round);
        auto ajson_null_age = ajson;
        ajson_null_age["last_checkpoint_age_ms"] = nullptr;
        observe::from_json(ajson_null_age, assessment_round);
        NX_CHECK(!assessment_round.last_checkpoint_age_ms.has_value());
        auto ajson_bad_age = ajson;
        ajson_bad_age["last_checkpoint_age_ms"] = "bad";
        observe::from_json(ajson_bad_age, assessment_round);
        auto ajson_bad_deg = ajson;
        ajson_bad_deg["degradations"] = nlohmann::json::array({"Bogus"});
        observe::from_json(ajson_bad_deg, assessment_round);
        auto ajson_deg_not_array = ajson;
        ajson_deg_not_array["degradations"] = 7;
        observe::from_json(ajson_deg_not_array, assessment_round);
        auto ajson_no_deg = ajson;
        ajson_no_deg.erase("degradations");
        observe::from_json(ajson_no_deg, assessment_round);
        NX_CHECK(assessment_round.subject == "app");

        // derive_liveness branches: terminal conflict and stale phm.
        observe::LivenessAssessment conflict{};
        conflict.em_present = true;
        conflict.em_fresh = true;
        conflict.em_terminal = true;
        conflict.proc_present = true;
        const auto derived_conflict = observe::derive_liveness(conflict, 1000);
        NX_CHECK(derived_conflict.state == observe::LivenessState::Conflict);
        observe::LivenessAssessment stale_phm{};
        stale_phm.em_present = false;
        stale_phm.em_fresh = false;
        stale_phm.proc_present = false;
        stale_phm.phm_present = true;
        stale_phm.phm_fresh = false;
        const auto derived_stale = observe::derive_liveness(stale_phm, 1000);
        NX_CHECK(derived_stale.state == observe::LivenessState::Stale);
        NX_CHECK(derived_stale.derived_reason == "stale phm snapshot");

        observe::LiveRingConfig bad_ring_cfg{};
        bad_ring_cfg.gaps_per_series = 0;
        NX_CHECK(!bad_ring_cfg.validate().has_value());
        observe::LiveRingConfig ring_out{};
        auto bad_ring_json = nlohmann::json{{"sample_interval_ms", 1000},
                                            {"window_minutes", 1},
                                            {"max_series", 1},
                                            {"event_slots", "bad"},
                                            {"gaps_per_series", 1}};
        NX_CHECK(!observe::from_json_strict(bad_ring_json, ring_out));
        bad_ring_json["event_slots"] = 0;
        NX_CHECK(!observe::from_json_strict(bad_ring_json, ring_out));
    }

    // --- config.cpp: nested validation, strict parsing, loader and CLI -----
    {
        observe::ObserveConfig valid{};
        NX_CHECK(valid.validate().has_value());
        observe::ObserveConfig bad_listen{};
        bad_listen.listen_host = "127.0.0.1";
        bad_listen.listen_port = 0;
        NX_CHECK(bad_listen.validation_error() == "invalid listen address");
        observe::ObserveConfig bad_tls{};
        bad_tls.tls_cert = "/tmp/cert";
        NX_CHECK(bad_tls.validation_error() == "tls cert and key must be configured together");
        observe::ObserveConfig bad_window{};
        bad_window.live_window_minutes = 0;
        NX_CHECK(bad_window.validation_error() == "live window out of range");
        observe::ObserveConfig bad_series{};
        bad_series.max_series = 2000;
        NX_CHECK(bad_series.validation_error() == "max series out of range");
        observe::ObserveConfig bad_logging{};
        bad_logging.logging.level = nexigen::core::LogLevel::Off;
        NX_CHECK(bad_logging.validation_error() == "invalid logging configuration");
        observe::ObserveConfig bad_threads{};
        bad_threads.threads.main.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(99));
        NX_CHECK(bad_threads.validation_error() == "invalid thread placement configuration");
        observe::ObserveConfig bad_resources{};
        bad_resources.resources.memory_limit_bytes = (1ULL << 41);
        NX_CHECK(bad_resources.validation_error() == "invalid resource limits configuration");
        observe::ObserveConfig bad_rt{};
        NX_CHECK(bad_rt.threads.main.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 5)
                     .has_value());
        bad_rt.resources.allow_rt_priority = false;
        NX_CHECK(bad_rt.validation_error() == "real-time thread policy requires allow_rt_priority");
        NX_CHECK(bad_rt.threads.requests_rt());

        observe::ObserveLoggingConfig bad_log_cfg{};
        bad_log_cfg.max_total_bytes = 1;
        NX_CHECK(!bad_log_cfg.validate().has_value());
        observe::ObserveLoggingConfig log_cfg{};
        NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), log_cfg));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"directory", 7}}, log_cfg));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"unknown", 1}}, log_cfg));

        observe::ObserveCgroupAuditConfig cgroup_bad{};
        cgroup_bad.expected_path = std::string(256, 'p');
        NX_CHECK(!cgroup_bad.validate().has_value());
        observe::ObserveCgroupAuditConfig cgroup_pair{};
        cgroup_pair.cpu_quota_us = 1;
        cgroup_pair.cpu_period_us = 0;
        NX_CHECK(!cgroup_pair.validate().has_value());
        observe::ObserveCgroupAuditConfig cgroup_out{};
        NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"unknown", 1}}, cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"expected_path", 7}}, cgroup_out));
        std::string path_with_nul("a\0b", 3);
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"expected_path", path_with_nul}},
                                            cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"cpu_quota_us", "bad"}}, cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"cpu_period_us", "bad"}}, cgroup_out));
        NX_CHECK(
            !observe::from_json_strict(nlohmann::json{{"memory_max_bytes", "bad"}}, cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"pids_max", "bad"}}, cgroup_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"cpu_quota_us", 1}}, cgroup_out));

        observe::ObserveThreadsConfig threads_out{};
        NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), threads_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"bogus", 1}}, threads_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"main", 7}}, threads_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"main", {{"bogus", 1}}}}, threads_out));

        observe::ObserveResourceLimitsConfig res_out{};
        NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), res_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"unknown", 1}}, res_out));
        NX_CHECK(
            !observe::from_json_strict(nlohmann::json{{"memory_limit_bytes", "bad"}}, res_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"max_open_files", "bad"}}, res_out));
        NX_CHECK(
            !observe::from_json_strict(nlohmann::json{{"max_open_files", 5000000000ULL}}, res_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"allow_rt_priority", "bad"}}, res_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"cgroup", 7}}, res_out));
        NX_CHECK(
            !observe::from_json_strict(nlohmann::json{{"cgroup", {{"pids_max", "bad"}}}}, res_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"memory_limit_bytes", (1ULL << 41)}},
                                            res_out));

        observe::ObserveConfig config_out{};
        NX_CHECK(!observe::from_json_strict(nlohmann::json::array(), config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"listen", 7}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"listen", "bad"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"snapshot_json", "bad"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"mode", 7}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"mode", "bogus"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"resources", 7}}, config_out));
        NX_CHECK(
            !observe::from_json_strict(nlohmann::json{{"resources", {{"cgroup", 7}}}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"run_dir", 7}}, config_out));
        // Loopback hostnames and bracketed IPv6 accept.
        NX_CHECK(
            observe::from_json_strict(nlohmann::json{{"listen", "localhost:8090"}}, config_out));
        NX_CHECK(observe::from_json_strict(nlohmann::json{{"listen", "[::1]:8090"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"listen", "[]:8090"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"listen", "[::1:8090"}}, config_out));
        NX_CHECK(!observe::from_json_strict(nlohmann::json{{"listen", ":8090"}}, config_out));

        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "nexigen-observe-model-errors";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        observe::ObserveConfig loaded{};
        std::string error;
        NX_CHECK(!observe::load_config_file("", loaded, error).has_value());
        NX_CHECK(error == "config path is empty");
        NX_CHECK(
            !observe::load_config_file((dir / "missing.json").string(), loaded, error).has_value());
        NX_CHECK(error == "cannot open config file");
        const fs::path huge = dir / "huge.json";
        {
            std::ofstream file(huge);
            file << std::string((1U << 20) + 1U, ' ');
        }
        NX_CHECK(!observe::load_config_file(huge.string(), loaded, error).has_value());
        NX_CHECK(error == "config file too large");
        const fs::path malformed = dir / "malformed.json";
        {
            std::ofstream file(malformed);
            file << "{";
        }
        NX_CHECK(!observe::load_config_file(malformed.string(), loaded, error).has_value());
        NX_CHECK(error == "config JSON is malformed");
        const fs::path array_file = dir / "array.json";
        {
            std::ofstream file(array_file);
            file << "[]";
        }
        NX_CHECK(!observe::load_config_file(array_file.string(), loaded, error).has_value());
        NX_CHECK(error == "config JSON is malformed");

        auto parse = [&](std::initializer_list<const char*> raw, observe::ObserveConfig& cfg) {
            std::vector<char*> argv;
            for (const char* arg : raw) {
                argv.push_back(const_cast<char*>(arg));
            }
            return observe::parse_cli(static_cast<int>(argv.size()), argv.data(), cfg, error);
        };
        observe::ObserveConfig cli{};
        NX_CHECK(!parse({"nexigen-observe", "--config"}, cli).has_value());
        NX_CHECK(error == "--config requires a path");
        NX_CHECK(!parse({"nexigen-observe", "--run-dir"}, cli).has_value());
        NX_CHECK(error.find("requires a value") != std::string::npos);
        NX_CHECK(!parse({"nexigen-observe", "--log-level"}, cli).has_value());
        NX_CHECK(error.find("requires a value") != std::string::npos);
        for (const char* level : {"verbose", "debug", "info", "warning", "error", "fatal"}) {
            observe::ObserveConfig lvl{};
            NX_CHECK(parse({"nexigen-observe", "--log-level", level}, lvl).has_value());
            NX_CHECK(nexigen::core::to_string(lvl.logging.level) == level);
        }
        NX_CHECK(!parse({"nexigen-observe", "--log-level", "loud"}, cli).has_value());
        NX_CHECK(error == "invalid --log-level value");
        NX_CHECK(!parse({"nexigen-observe", "--max-series", "12x"}, cli).has_value());
        NX_CHECK(error.find("invalid numeric value") != std::string::npos);
        NX_CHECK(!parse({"nexigen-observe", "--max-series", ""}, cli).has_value());
        NX_CHECK(
            !parse({"nexigen-observe", "--max-series", "18446744073709551616"}, cli).has_value());
        NX_CHECK(!parse({"nexigen-observe", "--listen", "bad"}, cli).has_value());
        NX_CHECK(error == "invalid --listen value");
        NX_CHECK(!parse({"nexigen-observe", "--listen", "127.0.0.1:0"}, cli).has_value());
        NX_CHECK(!parse({"nexigen-observe", "--nope"}, cli).has_value());
        NX_CHECK(error.find("unknown option") != std::string::npos);
        observe::ObserveConfig numeric{};
        NX_CHECK(parse({"nexigen-observe", "--sample-interval-ms", "1200", "--live-window-minutes",
                        "30", "--max-series", "64", "--log-max-file-size-bytes", "2097152",
                        "--log-max-files", "4", "--log-max-total-bytes", "4194304"},
                       numeric)
                     .has_value());
        NX_CHECK(numeric.sample_interval_ms == 1200U);
        NX_CHECK(numeric.live_window_minutes == 30U);
        NX_CHECK(numeric.max_series == 64U);
        NX_CHECK(numeric.logging.max_files == 4U);
        NX_CHECK(numeric.logging.max_total_bytes == 4194304U);
        observe::ObserveConfig snapshot_mode{};
        NX_CHECK(parse({"nexigen-observe", "--snapshot-json"}, snapshot_mode).has_value());
        NX_CHECK(snapshot_mode.mode == observe::ObserveRunMode::Snapshot);
        observe::ObserveConfig offline_mode{};
        NX_CHECK(
            parse({"nexigen-observe", "--offline", "--snapshot-json"}, offline_mode).has_value());
        NX_CHECK(offline_mode.mode == observe::ObserveRunMode::Offline);

        const fs::path token_file = dir / "token";
        {
            std::ofstream file(token_file);
            file << "tok \t\r\n";
        }
        observe::ObserveConfig token_cfg{};
        NX_CHECK(parse({"nexigen-observe", "--auth-token-file", token_file.c_str()}, token_cfg)
                     .has_value());
        NX_CHECK(token_cfg.auth_token == "tok");
        observe::ObserveConfig missing_token_cfg{};
        NX_CHECK(!parse({"nexigen-observe", "--auth-token-file", (dir / "nope-token").c_str()},
                        missing_token_cfg)
                      .has_value());
        NX_CHECK(error == "cannot read auth token file");
        const fs::path empty_token_file = dir / "empty-token";
        {
            std::ofstream file(empty_token_file);
            file << "\n";
        }
        observe::ObserveConfig empty_token_cfg{};
        NX_CHECK(!parse({"nexigen-observe", "--auth-token-file", empty_token_file.c_str()},
                        empty_token_cfg)
                      .has_value());
        const fs::path large_token_file = dir / "large-token";
        {
            std::ofstream file(large_token_file);
            file << std::string(5000, 't');
        }
        NX_CHECK(!parse({"nexigen-observe", "--auth-token-file", large_token_file.c_str()},
                        empty_token_cfg)
                      .has_value());
        NX_CHECK(error == "auth token file is empty or too large");
        ::unsetenv("NEXIGEN_OBSERVE_TOKEN");
        observe::ObserveConfig no_env{};
        NX_CHECK(parse({"nexigen-observe"}, no_env).has_value());
        NX_CHECK(no_env.auth_token.empty());
        ::setenv("NEXIGEN_OBSERVE_TOKEN", "env-token", 1);
        observe::ObserveConfig env_cfg{};
        NX_CHECK(parse({"nexigen-observe"}, env_cfg).has_value());
        NX_CHECK(env_cfg.auth_token == "env-token");
        const std::string huge_env(5000, 'e');
        ::setenv("NEXIGEN_OBSERVE_TOKEN", huge_env.c_str(), 1);
        observe::ObserveConfig huge_env_cfg{};
        NX_CHECK(!parse({"nexigen-observe"}, huge_env_cfg).has_value());
        NX_CHECK(error == "NEXIGEN_OBSERVE_TOKEN is too large");
        ::unsetenv("NEXIGEN_OBSERVE_TOKEN");
        fs::remove_all(dir, ec);
    }

    // --- time_series.cpp: malformed and misaligned series ---------------
    {
        observe::TimeSeries fallback{};
        fallback.values = {1.0};
        fallback.t_mono_ns = {1};
        fallback.t_utc_ns = {2};
        observe::from_json(nlohmann::json{{"values", "bad"},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})}},
                           fallback);
        NX_CHECK(fallback.values.size() == 1U);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({"x"})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({"x"})}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})},
                                          {"count_values", nlohmann::json::array({"x"})}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})},
                                          {"gaps", 7}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})},
                                          {"min_values", 7}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})},
                                          {"stddev_values", nlohmann::json::array({1, 2})}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0, 2.0})},
                                          {"t_mono_ns", nlohmann::json::array({1, 2})},
                                          {"t_utc_ns", nlohmann::json::array({2, 3})},
                                          {"max_values", nlohmann::json::array({1.0})}},
                           fallback);
        observe::from_json(nlohmann::json{{"values", nlohmann::json::array({1.0})},
                                          {"t_mono_ns", nlohmann::json::array({1})},
                                          {"t_utc_ns", nlohmann::json::array({2})},
                                          {"count_values", nlohmann::json::array({1, 2})}},
                           fallback);
        NX_CHECK(fallback.values.size() == 1U);

        observe::TimeSeries ts{};
        ts.values = {1.0};
        ts.t_mono_ns = {1};
        ts.t_utc_ns = {2};
        NX_CHECK(ts.to_string().find("stats=false") != std::string::npos);
        ts.min_values = std::vector<double>{1.0};
        NX_CHECK(ts.to_string().find("stats=true") != std::string::npos);

        observe::ObserveEnvelope envelope{};
        envelope.payload = 42;
        nlohmann::json env_json;
        observe::to_json(env_json, envelope);
        NX_CHECK(env_json.is_object());
        envelope.payload = nlohmann::json{{"k", 1}};
        observe::ObserveEnvelope env_fallback{};
        observe::from_json(nlohmann::json::array(), env_fallback);
        observe::from_json(nlohmann::json{{"schema_version", "observe.v1"}}, env_fallback);
        observe::from_json(nlohmann::json{{"schema_version", "observe.v1"},
                                          {"time_base", nlohmann::json::object()},
                                          {"generated_mono_ns", "bad"}},
                           env_fallback);
        NX_CHECK(env_fallback.payload.empty());

        observe::HostSnapshot host_fallback{};
        observe::from_json(nlohmann::json{{"sources", nlohmann::json::array()}}, host_fallback);
        observe::from_json(nlohmann::json{{"sources", 7}, {"warnings", nlohmann::json::array()}},
                           host_fallback);
        auto host_json = nlohmann::json{{"generated_mono_ns", 1},
                                        {"sources", nlohmann::json::array()},
                                        {"warnings", nlohmann::json::array()},
                                        {"cpu", nlohmann::json::object()},
                                        {"interrupts", nlohmann::json::object()},
                                        {"sensors", nlohmann::json::object()},
                                        {"inventory", nlohmann::json::object()}};
        observe::HostSnapshot host_ok{};
        observe::from_json(host_json, host_ok);
        host_json.erase("cpu");
        observe::from_json(host_json, host_fallback);
        host_json["cpu"] = 7;
        observe::from_json(host_json, host_fallback);
        NX_CHECK(host_fallback.generated_mono_ns == 0U);
    }
}

} // namespace

int main() {
    test_enum_roundtrips();
    test_struct_conversions();
    test_cli_and_redaction();
    test_schema_example_bindings();
    test_model_and_config_error_paths();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_model_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_model_tests: %d checks passed\n", g_checks);
    return 0;
}
