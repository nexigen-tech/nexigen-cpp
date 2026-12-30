// Unit tests for SM observability additions (change
// platform-daemon-observability; spec sm/manifest + sm/telemetry).
#include <atomic>
#include "../support/com_config_drafts.hpp"
#include "../support/com_raw_test_support.hpp"
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <format>
#include <fstream>
#include <string>
#include <thread>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/sm/sm_metrics.hpp>
#include <nexigen/sm/transition_audit.hpp>
#include <nexigen/sm/transition_record.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/sm/state_publication.hpp>
#include <nexigen/sm/recovery_handler.hpp>
#include <nexigen/sm/state_manager.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>

#include "../../tools/detail/daemon_placement.hpp"
#include "../../tools/nexigen-sm/sm_telemetry.hpp"

namespace sm = nexigen::sm;
namespace core = nexigen::core;
namespace com = nexigen::com;
namespace recorder = nexigen::recorder;
namespace logging = nexigen::logging;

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

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

sm::TransitionRecord make_record() {
    sm::TransitionRecord record;
    record.timestamp_ns = 1234;
    std::snprintf(record.function_group, sizeof(record.function_group), "%s", "motion_control");
    std::snprintf(record.old_state, sizeof(record.old_state), "%s", "Active");
    std::snprintf(record.new_state, sizeof(record.new_state), "%s", "SafeState");
    std::snprintf(record.requester_id, sizeof(record.requester_id), "%s", "phm");
    record.result = nexigen::contracts::TransitionResult::RejectedByPriority;
    return record;
}

void test_manifest_spool() {
    sm::SmManifest manifest;
    NX_CHECK(manifest.telemetry_spool_path.empty());
    NX_CHECK(manifest.telemetry_spool_max_bytes == 16ULL * 1024ULL * 1024ULL);
    NX_CHECK(sm::validate(manifest).has_value());

    manifest.telemetry_spool_path = "/tmp/opencode/sm-spool";
    manifest.telemetry_spool_max_bytes = 4096;
    nlohmann::json encoded;
    sm::to_json(encoded, manifest);
    NX_CHECK(encoded["telemetry_spool_path"] == "/tmp/opencode/sm-spool");
    NX_CHECK(encoded["telemetry_spool_max_bytes"] == 4096U);
    sm::SmManifest decoded;
    sm::from_json(encoded, decoded);
    NX_CHECK(decoded.telemetry_spool_path == manifest.telemetry_spool_path);
    NX_CHECK(decoded.telemetry_spool_max_bytes == manifest.telemetry_spool_max_bytes);

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("/tmp/opencode/sm-spool") != std::string::npos);
    NX_CHECK(text.find("4096") != std::string::npos);
    NX_CHECK(text.find("telemetry_spool_path") != std::string::npos);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile JSON leaves the whole destination unchanged.
    sm::from_json(nlohmann::json{{"telemetry_spool_path", 7}}, manifest);
    NX_CHECK(manifest.telemetry_spool_path == "/tmp/opencode/sm-spool");
    sm::from_json(nlohmann::json{{"telemetry_spool_max_bytes", "bad"}}, manifest);
    NX_CHECK(manifest.telemetry_spool_max_bytes == 4096U);
    sm::from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.telemetry_spool_path == "/tmp/opencode/sm-spool");

    sm::SmManifest zero = manifest;
    zero.telemetry_spool_max_bytes = 0;
    const auto zero_status = sm::validate(zero);
    NX_CHECK(!zero_status.has_value());
    if (!zero_status.has_value()) {
        NX_CHECK(zero_status.error() == nexigen::core::ErrorCode::InvalidArgument);
    }
    sm::SmManifest negative = manifest;
    sm::from_json(nlohmann::json{{"telemetry_spool_max_bytes", -1}}, negative);
    NX_CHECK(negative.telemetry_spool_max_bytes == 0U);
    const auto negative_status = sm::validate(negative);
    NX_CHECK(!negative_status.has_value());
    if (!negative_status.has_value()) {
        NX_CHECK(negative_status.error() == nexigen::core::ErrorCode::InvalidArgument);
    }
}

void test_manifest_placement_fields() {
    // @scenario sm/manifest#Defaults apply when omitted
    sm::SmManifest defaults{};
    NX_CHECK(defaults.main_thread.name() == "sm-arbitration");
    NX_CHECK(defaults.main_thread.policy() == nexigen::runtime::SchedulingPolicy::FIFO);
    NX_CHECK(defaults.main_thread.priority() == 85);
    NX_CHECK(defaults.main_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::BestEffort);
    NX_CHECK(defaults.lock_memory);

    // @scenario sm/manifest#Main-thread and lock fields round-trip and render
    sm::SmManifest manifest = defaults;
    nexigen::runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(64).has_value());
    NX_CHECK(cpus.add(70).has_value());
    manifest.main_thread.set_cpus(cpus);
    NX_CHECK(
        manifest.main_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 40).has_value());
    manifest.main_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    manifest.lock_memory = false;
    nlohmann::json encoded;
    sm::to_json(encoded, manifest);
    sm::SmManifest decoded{};
    sm::from_json(encoded, decoded);
    NX_CHECK(decoded.main_thread == manifest.main_thread);
    NX_CHECK(decoded.lock_memory == manifest.lock_memory);
    NX_CHECK(decoded.main_thread.cpus().contains(64U));
    NX_CHECK(decoded.main_thread.cpus().contains(70U));
    const std::string text = manifest.to_string();
    NX_CHECK(text.find("main_thread") != std::string::npos);
    NX_CHECK(text.find("lock_memory") != std::string::npos);
    NX_CHECK(std::format("{}", manifest) == text);

    // @scenario sm/manifest#Hostile manifest JSON is ignored
    sm::SmManifest hostile = decoded;
    sm::from_json(nlohmann::json{{"main_thread", 5},
                                 {"bg_thread", nlohmann::json{{"cpus", "bad"}}},
                                 {"audit_thread", nlohmann::json{{"policy", "fifo"}}},
                                 {"lock_memory", "yes"}},
                  hostile);
    NX_CHECK(hostile.main_thread == decoded.main_thread);
    NX_CHECK(hostile.bg_thread == decoded.bg_thread);
    NX_CHECK(hostile.audit_thread == decoded.audit_thread);
    NX_CHECK(hostile.lock_memory == decoded.lock_memory);

    sm::SmManifest invalid = defaults;
    invalid.main_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    NX_CHECK(!sm::validate(invalid).has_value());
    sm::SmManifest invalid_bg = defaults;
    invalid_bg.bg_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    NX_CHECK(!sm::validate(invalid_bg).has_value());
    sm::SmManifest invalid_audit = defaults;
    invalid_audit.audit_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    NX_CHECK(!sm::validate(invalid_audit).has_value());
}

void test_resolved_background_fallback() {
    const char* saved = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous = saved != nullptr ? saved : std::string{};
    const bool had_env = saved != nullptr;
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[5]", 1);
    sm::SmManifest manifest{};
    NX_CHECK(manifest.bg_thread.set_name("sm-bg-only").has_value());
    nexigen::runtime::CpuSet main_cpus{};
    NX_CHECK(main_cpus.add(1).has_value());
    manifest.main_thread.set_cpus(main_cpus);
    nexigen::runtime::CpuSet resolved{};
    bool invalid = false;
    const nexigen::runtime::ThreadSpec resolved_bg =
        nexigen::tools::daemon_placement::resolve_background_spec(
            manifest.bg_thread, manifest.main_thread, resolved, invalid);
    NX_CHECK(!invalid);
    NX_CHECK(resolved.contains(5U));
    NX_CHECK(resolved_bg.cpus().contains(5U));
    // @scenario sm/manifest#Empty audit spec inherits the background fallback
    const nexigen::runtime::ThreadSpec effective =
        nexigen::runtime::effective_thread_spec(manifest.audit_thread, resolved_bg);
    NX_CHECK(effective.cpus().contains(5U));
    nexigen::runtime::CpuSet audit_cpus{};
    NX_CHECK(audit_cpus.add(6).has_value());
    manifest.audit_thread.set_cpus(audit_cpus);
    // @scenario sm/manifest#Audit spec overrides the background fallback
    const nexigen::runtime::ThreadSpec overridden =
        nexigen::runtime::effective_thread_spec(manifest.audit_thread, resolved_bg);
    NX_CHECK(overridden.cpus().contains(6U));
    NX_CHECK(!overridden.cpus().contains(5U));
    if (had_env) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }
}

void test_transition_mirror() {
    sm::TransitionRecord record = make_record();
    const std::string line = sm::format_transition_mirror(record);
    NX_CHECK(line.rfind("event=transition ", 0) == 0);
    NX_CHECK(line.find("group=motion_control") != std::string::npos);
    NX_CHECK(line.find("from=Active") != std::string::npos);
    NX_CHECK(line.find("to=SafeState") != std::string::npos);
    NX_CHECK(line.find("requester=phm") != std::string::npos);
    NX_CHECK(line.find("result=RejectedByPriority") != std::string::npos);
    NX_CHECK(line.size() <= sm::k_transition_mirror_payload_limit);

    std::snprintf(record.function_group, sizeof(record.function_group), "%s",
                  "0123456789012345678901234567890");
    std::snprintf(record.old_state, sizeof(record.old_state), "%s",
                  "0123456789012345678901234567890");
    std::snprintf(record.new_state, sizeof(record.new_state), "%s",
                  "0123456789012345678901234567890");
    std::snprintf(record.requester_id, sizeof(record.requester_id), "%s",
                  "0123456789012345678901234567890");
    NX_CHECK(sm::format_transition_mirror(record).size() <= sm::k_transition_mirror_payload_limit);
}

struct MirrorCapture {
    std::mutex mutex;
    std::atomic<int> calls{0};
    sm::TransitionRecord last{};
};

void capture_mirror(void* context, const sm::TransitionRecord& record) noexcept {
    auto* capture = static_cast<MirrorCapture*>(context);
    {
        const std::lock_guard<std::mutex> lock(capture->mutex);
        capture->last = record;
    }
    capture->calls.fetch_add(1, std::memory_order_release);
}

void test_audit_mirror_and_failures() {
    const std::string path = "/tmp/opencode/sm_observability_audit_" +
                             std::to_string(static_cast<long>(::getpid())) + ".log";
    std::remove(path.c_str());
    MirrorCapture capture;
    {
        sm::TransitionAudit audit(path, {}, &capture_mirror, &capture);
        NX_CHECK(!audit.open_failed());
        audit.record(make_record());
        for (int i = 0; i < 400 && audit.recorded() < 1U; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        NX_CHECK(audit.recorded() == 1U);
        NX_CHECK(capture.calls.load(std::memory_order_acquire) == 1);
        {
            const std::lock_guard<std::mutex> lock(capture.mutex);
            NX_CHECK(capture.last.timestamp_ns == 1234U);
        }
        NX_CHECK(audit.write_failures() == 0U);
    }
    std::remove(path.c_str());

    const std::string bad_path = "/tmp/opencode/no-such-dir-sm-obs/audit.log";
    MirrorCapture failed_capture;
    {
        sm::TransitionAudit audit(bad_path, {}, &capture_mirror, &failed_capture);
        NX_CHECK(audit.open_failed());
        audit.record(make_record());
        for (int i = 0; i < 400 && audit.recorded() < 1U; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        NX_CHECK(audit.recorded() == 1U);
        NX_CHECK(audit.write_failures() == 1U);
        NX_CHECK(failed_capture.calls.load(std::memory_order_acquire) == 1);
    }
}

void test_metrics_fields() {
    sm::SmMetrics metrics;
    metrics.transition_requests_total.fetch_add(3, std::memory_order_relaxed);
    metrics.transition_failures_total.fetch_add(1, std::memory_order_relaxed);
    const std::string text = metrics.to_string();
    NX_CHECK(text.find("transition_requests_total=3") != std::string::npos);
    NX_CHECK(text.find("transition_failures_total=1") != std::string::npos);
    NX_CHECK(std::format("{}", metrics) == text);
}

void write_sm_file(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

void test_telemetry_runtime() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/sm-telemetry-test-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/profile", error);
    const std::string run_id = "smtest" + suffix;
    const std::string log_service = "Nexigen/" + run_id + "/SmTelLog" + suffix;
    const std::string metric_service = "Nexigen/" + run_id + "/SmTelMetric" + suffix;
    write_sm_file(root + "/profile/logging.json",
                  R"({"sinks":{"com":{"service_name":")" + log_service + R"("}}})");
    write_sm_file(root + "/profile/metrics.json",
                  R"({"sinks":{"com":{"service_name":")" + metric_service + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);

    sm::SmManifest manifest{};
    manifest.telemetry_spool_path = root + "/spool.db";
    manifest.telemetry_spool_max_bytes = 64U * 1024U;
    manifest.metrics_flush_interval_ms = 100U;
    const core::AppId app_id = core::AppId::from_literal("SM01");

    auto telemetry = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
    std::string error_text;
    NX_CHECK(telemetry->initialize(manifest, app_id, root + "/profile", {}, error_text));
    telemetry->log_event(core::LogLevel::Info, "event=sm_test log=one");
    sm::TransitionRecord record = make_record();
    telemetry->log_transition(record);
    sm::SmMetrics metrics;
    metrics.last_transition_duration_us.store(125U, std::memory_order_relaxed);
    metrics.arbitration_latency_us.store(40U, std::memory_order_relaxed);
    metrics.rejected_requests_total.store(2U, std::memory_order_relaxed);
    metrics.emergency_transitions_total.store(1U, std::memory_order_relaxed);
    metrics.transition_timeouts_total.store(1U, std::memory_order_relaxed);
    metrics.transition_requests_total.store(3U, std::memory_order_relaxed);
    metrics.transition_failures_total.store(1U, std::memory_order_relaxed);
    sm::TransitionAudit audit(root + "/audit.log");
    audit.record(record);
    const auto now = std::chrono::steady_clock::now();
    telemetry->tick(now, metrics, audit);
    telemetry->tick(now + std::chrono::milliseconds(250), metrics, audit);

    // Publish a recorder status heartbeat and tick again.
    const auto status_name =
        com::ServiceName::create((std::string("Nexigen/") + run_id + "/RecorderStatus").c_str());
    NX_CHECK(status_name.has_value());
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (node.has_value() && status_name.has_value()) {
        com::PublishSubscribeOptions options{};
        options.max_subscribers = 16U;
        options.history_size = 1U;
        auto publisher =
            com::Publisher<recorder::RecorderStatus>::create(*node, *status_name, options);
        if (publisher.has_value()) {
            recorder::RecorderStatus status{};
            status.version = recorder::kRecorderStatusVersion;
            status.state = recorder::RecorderState::Recording;
            status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
            static_cast<void>(publisher->send_copy(status));
        }
        telemetry->tick(now + std::chrono::milliseconds(300), metrics, audit);
    }
    telemetry->flush();
    telemetry->shutdown();
    telemetry->shutdown();

    // A spool open failure and bad settings stay non-fatal.
    const std::string degraded_run = "smdegraded" + suffix;
    ::setenv("NEXIGEN_RUN_ID", degraded_run.c_str(), 1);
    write_sm_file(root + "/profile/logging.json", "{bad json");
    write_sm_file(root + "/profile/metrics.json", "{bad json");
    sm::SmManifest degraded_manifest{};
    degraded_manifest.telemetry_spool_path = root + "/missing/spool.db";
    auto degraded = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
    NX_CHECK(degraded->initialize(degraded_manifest, app_id, root + "/profile", {}, error_text));
    degraded->log_event(core::LogLevel::Warning, "event=degraded");
    sm::TransitionAudit bad_audit(root + "/missing/audit.log");
    bad_audit.record(record);
    degraded->tick(now, metrics, bad_audit);
    degraded->log_transition(record);
    degraded->flush();
    degraded->shutdown();

    // Bad logging capacity fails initialization before the logger starts.
    const std::string bad_profile = root + "/bad-profile";
    std::filesystem::create_directories(bad_profile, error);
    write_sm_file(bad_profile + "/logging.json", R"({"spsc_ring_buffer_capacity":256})");
    auto bad = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
    NX_CHECK(!bad->initialize(manifest, app_id, bad_profile, {}, error_text));
    NX_CHECK(error_text == "logging_capacity");

    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_telemetry_edge_paths() {
    const char* saved_instance = std::getenv("NEXIGEN_INSTANCE_DIR");
    const std::string instance_previous = saved_instance != nullptr ? saved_instance : "";
    ::unsetenv("NEXIGEN_INSTANCE_DIR");
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_spool_path("") ==
             "/tmp/nexigen-sm-telemetry-spool");
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_audit_log_path("") ==
             "/tmp/nexigen-sm-audit.log");
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_audit_log_path("/explicit.log") ==
             "/explicit.log");
    ::setenv("NEXIGEN_INSTANCE_DIR", "/tmp/sm-instance/", 1);
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_spool_path("") ==
             "/tmp/sm-instance//telemetry-spool");
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_audit_log_path("") ==
             "/tmp/sm-instance//sm-audit.log");
    if (instance_previous.empty()) {
        ::unsetenv("NEXIGEN_INSTANCE_DIR");
    } else {
        ::setenv("NEXIGEN_INSTANCE_DIR", instance_previous.c_str(), 1);
    }
    std::string error_text;
    NX_CHECK(nexigen::sm_telemetry_detail::resolve_app_id("", error_text) ==
             core::AppId::from_literal("SM01"));
    error_text.clear();
    const core::AppId bad_id = nexigen::sm_telemetry_detail::resolve_app_id("bad id", error_text);
    NX_CHECK(bad_id.empty());
    NX_CHECK(!error_text.empty());
    error_text.clear();
    NX_CHECK(!nexigen::sm_telemetry_detail::resolve_app_id("SM02", error_text).empty());

    sm::TransitionRecord record = make_record();
    auto idle = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
    idle->log_transition(record);

    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/sm-edge-test-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const core::AppId app_id = core::AppId::from_literal("SM01");

    // One gauge capacity rejects a metric registration after transport setup.
    const std::string gauge_profile = root + "/gauge-profile";
    std::filesystem::create_directories(gauge_profile, error);
    const std::string gauge_run = "smgauge" + suffix;
    write_sm_file(gauge_profile + "/logging.json", R"({"sinks":{"com":{"service_name":"Nexigen/)" +
                                                       gauge_run + R"(/SmGaugeLog)" + suffix +
                                                       R"("}}})");
    write_sm_file(gauge_profile + "/metrics.json", R"({"max_gauges":1})");
    {
        const std::string& run_id = gauge_run;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        sm::SmManifest manifest{};
        manifest.telemetry_spool_path = root + "/gauge-spool.db";
        auto gauge = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        NX_CHECK(!gauge->initialize(manifest, app_id, gauge_profile, {}, error_text));
        NX_CHECK(error_text.find("sm.arbitration_latency_us") != std::string::npos);
    }

    // An incompatible existing log service fails logger initialization.
    const std::string log_profile = root + "/log-profile";
    std::filesystem::create_directories(log_profile, error);
    const std::string bad_run = "smbadlog" + suffix;
    const std::string bad_log_service = "Nexigen/" + bad_run + "/SmBadLog" + suffix;
    const std::string bad_metric_service = "Nexigen/" + bad_run + "/SmBadMetric" + suffix;
    ::setenv("NEXIGEN_RUN_ID", bad_run.c_str(), 1);
    write_sm_file(log_profile + "/logging.json",
                  R"({"sinks":{"com":{"service_name":")" + bad_log_service + R"("}}})");
    write_sm_file(log_profile + "/metrics.json",
                  R"({"sinks":{"com":{"service_name":")" + bad_metric_service + R"("}}})");
    auto bad_node = com::Node::create();
    NX_CHECK(bad_node.has_value());
    if (bad_node.has_value()) {
        const auto bad_name = com::ServiceName::create(bad_log_service.c_str());
        NX_CHECK(bad_name.has_value());
        auto shape_options = logging::log_service_options();
        shape_options.max_subscribers = 1U;
        auto bad_publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
            *bad_node, *bad_name, shape_options);
        NX_CHECK(bad_publisher.has_value());
        sm::SmManifest manifest{};
        manifest.telemetry_spool_path = root + "/log-spool.db";
        auto logger = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        NX_CHECK(!logger->initialize(manifest, app_id, log_profile, {}, error_text));
        NX_CHECK(error_text.find("logging initialization failed") != std::string::npos);
    }

    // An oversized inherited run id fails startup before transport is opened.
    const std::string run_profile = root + "/run-profile";
    std::filesystem::create_directories(run_profile, error);
    write_sm_file(run_profile + "/logging.json", R"({"sinks":{"com":{}}})");
    write_sm_file(run_profile + "/metrics.json", R"({"sinks":{"com":{}}})");
    {
        const std::string huge_run(600U, 'R');
        ::setenv("NEXIGEN_RUN_ID", huge_run.c_str(), 1);
        sm::SmManifest manifest{};
        manifest.telemetry_spool_path = root + "/run-spool.db";
        auto runtime = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        NX_CHECK(!runtime->initialize(manifest, app_id, run_profile, {}, error_text));
        NX_CHECK(error_text == "invalid NEXIGEN_RUN_ID");
        ::unsetenv("NEXIGEN_RUN_ID");
    }

    // Prepopulated overflowed spool logs drop and replay completion; status
    // publication also covers heartbeat state branches.
    const std::string status_profile = root + "/status-profile";
    std::filesystem::create_directories(status_profile, error);
    const std::string status_run = "smstatus" + suffix;
    const std::string status_log = "Nexigen/" + status_run + "/SmStatusLog" + suffix;
    const std::string status_metric = "Nexigen/" + status_run + "/SmStatusMetric" + suffix;
    write_sm_file(status_profile + "/logging.json",
                  R"({"sinks":{"com":{"service_name":")" + status_log + R"("}}})");
    write_sm_file(status_profile + "/metrics.json",
                  R"({"sinks":{"com":{"service_name":")" + status_metric + R"("}}})");
    const std::string spool_path = root + "/status-spool.db";
    {
        com::TelemetrySpool prep;
        com::SpoolDraft cfg{};
        cfg.path = spool_path;
        cfg.max_bytes = 512;
        const auto validated = com::make_validated_telemetry_spool_config(cfg);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            NX_CHECK(prep.open(*validated).has_value());
        }
        std::array<std::byte, 32> payload{};
        for (int i = 0; i < 10; ++i) {
            com::TransportHeader header{};
            header.sequence = static_cast<std::uint64_t>(i + 1);
            NX_CHECK(
                prep.append_record(com::TelemetryStreamKind::Log, header, payload).has_value());
        }
        prep.close();
    }
    ::setenv("NEXIGEN_RUN_ID", status_run.c_str(), 1);
    {
        sm::SmManifest manifest{};
        manifest.telemetry_spool_path = spool_path;
        manifest.telemetry_spool_max_bytes = 512;
        manifest.metrics_flush_interval_ms = 100;
        auto runtime = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        NX_CHECK(runtime->initialize(manifest, app_id, status_profile, {}, error_text));
        auto status_node = com::Node::create();
        NX_CHECK(status_node.has_value());
        const auto status_name = com::ServiceName::create(
            (std::string("Nexigen/") + status_run + "/RecorderStatus").c_str());
        NX_CHECK(status_name.has_value());
        std::optional<com::Publisher<recorder::RecorderStatus>> publisher;
        if (status_node.has_value() && status_name.has_value()) {
            com::PublishSubscribeOptions options{};
            options.max_subscribers = 16U;
            options.history_size = 1U;
            auto created = com::Publisher<recorder::RecorderStatus>::create(*status_node,
                                                                            *status_name, options);
            if (created.has_value()) {
                publisher.emplace(std::move(*created));
            }
        }
        sm::SmMetrics metrics;
        metrics.rejected_requests_total.store(2U, std::memory_order_relaxed);
        sm::TransitionAudit audit(root + "/status-audit.log");
        audit.record(record);
        auto now = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) {
            if (publisher.has_value()) {
                recorder::RecorderStatus status{};
                status.version = (i == 2) ? 99U : recorder::kRecorderStatusVersion;
                status.state = (i == 4) ? recorder::RecorderState::Degraded
                                        : recorder::RecorderState::Recording;
                status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
                static_cast<void>(publisher->send_copy(status));
            }
            now += std::chrono::milliseconds(250);
            runtime->tick(now, metrics, audit);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        runtime->shutdown();
    }
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_telemetry_config_stage_failures() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/sm-telemetry-config-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    sm::SmManifest manifest{};
    manifest.telemetry_spool_path = root + "/spool.db";
    const core::AppId app_id = core::AppId::from_literal("SM01");

    const char* const saved_run = std::getenv("NEXIGEN_RUN_ID");
    const std::string previous_run = saved_run != nullptr ? saved_run : std::string{};
    const bool had_run = saved_run != nullptr;
    const auto set_run = [&](const std::string& run_id) {
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        return run_id;
    };

    // Malformed metrics settings fall back to defaults with a warning.
    {
        const std::string run_id = set_run("smmalformed" + suffix);
        const std::string profile = root + "/profile-malformed-metrics";
        std::filesystem::create_directories(profile, error);
        write_sm_file(profile + "/metrics.json", "{not json");
        auto telemetry = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        std::string telemetry_error;
        NX_CHECK(telemetry->initialize(manifest, app_id, profile, {}, telemetry_error));
        NX_CHECK(telemetry_error.empty());
        telemetry->shutdown();
        static_cast<void>(run_id);
    }

    // A logger service outside the active run scope fails before creation.
    {
        const std::string run_id = set_run("smbadlog" + suffix);
        const std::string profile = root + "/profile-bad-log";
        std::filesystem::create_directories(profile, error);
        write_sm_file(profile + "/logging.json",
                      R"({"sinks":{"com":{"service_name":"Nexigen/other/Log"}}})");
        auto telemetry = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        std::string telemetry_error;
        NX_CHECK(!telemetry->initialize(manifest, app_id, profile, {}, telemetry_error));
        NX_CHECK(telemetry_error == "logging settings mapping failed: invalid_argument");
        static_cast<void>(run_id);
    }

    // An out-of-range provider capacity is rejected before sink construction.
    {
        const std::string run_id = set_run("smbadprov" + suffix);
        const std::string profile = root + "/profile-bad-provider";
        std::filesystem::create_directories(profile, error);
        write_sm_file(profile + "/metrics.json",
                      R"({"max_statistics":70000,"sinks":{"com":{"service_name":"Nexigen/)" +
                          run_id + R"(/Metrics"}}})");
        auto telemetry = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        std::string telemetry_error;
        NX_CHECK(!telemetry->initialize(manifest, app_id, profile, {}, telemetry_error));
        NX_CHECK(telemetry_error == "metrics provider config invalid");
    }

    // A metric sink service outside the active run scope fails before start.
    {
        const std::string run_id = set_run("smbadsink" + suffix);
        const std::string profile = root + "/profile-bad-sink";
        std::filesystem::create_directories(profile, error);
        write_sm_file(profile + "/metrics.json",
                      R"({"sinks":{"com":{"service_name":"Nexigen/other/Metrics"}}})");
        auto telemetry = std::make_unique<nexigen::sm_telemetry_detail::SmTelemetry>();
        std::string telemetry_error;
        NX_CHECK(!telemetry->initialize(manifest, app_id, profile, {}, telemetry_error));
        NX_CHECK(telemetry_error == "metrics sink config invalid");
        static_cast<void>(run_id);
    }

    if (had_run) {
        ::setenv("NEXIGEN_RUN_ID", previous_run.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_RUN_ID");
    }
    std::filesystem::remove_all(root, error);
}

void test_scoped_state_publication() {
    sm::SmManifest manifest{};
    sm::FunctionGroup motion;
    motion.name = "motion_control";
    motion.states = {"Active", "Off"};
    motion.application_group = false;
    manifest.function_groups.push_back(motion);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string publication_run =
        "smstatus-" + std::to_string(static_cast<long long>(::getpid()));
    auto publication = sm::StatePublication::create(*node, manifest, publication_run);
    NX_CHECK(publication.has_value());
    if (!publication.has_value()) {
        return;
    }
    const std::string publication_service = "Nexigen/" + publication_run + "/SM/Status";
    NX_CHECK(publication->to_string().find(publication_service) != std::string::npos);
    NX_CHECK(publication->publish(0U, "Off").has_value());
    const auto legacy_state = com::ServiceName::create("Nexigen/SM/State/motion_control");
    NX_CHECK(legacy_state.has_value());
    if (legacy_state.has_value()) {
        const auto legacy_open =
            com::raw_test_support::raw_node()
                .service_builder(com::raw_test_support::raw_service_name(*legacy_state))
                .blackboard_opener<com::FieldKey>()
                .open();
        // @scenario sm/ipc#Legacy per-group state services are not created
        NX_CHECK(!legacy_open.has_value());
    }
    const auto status_name = com::ServiceName::create(publication_service.c_str());
    NX_CHECK(status_name.has_value());
    if (status_name.has_value()) {
        auto listener =
            com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*node, *status_name);
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            // @scenario sm/ipc#Late process reads the state
            const auto snapshot = listener->get();
            NX_CHECK(snapshot.group_count == 1U);
            NX_CHECK(snapshot.groups[0].name_text() == "motion_control");
            NX_CHECK(snapshot.groups[0].state_text() == "Off");
        }
    }
    auto invalid = sm::StatePublication::create(*node, manifest, "bad/id");
    NX_CHECK(!invalid.has_value());
}

void test_recovery_handler_state_variants() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    sm::SmManifest manifest{};
    sm::FunctionGroup degraded{};
    degraded.name = "degraded_group";
    degraded.states = {"Off", "DegradedMode"};
    degraded.application_group = false;
    manifest.function_groups.push_back(degraded);
    sm::FunctionGroup none{};
    none.name = "no_safe_group";
    none.states = {"Off", "Run"};
    none.application_group = false;
    manifest.function_groups.push_back(none);
    auto manager = sm::StateManager::create(manifest);
    NX_CHECK(manager.has_value());
    if (!manager.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const auto channel =
        com::ServiceName::create(("Nexigen/Test/SmVariantRecovery/" + suffix).c_str());
    const auto event =
        com::ServiceName::create(("Nexigen/Test/SmVariantRecoveryEvent/" + suffix).c_str());
    const auto ack_channel =
        com::ServiceName::create(("Nexigen/Test/SmVariantRecoveryAck/" + suffix).c_str());
    const auto ack_event =
        com::ServiceName::create(("Nexigen/Test/SmVariantRecoveryAckEvent/" + suffix).c_str());
    NX_CHECK(channel.has_value() && event.has_value() && ack_channel.has_value() &&
             ack_event.has_value());
    if (!channel.has_value() || !event.has_value() || !ack_channel.has_value() ||
        !ack_event.has_value()) {
        return;
    }
    auto handler =
        sm::RecoveryHandler::create(*node, *channel, *event, *ack_channel, *ack_event, *manager);
    NX_CHECK(handler.has_value());
    if (!handler.has_value()) {
        return;
    }
    auto notifier =
        com::Publisher<nexigen::contracts::RecoveryNotification>::create(*node, *channel);
    NX_CHECK(notifier.has_value());
    if (!notifier.has_value()) {
        return;
    }
    const auto publish_fault = [&](std::uint64_t request_id, std::string_view group) {
        nexigen::contracts::RecoveryNotification fault{};
        fault.request_id = request_id;
        std::snprintf(fault.function_group, sizeof(fault.function_group), "%.*s",
                      static_cast<int>(group.size()), group.data());
        NX_CHECK(notifier->send_copy(fault).has_value());
    };
    publish_fault(10U, "degraded_group");
    publish_fault(11U, "no_safe_group");
    handler->handle_pending();
    NX_CHECK(manager->state(0) == "DegradedMode");
    NX_CHECK(handler->last_ack().request_id == 11U);
    NX_CHECK(handler->last_ack().reason == nexigen::contracts::RecoveryReason::NoSafeState);
}

} // namespace

void run_ipc_wiring_tests(int& checks, int& failures);

int main() {
    run_suite("manifest_spool", test_manifest_spool);
    run_suite("manifest_placement", test_manifest_placement_fields);
    run_suite("resolved_background", test_resolved_background_fallback);
    run_suite("transition_mirror", test_transition_mirror);
    run_suite("audit_mirror", test_audit_mirror_and_failures);
    run_suite("metrics_fields", test_metrics_fields);
    run_suite("telemetry_runtime", test_telemetry_runtime);
    run_suite("telemetry_edges", test_telemetry_edge_paths);
    run_suite("telemetry_config_edges", test_telemetry_config_stage_failures);
    run_suite("scoped_publication", test_scoped_state_publication);
    run_suite("recovery_handler_variants", test_recovery_handler_state_variants);
    run_ipc_wiring_tests(g_checks, g_failures);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario sm/manifest#Telemetry spool defaults apply when omitted
// @scenario sm/manifest#Hostile spool JSON is ignored
// @scenario sm/manifest#Invalid spool budget is rejected
// @scenario sm/manifest#Spool settings round-trip and render
// @scenario sm/telemetry#Audit default path follows instance directory
// @scenario sm/telemetry#Control-plane channels stay untouched
// @scenario sm/telemetry#Existing metric meanings are preserved
// @scenario sm/telemetry#Lifecycle events are logged
// @scenario sm/telemetry#Metrics reflect arbitration behavior
// @scenario sm/telemetry#New request and failure counters advance
// @scenario sm/telemetry#No spans or separate audit events are produced
// @scenario sm/telemetry#Pending transition final outcomes are journaled
// @scenario sm/telemetry#Recorder outage does not block arbitration
// @scenario sm/telemetry#Replay resumes after recorder readiness
// @scenario sm/telemetry#SM stamps its configured identity
// @scenario sm/telemetry#Telemetry counters advance
// @scenario sm/telemetry#Telemetry workers avoid the RT core
// @scenario sm/telemetry#Transition is durable and mirrored
// @scenario sm/telemetry#WaitSet timeout bounds publication granularity
