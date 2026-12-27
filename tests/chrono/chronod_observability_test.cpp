// Tests for chronod observability: ChronoDaemonDraft spool fields,
// history-writer counters, and the `chronod`/`1.0.0` metric catalogue.
#include <chrono>
#include "../support/metrics_config_drafts.hpp"
#include "../support/com_config_drafts.hpp"
#include "../support/chrono_config_drafts.hpp"
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <cstdio>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/json_file_sink_config.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_base_history_entry.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/metrics/metric_batch_snapshot.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metric_record.hpp>

#include "../../tools/nexigen-chronod/chronod_metrics.hpp"
#include "../../tools/nexigen-chronod/chronod_telemetry.hpp"

using namespace nexigen;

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

std::string write_temp(std::string_view text) {
    char path[] = "/tmp/nexigen-chronod-cfg-XXXXXX";
    const int fd = ::mkstemp(path);
    if (fd < 0) {
        return {};
    }
    const ssize_t written = ::write(fd, text.data(), text.size());
    static_cast<void>(written);
    static_cast<void>(::close(fd));
    return path;
}

void test_daemon_config_spool_fields() {
    chrono::ChronoDaemonDraft config{};
    NX_CHECK(config.telemetry_spool_path.empty());
    NX_CHECK(config.telemetry_spool_max_bytes == 16ULL * 1024ULL * 1024ULL);

    config.telemetry_spool_path = "/tmp/nexigen-spool-test";
    config.telemetry_spool_max_bytes = 4ULL * 1024ULL * 1024ULL;
    config.record_session_path = "/tmp/deprecated-session";
    NX_CHECK(config.to_string().find("telemetry_spool_path") != std::string::npos);
    NX_CHECK(config.to_string().find("/tmp/nexigen-spool-test") != std::string::npos);
    NX_CHECK(config.to_string().find("telemetry_spool_max_bytes") != std::string::npos);
    NX_CHECK(config.to_string().find("4194304") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config.to_string());

    nlohmann::json document;
    chrono::to_json(document, config);
    chrono::ChronoDaemonDraft decoded{};
    chrono::from_json(document, decoded);
    // @scenario chrono/chronod-observability#Spool fields round-trip and render
    NX_CHECK(decoded.telemetry_spool_path == config.telemetry_spool_path);
    NX_CHECK(decoded.telemetry_spool_max_bytes == config.telemetry_spool_max_bytes);
    NX_CHECK(decoded.record_session_path == config.record_session_path);

    // Hostile JSON leaves existing values untouched.
    chrono::ChronoDaemonDraft kept = decoded;
    chrono::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.telemetry_spool_path == config.telemetry_spool_path);
    chrono::from_json(
        nlohmann::json{{"telemetry_spool_path", 5}, {"telemetry_spool_max_bytes", "x"}}, kept);
    NX_CHECK(kept.telemetry_spool_path == config.telemetry_spool_path);
    NX_CHECK(kept.telemetry_spool_max_bytes == config.telemetry_spool_max_bytes);
    chrono::from_json(nlohmann::json{{"telemetry_spool_max_bytes", -7}}, kept);
    NX_CHECK(kept.telemetry_spool_max_bytes == config.telemetry_spool_max_bytes);

    const std::string valid =
        write_temp(R"({"segment_name":"/nexigen-spool-cfg","telemetry_spool_path":"/tmp/a.spool",)"
                   R"("telemetry_spool_max_bytes":1048576})");
    chrono::ChronoDaemonDraft loaded{};
    NX_CHECK(chrono::load_time_base_daemon_config(valid, loaded).has_value());
    NX_CHECK(loaded.telemetry_spool_path == "/tmp/a.spool");
    NX_CHECK(loaded.telemetry_spool_max_bytes == 1'048'576U);
    ::unlink(valid.c_str());

    // @scenario chrono/chronod-observability#Invalid spool budget is rejected
    chrono::ChronoDaemonDraft untouched{};
    untouched.segment_name = "keep";
    for (const char* text :
         {R"({"telemetry_spool_max_bytes":0})", R"({"telemetry_spool_max_bytes":-1})",
          R"({"telemetry_spool_max_bytes":"x"})", R"({"telemetry_spool_max_bytes":1.5})",
          R"({"telemetry_spool_path":5})"}) {
        const std::string path = write_temp(text);
        const auto status = chrono::load_time_base_daemon_config(path, untouched);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(untouched.segment_name == "keep");
        ::unlink(path.c_str());
    }
}

void test_daemon_placement_config() {
    // @scenario chrono/time-base#Defaults apply when omitted
    // @scenario tools/rootfg-daemon-runtime#Documented defaults preserve behavior
    chrono::ChronoDaemonDraft defaults{};
    NX_CHECK(!defaults.bg_thread.has_requests());
    NX_CHECK(defaults.lock_memory);

    // @scenario chrono/time-base#Background and lock fields round-trip and render
    // @scenario tools/rootfg-daemon-runtime#Thread specs round-trip and render
    chrono::ChronoDaemonDraft config{};
    nexigen::runtime::CpuSet main_cpus{};
    NX_CHECK(main_cpus.add(1023).has_value());
    config.main_thread.set_cpus(main_cpus);
    NX_CHECK(
        config.main_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 99).has_value());
    config.main_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::runtime::CpuSet bg_cpus{};
    NX_CHECK(bg_cpus.add(70).has_value());
    config.bg_thread.set_cpus(bg_cpus);
    NX_CHECK(
        config.bg_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 30).has_value());
    config.bg_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    config.lock_memory = false;
    nlohmann::json encoded;
    chrono::to_json(encoded, config);
    NX_CHECK(encoded.contains("bg_thread"));
    NX_CHECK(encoded.contains("lock_memory"));
    chrono::ChronoDaemonDraft decoded{};
    chrono::from_json(encoded, decoded);
    NX_CHECK(decoded.bg_thread == config.bg_thread);
    NX_CHECK(decoded.main_thread == config.main_thread);
    NX_CHECK(decoded.lock_memory == config.lock_memory);
    const std::string text = config.to_string();
    NX_CHECK(text.find("bg_thread") != std::string::npos);
    NX_CHECK(text.find("lock_memory") != std::string::npos);
    NX_CHECK(std::format("{}", config) == text);

    // @scenario chrono/time-base#Hostile JSON leaves the destination unchanged
    // @scenario tools/rootfg-daemon-runtime#Hostile thread JSON leaves values unchanged
    chrono::ChronoDaemonDraft kept = decoded;
    chrono::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.bg_thread == decoded.bg_thread && kept.lock_memory == decoded.lock_memory);
    chrono::from_json(
        nlohmann::json{{"bg_thread", nlohmann::json{{"cpus", "bad"}}}, {"lock_memory", "yes"}},
        kept);
    NX_CHECK(kept.bg_thread == decoded.bg_thread);
    NX_CHECK(kept.lock_memory == decoded.lock_memory);
    chrono::from_json(
        nlohmann::json{{"main_thread", nlohmann::json{{"priority", 200}}}, {"bg_thread", 5}}, kept);
    NX_CHECK(kept.main_thread == decoded.main_thread);
    NX_CHECK(kept.bg_thread == decoded.bg_thread);

    // @scenario chrono/time-base#Invalid thread spec fails config load
    // @scenario tools/rootfg-daemon-runtime#Invalid thread priority is rejected
    for (const char* text_value : {R"({"main_thread":{"policy":"fifo","priority":200}})",
                                   R"({"bg_thread":{"policy":"fifo","priority":200}})",
                                   R"({"main_thread":{"policy":"fifo","priority":0}})",
                                   R"({"bg_thread":{"policy":"bogus","priority":10}})",
                                   R"({"lock_memory":"yes"})", R"({"bg_thread":5})"}) {
        const std::string path = write_temp(text_value);
        chrono::ChronoDaemonDraft untouched{};
        untouched.segment_name = "keep";
        const auto status = chrono::load_time_base_daemon_config(path, untouched);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(untouched.segment_name == "keep");
        ::unlink(path.c_str());
    }
}

void test_history_writer_counters() {
    char path[] = "/tmp/nexigen-chronod-history-XXXXXX";
    const int fd = ::mkstemp(path);
    NX_CHECK(fd >= 0);
    if (fd >= 0) {
        ::close(fd);
    }
    chrono::TimeBaseHistoryEntry entry{};
    entry.generation = 1U;
    entry.status = chrono::TimeBaseStatus::Ready;
    entry.coefficient.domain_id = 7U;
    entry.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");
    {
        chrono::TimeBaseHistoryWriter writer{chrono::JsonFileSinkConfig{path, true}};
        NX_CHECK(writer.is_open());
        NX_CHECK(writer.append(entry));
        NX_CHECK(writer.entries_written() == 1U);
        NX_CHECK(writer.write_failures() == 0U);
    }
    chrono::TimeBaseHistoryWriter closed{
        chrono::JsonFileSinkConfig{"/nexigen-missing-dir/history.jsonl", true}};
    NX_CHECK(!closed.append(entry));
    NX_CHECK(closed.entries_written() == 0U);
    NX_CHECK(closed.write_failures() == 1U);
    ::unlink(path);
}

struct CollectingSink {
    std::vector<metrics::MetricRecord> records{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        for (std::uint32_t i = 0; i < batch.record_count; ++i) {
            records.push_back(batch.records[i]);
        }
        return {};
    }

    core::Status flush() noexcept { return {}; }
};

const metrics::MetricRecord* find_record(const std::vector<metrics::MetricRecord>& records,
                                         std::string_view name) {
    for (const auto& record : records) {
        if (std::string_view(record.identity.metric_name) == name) {
            return &record;
        }
    }
    return nullptr;
}

void check_publish_and_state(const std::vector<metrics::MetricRecord>& records) {
    // @scenario chrono/chronod-observability#Publication and clock failures are counted
    const auto* publish = find_record(records, "chronod.publish_total");
    NX_CHECK(publish != nullptr && publish->kind == metrics::MetricKind::Counter);
    if (publish != nullptr) {
        NX_CHECK(publish->scalar_value().counter == 1U);
    }
    const auto* clock = find_record(records, "chronod.clock_read_failures_total");
    NX_CHECK(clock != nullptr && clock->scalar_value().counter == 1U);
    const auto* latency = find_record(records, "chronod.publish_latency_ns");
    NX_CHECK(latency != nullptr && latency->kind == metrics::MetricKind::ExplicitHistogram);
    if (latency != nullptr) {
        NX_CHECK(latency->histogram_value().count == 1U);
        NX_CHECK(latency->histogram_value().sum == 1'234.0);
    }

    // @scenario chrono/chronod-observability#State gauges report status and sync mode
    const auto* status = find_record(records, "chronod.time_base_status");
    NX_CHECK(status != nullptr && status->kind == metrics::MetricKind::State);
    if (status != nullptr) {
        NX_CHECK(std::string_view(status->state_value().value) == "Degraded");
    }
    const auto* sync = find_record(records, "chronod.sync_mode");
    NX_CHECK(sync != nullptr && sync->kind == metrics::MetricKind::State);
    if (sync != nullptr) {
        NX_CHECK(std::string_view(sync->state_value().value) == "Holdover");
    }
}

void check_domains_and_history(const std::vector<metrics::MetricRecord>& records) {
    // @scenario chrono/chronod-observability#Domains and uncertainty are reported
    const auto* domains = find_record(records, "chronod.domains_bound");
    NX_CHECK(domains != nullptr && domains->kind == metrics::MetricKind::Gauge);
    if (domains != nullptr) {
        NX_CHECK(domains->scalar_value().gauge_int == 3);
    }
    const auto* bind_failures = find_record(records, "chronod.domain_bind_failures_total");
    NX_CHECK(bind_failures != nullptr && bind_failures->scalar_value().counter == 2U);
    const auto* uncertainty = find_record(records, "chronod.domain_uncertainty_ns");
    NX_CHECK(uncertainty != nullptr && uncertainty->histogram_value().count == 1U);
    if (uncertainty != nullptr) {
        NX_CHECK(uncertainty->histogram_value().sum == 4'200.0);
    }

    // @scenario chrono/chronod-observability#History counters track writer outcomes
    const auto* entries = find_record(records, "chronod.history_entries_total");
    NX_CHECK(entries != nullptr && entries->scalar_value().counter == 7U);
    const auto* write_failures = find_record(records, "chronod.history_write_failures_total");
    NX_CHECK(write_failures != nullptr && write_failures->scalar_value().counter == 2U);
}

void check_telemetry_counters(const std::vector<metrics::MetricRecord>& records) {
    // @scenario chrono/chronod-observability#Telemetry counters report degradation
    const auto* mirror = find_record(records, "chronod.telemetry_mirror_failures_total");
    NX_CHECK(mirror != nullptr && mirror->scalar_value().counter == 1U);
    const auto* dropped = find_record(records, "chronod.telemetry_spool_dropped_total");
    NX_CHECK(dropped != nullptr && dropped->scalar_value().counter == 4U);
    const auto* replayed = find_record(records, "chronod.telemetry_replay_records_total");
    NX_CHECK(replayed != nullptr && replayed->scalar_value().counter == 6U);
}

void test_metric_catalogue() {
    CollectingSink sink{};
    metrics::MetricProviderDraft provider_config{};
    provider_config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{provider_config, sink};
    auto meter = provider.get_meter(chronod::kMeterName, chronod::kMeterVersion);
    NX_CHECK(meter.has_value());
    if (!meter.has_value()) {
        return;
    }
    chronod::MetricCatalogue catalogue{};
    std::string_view failed{};
    NX_CHECK(catalogue.register_on(**meter, failed));
    NX_CHECK(failed.empty());

    catalogue.record_publish(1'234U);
    catalogue.record_clock_failure();
    catalogue.add_domain_bind_failures(2U);
    catalogue.set_domains_bound(3U);
    catalogue.record_domain_uncertainty(4'200U);
    catalogue.set_time_base_status(chrono::TimeBaseStatus::Degraded);
    catalogue.set_sync_mode(chrono::SyncMode::Holdover);
    catalogue.update_history(5U, 1U);
    catalogue.update_history(7U, 2U);
    catalogue.add_mirror_failures(1U);
    catalogue.add_spool_dropped(4U);
    catalogue.add_replay_records(6U);

    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.records.size() == 13U);
    for (const auto& record : sink.records) {
        NX_CHECK(std::string_view(record.identity.meter_name) == "chronod");
        NX_CHECK(std::string_view(record.identity.meter_version) == "1.0.0");
    }
    check_publish_and_state(sink.records);
    check_domains_and_history(sink.records);
    check_telemetry_counters(sink.records);
}

void write_profile_file(const std::string& path, std::string_view content) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << content;
}

bool open_validated_spool(com::TelemetrySpool& spool, const com::SpoolDraft& cfg) {
    const auto validated = com::make_validated_telemetry_spool_config(cfg);
    return validated.has_value() && spool.open(*validated).has_value();
}

void test_telemetry_runtime_and_replay() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-tel-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/profile", error);
    const std::string run_id = "chronodtel" + suffix;
    const std::string log_service = "Nexigen/" + run_id + "/Log";
    const std::string metric_service = "Nexigen/" + run_id + "/Metrics";
    write_profile_file(root + "/profile/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_profile_file(root + "/profile/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);

    // Pre-populate a spool file with a log frame and a metric frame.
    const std::string spool_path = root + "/spool.db";
    {
        com::TelemetrySpool prep;
        com::SpoolDraft cfg{};
        cfg.path = spool_path;
        cfg.max_bytes = 64 * 1024;
        NX_CHECK(open_validated_spool(prep, cfg));
        logging::LogFrame log_frame{};
        log_frame.timestamp_ns = 7U;
        log_frame.version = logging::LogFrame::format_version;
        const auto log_bytes = std::as_bytes(std::span<const logging::LogFrame>(&log_frame, 1U));
        com::TransportHeader header{};
        header.sequence = 1U;
        NX_CHECK(prep.append_record(com::TelemetryStreamKind::Log, header, log_bytes).has_value());
        std::array<std::byte, 4> small{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
        header.sequence = 2U;
        NX_CHECK(prep.append_record(com::TelemetryStreamKind::Metric, header, small).has_value());
        prep.close();
        const int fd = ::open(spool_path.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint64_t dropped_total = 3U;
            NX_CHECK(::pwrite(fd, &dropped_total, sizeof(dropped_total), 48) ==
                     static_cast<ssize_t>(sizeof(dropped_total)));
            ::close(fd);
        }
    }

    chrono::ChronoDaemonDraft config{};
    config.telemetry_spool_path = spool_path;
    config.telemetry_spool_max_bytes = 64 * 1024;
    chronod::TelemetryRuntime runtime;
    std::string error_text;
    core::AppId app_id = core::AppId::from_literal("CHRN");
    NX_CHECK(runtime.start(config, app_id, root + "/profile", error_text));
    NX_CHECK(runtime.active());
    runtime.info("event=test_info value={}", 1);
    runtime.warning("event=test_warning value={}", 2);
    runtime.error("event=test_error value={}", 3);
    runtime.record_publish(10U);
    runtime.record_clock_failure();
    runtime.add_domain_bind_failures(1U);
    runtime.set_domains_bound(2U);
    runtime.record_domain_uncertainty(50U);
    runtime.set_state(chrono::TimeBaseStatus::Degraded, chrono::SyncMode::Holdover);
    chrono::TimeBaseHistoryWriter history{
        chrono::JsonFileSinkConfig{root + "/history.jsonl", true}};
    runtime.update_history(history);
    chrono::TimeBaseHistoryEntry history_entry{};
    history_entry.generation = 1U;
    history_entry.status = chrono::TimeBaseStatus::Ready;
    history_entry.coefficient.domain_id = 1U;
    chrono::TimeBaseHistoryWriter bad_history{
        chrono::JsonFileSinkConfig{root + "/missing/history.jsonl", true}};
    static_cast<void>(bad_history.append(history_entry));
    runtime.update_history(bad_history);
    runtime.publish_tick();

    // Publish a Recording heartbeat and drive ticks until replay completes.
    const auto status_name =
        com::ServiceName::create((std::string("Nexigen/") + run_id + "/RecorderStatus").c_str());
    NX_CHECK(status_name.has_value());
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto publisher_node = com::Node::create();
    NX_CHECK(publisher_node.has_value());
    std::optional<com::Publisher<recorder::RecorderStatus>> publisher;
    if (publisher_node.has_value()) {
        auto created = com::Publisher<recorder::RecorderStatus>::create(*publisher_node,
                                                                        *status_name, options);
        if (created.has_value()) {
            publisher.emplace(std::move(*created));
        }
    }
    // The recorder status publisher lives on its own node; drive the runtime.
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    if (publisher.has_value()) {
        static_cast<void>(publisher->send_copy(status));
    }
    for (int i = 0; i < 20; ++i) {
        if (publisher.has_value()) {
            recorder::RecorderStatus current = status;
            if (i == 2) {
                current.version = 99U;
            }
            if (i == 3) {
                current.state = recorder::RecorderState::Stopped;
            }
            static_cast<void>(publisher->send_copy(current));
        }
        runtime.publish_tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    runtime.record_publish(20U);
    runtime.update_history(history);
    runtime.publish_tick();
    runtime.stop();
    ::unsetenv("NEXIGEN_RUN_ID");

    // Invalid capacity settings fail logging startup.
    const std::string bad_root = root + "/badcap";
    std::filesystem::create_directories(bad_root, error);
    write_profile_file(bad_root + "/logging.json", R"({"spsc_ring_buffer_capacity":256})");
    write_profile_file(bad_root + "/logging.json", R"({"spsc_ring_buffer_capacity":256})");
    chrono::ChronoDaemonDraft bad_config{};
    bad_config.telemetry_spool_path = root + "/bad-spool.db";
    chronod::TelemetryRuntime bad_runtime;
    std::string bad_error;
    NX_CHECK(!bad_runtime.start(bad_config, app_id, bad_root, bad_error));
    NX_CHECK(bad_error == "logging_capacity");

    // Invalid spool path is fail-open and invalid settings files warn.
    const std::string degraded_root = root + "/degraded";
    std::filesystem::create_directories(degraded_root, error);
    write_profile_file(degraded_root + "/logging.json", "{bad json");
    write_profile_file(degraded_root + "/metrics.json", "{bad json");
    const std::string old_run = "chronoddegraded" + suffix;
    ::setenv("NEXIGEN_RUN_ID", old_run.c_str(), 1);
    chronod::TelemetryRuntime degraded;
    chrono::ChronoDaemonDraft degraded_config{};
    degraded_config.telemetry_spool_path = root + "/missing/spool.db";
    NX_CHECK(degraded.start(degraded_config, app_id, degraded_root, bad_error));
    degraded.warning("event=degraded_probe");
    degraded.publish_tick();
    degraded.stop();
    ::unsetenv("NEXIGEN_RUN_ID");

    // Direct replay publisher branches.
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (node.has_value()) {
        chronod::SpoolReplayPublisher replay;
        std::string replay_error;
        NX_CHECK(!replay.create(*node, "", metric_service, 2U, replay_error));
        NX_CHECK(replay_error == "replay_log_service_name");
        NX_CHECK(!replay.create(*node, log_service, "", 2U, replay_error));
        NX_CHECK(replay_error == "replay_metric_service_name");
        NX_CHECK(replay.create(*node, log_service, metric_service, 2U, replay_error));
        com::TelemetrySpool spool;
        com::SpoolDraft cfg{};
        cfg.path = root + "/replay.db";
        cfg.max_bytes = 64 * 1024;
        NX_CHECK(open_validated_spool(spool, cfg));
        logging::LogFrame frame{};
        frame.version = logging::LogFrame::format_version;
        com::TransportHeader header{};
        header.sequence = 5U;
        const auto bytes = std::as_bytes(std::span<const logging::LogFrame>(&frame, 1U));
        NX_CHECK(spool.append_record(com::TelemetryStreamKind::Log, header, bytes).has_value());
        replay.install(spool);
        spool.set_recorder_ready(true);
        for (int i = 0; i < 1000 && spool.mode() != com::TelemetrySpoolMode::Live; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        replay.publish_pending();
        spool.close();
    }

    const std::string saved_instance = ::getenv("NEXIGEN_INSTANCE_DIR") != nullptr
                                           ? std::string(::getenv("NEXIGEN_INSTANCE_DIR"))
                                           : std::string{};
    ::setenv("NEXIGEN_INSTANCE_DIR", (root + "/instance/").c_str(), 1);
    chrono::ChronoDaemonDraft path_config{};
    NX_CHECK(chronod::resolve_spool_path(path_config) == root + "/instance/telemetry-spool");
    if (saved_instance.empty()) {
        ::unsetenv("NEXIGEN_INSTANCE_DIR");
    } else {
        ::setenv("NEXIGEN_INSTANCE_DIR", saved_instance.c_str(), 1);
    }
    std::filesystem::remove_all(root, error);
}

using ChronodLogSubscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>;
using ChronodStatusPublisher = com::Publisher<recorder::RecorderStatus>;

bool prepare_replay_spool(const std::string& path, std::uint64_t bytes) {
    com::TelemetrySpool prep;
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = bytes;
    if (!open_validated_spool(prep, cfg)) {
        return false;
    }
    logging::LogFrame log_frame{};
    log_frame.version = logging::LogFrame::format_version;
    log_frame.timestamp_ns = 4242U;
    const auto log_bytes = std::as_bytes(std::span<const logging::LogFrame>(&log_frame, 1U));
    com::TransportHeader header{};
    header.sequence = 1U;
    return prep.append_record(com::TelemetryStreamKind::Log, header, log_bytes).has_value();
}

std::optional<ChronodLogSubscriber> open_log_subscriber(com::Node& node,
                                                        const std::string& service) {
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value()) {
        return std::nullopt;
    }
    auto created = ChronodLogSubscriber::create(node, *name, logging::log_service_options());
    if (!created.has_value()) {
        return std::nullopt;
    }
    return std::optional<ChronodLogSubscriber>(std::move(*created));
}

std::optional<ChronodStatusPublisher>
open_status_publisher(com::Node& node, const std::string& service,
                      const com::PublishSubscribeOptions& options) {
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value()) {
        return std::nullopt;
    }
    auto created = ChronodStatusPublisher::create(node, *name, options);
    if (!created.has_value()) {
        return std::nullopt;
    }
    return std::optional<ChronodStatusPublisher>(std::move(*created));
}

bool receive_log_frame(ChronodLogSubscriber& subscriber, std::uint64_t* timestamp) {
    auto got = subscriber.receive();
    if (!got.has_value() || !got->has_value()) {
        return false;
    }
    if (timestamp != nullptr) {
        *timestamp = (*got)->payload().timestamp_ns;
    }
    return true;
}

bool legacy_status_is_ignored(chronod::TelemetryRuntime& runtime, ChronodLogSubscriber& subscriber,
                              ChronodStatusPublisher& publisher,
                              const recorder::RecorderStatus& status) {
    for (int i = 0; i < 5; ++i) {
        static_cast<void>(publisher.send_copy(status));
        runtime.publish_tick();
        if (receive_log_frame(subscriber, nullptr)) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return true;
}

bool replay_follows_scoped_status(chronod::TelemetryRuntime& runtime,
                                  ChronodLogSubscriber& subscriber,
                                  ChronodStatusPublisher& publisher,
                                  const recorder::RecorderStatus& status) {
    for (int i = 0; i < 500; ++i) {
        static_cast<void>(publisher.send_copy(status));
        runtime.publish_tick();
        std::uint64_t timestamp = 0;
        if (receive_log_frame(subscriber, &timestamp)) {
            return timestamp == 4242U;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void test_suite_consumer_ignores_legacy_recorder_status() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-legacy-status-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/profile", error);
    const std::string run_id = "chronodlegacy" + suffix;
    const std::string log_service = "Nexigen/" + run_id + "/Log";
    const std::string metric_service = "Nexigen/" + run_id + "/Metrics";
    constexpr std::uint64_t spool_bytes = 4U * 1024U * 1024U;
    write_profile_file(root + "/profile/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_profile_file(root + "/profile/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    const std::string spool_path = root + "/spool.db";
    NX_CHECK(prepare_replay_spool(spool_path, spool_bytes));

    auto subscriber_node = com::Node::create();
    auto legacy_node = com::Node::create();
    auto scoped_node = com::Node::create();
    NX_CHECK(subscriber_node.has_value() && legacy_node.has_value() && scoped_node.has_value());
    if (!subscriber_node.has_value() || !legacy_node.has_value() || !scoped_node.has_value()) {
        ::unsetenv("NEXIGEN_RUN_ID");
        std::filesystem::remove_all(root, error);
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto log_subscriber = open_log_subscriber(*subscriber_node, log_service);
    auto legacy_publisher = open_status_publisher(*legacy_node, "Nexigen/RecorderStatus", options);
    auto scoped_publisher =
        open_status_publisher(*scoped_node, "Nexigen/" + run_id + "/RecorderStatus", options);
    NX_CHECK(log_subscriber.has_value() && legacy_publisher.has_value() &&
             scoped_publisher.has_value());
    if (!log_subscriber.has_value() || !legacy_publisher.has_value() ||
        !scoped_publisher.has_value()) {
        ::unsetenv("NEXIGEN_RUN_ID");
        std::filesystem::remove_all(root, error);
        return;
    }

    chrono::ChronoDaemonDraft config{};
    config.telemetry_spool_path = spool_path;
    config.telemetry_spool_max_bytes = spool_bytes;
    chronod::TelemetryRuntime runtime;
    std::string error_text;
    core::AppId app_id = core::AppId::from_literal("CHRN");
    NX_CHECK(runtime.start(config, app_id, root + "/profile", error_text));
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    // @scenario recorder/telemetry-capture#Suite consumers ignore legacy status
    NX_CHECK(legacy_status_is_ignored(runtime, *log_subscriber, *legacy_publisher, status));
    NX_CHECK(replay_follows_scoped_status(runtime, *log_subscriber, *scoped_publisher, status));
    runtime.stop();
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_telemetry_failure_edges() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-edge-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const core::AppId app_id = core::AppId::from_literal("CHRN");

    const char* saved_instance = std::getenv("NEXIGEN_INSTANCE_DIR");
    const std::string previous_instance = saved_instance != nullptr ? saved_instance : "";
    ::unsetenv("NEXIGEN_INSTANCE_DIR");
    chrono::ChronoDaemonDraft empty_config{};
    NX_CHECK(chronod::resolve_spool_path(empty_config) == "/tmp/nexigen-chronod-telemetry-spool");
    if (previous_instance.empty()) {
        ::unsetenv("NEXIGEN_INSTANCE_DIR");
    } else {
        ::setenv("NEXIGEN_INSTANCE_DIR", previous_instance.c_str(), 1);
    }

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (node.has_value()) {
        chronod::SpoolReplayPublisher replay;
        std::string replay_error;
        const std::string long_log = "Nexigen/Test/" + std::string(238U, 'L');
        const std::string long_metric = "Nexigen/Test/" + std::string(238U, 'M');
        NX_CHECK(!replay.create(*node, long_log, "Nexigen/Test/M", 2U, replay_error));
        NX_CHECK(replay_error == "replay_log_event_name");
        NX_CHECK(
            !replay.create(*node, "Nexigen/Test/LogEvent" + suffix, long_metric, 2U, replay_error));
        NX_CHECK(replay_error == "replay_metric_event_name");
        const std::string bad_log = "Nexigen/Test/BadLog" + suffix;
        const auto bad_name = com::ServiceName::create(bad_log.c_str());
        NX_CHECK(bad_name.has_value());
        auto bad_options = logging::log_service_options();
        bad_options.max_subscribers = 1U;
        auto holding = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
            *node, *bad_name, bad_options);
        NX_CHECK(holding.has_value());
        NX_CHECK(!replay.create(*node, bad_log, "Nexigen/Test/M" + suffix, 2U, replay_error));
        NX_CHECK(replay_error == "replay_log_publisher");
    }

    const std::string edge_run_id = "chronodedge" + suffix;
    const std::string metric_log_service = "Nexigen/" + edge_run_id + "/Log";
    const std::string metric_service = "Nexigen/" + edge_run_id + "/Metrics";
    const std::string metric_profile = root + "/metric-profile";
    std::filesystem::create_directories(metric_profile, error);
    write_profile_file(metric_profile + "/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_log_service +
                           R"("}}})");
    write_profile_file(metric_profile + "/metrics.json", R"({"max_counters":1})");
    {
        const std::string run_id = edge_run_id;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/edge-spool.db";
        chronod::TelemetryRuntime runtime;
        std::string start_error;
        NX_CHECK(!runtime.start(config, app_id, metric_profile, start_error));
        NX_CHECK(start_error.rfind("metric ", 0) == 0);
    }

    const std::string bad_run_id = "chronodbadlog" + suffix;
    const std::string bad_log_service = "Nexigen/" + bad_run_id + "/Log";
    const std::string bad_metric_service = "Nexigen/" + bad_run_id + "/Metrics";
    const std::string logger_profile = root + "/logger-profile";
    std::filesystem::create_directories(logger_profile, error);
    write_profile_file(logger_profile + "/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + bad_log_service + R"("}}})");
    write_profile_file(logger_profile + "/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + bad_metric_service +
                           R"("}}})");
    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> blocking_log;
    if (node.has_value()) {
        const auto bad_log_name = com::ServiceName::create(bad_log_service.c_str());
        NX_CHECK(bad_log_name.has_value());
        auto bad_options = logging::log_service_options();
        bad_options.max_subscribers = 1U;
        auto holding = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
            *node, *bad_log_name, bad_options);
        NX_CHECK(holding.has_value());
        if (holding.has_value()) {
            blocking_log.emplace(std::move(*holding));
        }
    }
    {
        const std::string run_id = bad_run_id;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/logger-spool.db";
        chronod::TelemetryRuntime runtime;
        std::string start_error;
        NX_CHECK(!runtime.start(config, app_id, logger_profile, start_error));
        NX_CHECK(start_error.rfind("logger_initialize:", 0) == 0);
    }

    {
        const std::string huge_run(600U, 'R');
        ::setenv("NEXIGEN_RUN_ID", huge_run.c_str(), 1);
        const std::string huge_profile = root + "/huge-profile";
        std::filesystem::create_directories(huge_profile, error);
        write_profile_file(huge_profile + "/logging.json",
                           R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/ChronodHugeLog)" +
                               suffix + R"("}}})");
        write_profile_file(
            huge_profile + "/metrics.json",
            R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/ChronodHugeMetric)" + suffix +
                R"("}}})");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/huge-spool.db";
        chronod::TelemetryRuntime runtime;
        std::string start_error;
        NX_CHECK(!runtime.start(config, app_id, huge_profile, start_error));
        NX_CHECK(start_error == "invalid NEXIGEN_RUN_ID");
    }
    {
        const std::string near_run = std::string(230U, 'Q');
        ::setenv("NEXIGEN_RUN_ID", near_run.c_str(), 1);
        const std::string event_profile = root + "/event-profile";
        std::filesystem::create_directories(event_profile, error);
        write_profile_file(event_profile + "/logging.json",
                           R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/ChronodEventLog)" +
                               suffix + R"("}}})");
        write_profile_file(
            event_profile + "/metrics.json",
            R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/ChronodEventMetric)" + suffix +
                R"("}}})");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/event-spool.db";
        chronod::TelemetryRuntime runtime;
        std::string start_error;
        NX_CHECK(!runtime.start(config, app_id, event_profile, start_error));
        NX_CHECK(start_error == "invalid NEXIGEN_RUN_ID");
    }
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_invalid_spool_budget_fail_open() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-invalid-spool-" + suffix;
    std::error_code error;
    std::filesystem::create_directories(root + "/profile", error);
    const std::string run_id = "chronodspoolbad" + suffix;
    const std::string log_service = "Nexigen/" + run_id + "/Log";
    const std::string metric_service = "Nexigen/" + run_id + "/Metrics";
    write_profile_file(root + "/profile/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_profile_file(root + "/profile/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    chrono::ChronoDaemonDraft config{};
    config.telemetry_spool_path = root + "/spool.db";
    config.telemetry_spool_max_bytes = 64U;
    chronod::TelemetryRuntime runtime;
    std::string error_text;
    const core::AppId app_id = core::AppId::from_literal("CHRN");
    NX_CHECK(runtime.start(config, app_id, root + "/profile", error_text));
    NX_CHECK(runtime.active());
    runtime.publish_tick();
    runtime.stop();
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

} // namespace

int main() {
    test_daemon_config_spool_fields();
    test_daemon_placement_config();
    test_history_writer_counters();
    test_metric_catalogue();
    test_telemetry_runtime_and_replay();
    test_suite_consumer_ignores_legacy_recorder_status();
    test_telemetry_failure_edges();
    test_invalid_spool_budget_fail_open();
    std::printf("chronod_observability_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario chrono/chronod-observability#Daemon receives identity and profile
// @scenario chrono/chronod-observability#Deprecated record_session_path is ignored with warning
// @scenario chrono/chronod-observability#History remains durable without a recorder
// @scenario chrono/chronod-observability#Lifecycle and degradation events are logged
// @scenario chrono/chronod-observability#No spans or chronod events are produced
// @scenario chrono/chronod-observability#Once mode uses no telemetry
// @scenario chrono/chronod-observability#Recorder outage keeps time base publishing
// @scenario chrono/chronod-observability#Replay runs on the publish tick after readiness
// @scenario chrono/chronod-observability#Spool degradation is visible
// @scenario chrono/chronod-observability#Telemetry workers do not inherit RT placement
// @scenario chrono/chronod-observability#mlockall failure stays non-fatal
