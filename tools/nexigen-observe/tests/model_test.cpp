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

} // namespace

int main() {
    test_enum_roundtrips();
    test_struct_conversions();
    test_cli_and_redaction();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_model_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_model_tests: %d checks passed\n", g_checks);
    return 0;
}
