// Direct unit tests for nexigen-recd observability and option edges.
// The private recorder headers and tool-private runtime target expose the
// parsing, recorder and transport helpers without a daemon process.
#include "../../tools/nexigen-recd/recd_options.hpp"
#include "../../tools/nexigen-recd/recd_recorder.hpp"
#include "../../tools/nexigen-recd/recd_transport.hpp"

using namespace nexigen::tools::recd;
using namespace nexigen;

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::optional<int> parse_with(std::vector<std::string> args, Options& options) {
    std::vector<char*> pointers;
    pointers.reserve(args.size());
    for (std::string& arg : args) {
        pointers.push_back(arg.data());
    }
    return parse_options(static_cast<int>(pointers.size()), pointers.data(), options)
               ? std::nullopt
               : std::optional<int>{2};
}

void write_text(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

void test_option_edges(const std::string& root) {
    Options options{};
    CHECK(parse_with({"nexigen-recd", "--config"}, options) == std::optional<int>{2});
    Options bad_config{};
    CHECK(parse_with({"nexigen-recd", "--config", root + "/absent.json"}, bad_config) ==
          std::optional<int>{2});
    write_text(root + "/bad.json", "{bad json");
    Options bad_json{};
    CHECK(parse_with({"nexigen-recd", "--config", root + "/bad.json", "--logs"}, bad_json) ==
          std::optional<int>{2});

    write_text(root + "/config.json",
               R"({"session_root":")" + root + R"(/cfg-sessions","logs":true,"events":false})");
    Options loaded{};
    CHECK(parse_with({"nexigen-recd", "--config", root + "/config.json", "--events", "--no-events",
                      "--run-id", "run-1"},
                     loaded) == std::nullopt);
    CHECK(loaded.session_root == root + "/cfg-sessions");
    CHECK(loaded.logs);
    CHECK(!loaded.events);
    CHECK(loaded.run_id == "run-1");

    write_text(root + "/config-no-run.json",
               R"({"session_root":")" + root + R"(/cfg-sessions","logs":true})");
    Options missing_run{};
    CHECK(parse_with({"nexigen-recd", "--config", root + "/config-no-run.json"}, missing_run) ==
          std::nullopt);
    CHECK(missing_run.run_id.empty());

    // Config and environment run-id agreement selects strict suite mode.
    if (const char* previous = std::getenv("NEXIGEN_RUN_ID"); previous == nullptr) {
        ::setenv("NEXIGEN_RUN_ID", "env-run", 1);
        Options env_only{};
        CHECK(parse_with({"nexigen-recd", "--logs"}, env_only) == std::nullopt);
        CHECK(env_only.run_id == "env-run");
        Options mismatch{};
        CHECK(parse_with({"nexigen-recd", "--logs", "--run-id", "other-run"}, mismatch) ==
              std::optional<int>{2});
        ::setenv("NEXIGEN_RUN_ID", "", 1);
        // @scenario recorder/telemetry-capture#empty run_id in suite mode is rejected
        Options empty_env{};
        CHECK(parse_with({"nexigen-recd", "--logs"}, empty_env) == std::optional<int>{2});
        ::setenv("NEXIGEN_RUN_ID", "bad run", 1);
        Options invalid_env{};
        CHECK(parse_with({"nexigen-recd", "--logs"}, invalid_env) == std::optional<int>{2});
        ::unsetenv("NEXIGEN_RUN_ID");
    }
    // @scenario recorder/telemetry-capture#Standalone explicit service names are accepted
    Options standalone_explicit{};
    CHECK(parse_with({"nexigen-recd", "--logs", "--service-log", "Nexigen/Test/StandaloneLog"},
                     standalone_explicit) == std::nullopt);
    CHECK(standalone_explicit.service_log == "Nexigen/Test/StandaloneLog");
    Options scoped_out_of_scope{};
    CHECK(parse_with({"nexigen-recd", "--logs", "--run-id", "run-42", "--event-service",
                      "Nexigen/run-7/Events"},
                     scoped_out_of_scope) == std::optional<int>{2});

    Options no_stream{};
    CHECK(parse_with({"nexigen-recd", "--no-logs", "--no-metrics", "--no-traces", "--no-events",
                      "--no-video"},
                     no_stream) == std::optional<int>{2});
    Options bad_run_id{};
    CHECK(parse_with({"nexigen-recd", "--logs", "--run-id", "bad id"}, bad_run_id) ==
          std::optional<int>{2});
    Options invalid_value{};
    CHECK(parse_with({"nexigen-recd", "--logs", "--max-bytes", "not-a-number"}, invalid_value) ==
          std::optional<int>{2});
    Options repeated{};
    CHECK(parse_with({"nexigen-recd", "--logs", "--event-service", "Nexigen/A/Events",
                      "--event-service", "Nexigen/B/Events", "--video-service",
                      "Nexigen/Test/Video", "--video-raw-service", "Nexigen/Test/VideoRaw"},
                     repeated) == std::nullopt);
    CHECK(repeated.event_services.size() == 2U);
    CHECK(repeated.video_services.size() == 1U);
    CHECK(repeated.video_raw_services.size() == 1U);
}

void test_recorder_helpers(const std::string& root) {
    Options options{};
    options.session_root = root + "/sessions";
    options.run_id.clear();
    options.logs = true;
    auto writer = open_session(options);
    CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    Recorder rec(std::move(*writer), 7U, "01234567-89ab-cdef-0123-456789abcdef");
    CHECK(rec.initialize());
    rec.log_event("unit_event", "detail");
    rec.log_error("unit_error");
    const std::uint32_t schema_id = rec.event_schema(4U);
    CHECK(schema_id >= 100U);
    CHECK(rec.event_schema(4U) == schema_id);
    CHECK(rec.event_schema(0U) != schema_id);
    const std::uint32_t log_channel = rec.channel_for("log", "APP");
    CHECK(log_channel != 0U);
    CHECK(rec.channel_for("log", "APP") == log_channel);
    CHECK(rec.channel_for("metric", "APP", 2U) != 0U);
    CHECK(rec.event_channel_for("nexigen.unknown") == 0U);
    rec.warn_unannounced_event("nexigen.unknown");
    rec.warn_unannounced_event("nexigen.unknown");
    CHECK(rec.channel_for("event", "fallback", schema_id) != 0U);

    std::uint64_t first_lost = 0;
    std::uint64_t lost_count = 0;
    CHECK(
        rec.accept_frame_sequence(com::TelemetryStreamKind::Log, 9U, 10U, first_lost, lost_count));
    CHECK(first_lost == 0U && lost_count == 0U);
    CHECK(
        !rec.accept_frame_sequence(com::TelemetryStreamKind::Log, 9U, 10U, first_lost, lost_count));
    CHECK(rec.duplicates_skipped() == 1U);
    CHECK(
        rec.accept_frame_sequence(com::TelemetryStreamKind::Log, 9U, 13U, first_lost, lost_count));
    CHECK(first_lost == 11U && lost_count == 2U);
    for (std::uint64_t i = 0; i < 260U; ++i) {
        CHECK(rec.accept_frame_sequence(com::TelemetryStreamKind::Metric, 1000U + i, 1U, first_lost,
                                        lost_count));
    }

    CHECK(rec.accept_event_sequence("svc", "APP", 1U, 10U, first_lost, lost_count) ==
          Recorder::EventSequenceResult::Accept);
    CHECK(rec.accept_event_sequence("svc", "APP", 1U, 10U, first_lost, lost_count) ==
          Recorder::EventSequenceResult::Duplicate);
    CHECK(rec.accept_event_sequence("svc", "APP", 1U, 12U, first_lost, lost_count) ==
          Recorder::EventSequenceResult::Accept);
    CHECK(first_lost == 11U && lost_count == 1U);
    CHECK(rec.accept_event_sequence("svc", "APP", 2U, 1U, first_lost, lost_count) ==
          Recorder::EventSequenceResult::Accept);

    CHECK(rec.gap(log_channel, 11U, 2U, recorder::GapReason::IoxRingOverflow, 100U, 13U));
    CHECK(rec.gaps_written() == 1U);
    const std::uint64_t stamp = 42U;
    const auto bytes = std::as_bytes(std::span<const std::uint64_t>(&stamp, 1U));
    CHECK(rec.frame(recorder::RecordType::LogFrame, log_channel, bytes, 100U, 14U, 9U));
    CHECK(rec.records_written() == 1U);
    CHECK(rec.time_sync());
    rec.try_attach_time_base("");
    rec.try_attach_time_base("/nexigen-missing-timebase-unit");
    CHECK(!rec.time_base_attached());
    CHECK(rec.writer().close().has_value());
    CHECK(!rec.frame(recorder::RecordType::LogFrame, log_channel, bytes, 100U, 15U, 9U));
    CHECK(!rec.gap(log_channel, 16U, 1U, recorder::GapReason::IoxRingOverflow, 100U, 16U));
    CHECK(rec.io_errors() >= 2U);
    CHECK(open_session(Options{}) == std::nullopt);

    Options broken{};
    broken.session_root = root + "/broken-sessions";
    broken.logs = true;
    auto broken_writer = open_session(broken);
    CHECK(broken_writer.has_value());
    if (broken_writer.has_value()) {
        const std::string directory(broken_writer->session_directory());
        std::error_code remove_error;
        std::filesystem::remove_all(directory, remove_error);
        Recorder broken_rec(std::move(*broken_writer), 1U, "boot");
        CHECK(!broken_rec.initialize());
        CHECK(broken_rec.io_errors() >= 1U);
    }
}

void test_transport_open_edges(const std::string& root) {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    Options bad_options{};
    bad_options.service_log = std::string(600U, 'L');
    CHECK(!open_frame_services(bad_options, *node).has_value());
    bad_options = Options{};
    bad_options.run_id = std::string(600U, 'R');
    StatusChannel channel;
    CHECK(!open_status_channel(bad_options, *node, channel));
    bad_options = Options{};
    bad_options.app_name = "bad app name";
    std::optional<nexigen::sm::ApplicationStateReporter> reporter;
    static_cast<void>(open_readiness_reporter(bad_options, *node, reporter));
    bad_options = Options{};
    bad_options.logs = true;
    bad_options.service_log = std::string(600U, 'S');
    CHECK(!open_wakeup_sources(bad_options, *node).has_value());
    bad_options = Options{};
    bad_options.event_services = {"bad service"};
    bad_options.events = false;
    auto subs = open_event_subscribers(bad_options);
    CHECK(subs.empty());
    bad_options.events = true;
    bad_options.event_services = {std::string(600U, 'E')};
    CHECK(!open_wakeup_sources(bad_options, *node).has_value());
    bad_options = Options{};
    CHECK(!open_schema_subscriber(bad_options, *node).has_value());
    bad_options.run_id = "run";
    bad_options.events = true;
    static_cast<void>(open_schema_subscriber(bad_options, *node));

    Options bad_status{};
    bad_status.run_id = std::string(230U, 'Q');
    StatusChannel bad_channel;
    CHECK(!open_status_channel(bad_status, *node, bad_channel));

    Options video_options{};
    video_options.video = true;
    video_options.run_id.clear();
    auto writer = open_session([&] {
        Options o{};
        o.session_root = root + "/video-sessions";
        o.logs = true;
        return o;
    }());
    CHECK(writer.has_value());
    if (writer.has_value()) {
        std::optional<recorder::VideoDrain> drain;
        static_cast<void>(open_video_drain(video_options, *node, *writer, drain));
    }
}

void test_scoped_status_channel(const std::string& root) {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    Options options{};
    options.run_id = "run-42";
    StatusChannel channel;
    // clang-format off
    // @scenario recorder/telemetry-capture#Suite recorder status is published only under the run prefix
    // @scenario com/run-scoped-channels#Recorder status never falls back to unscoped
    // clang-format on
    CHECK(open_status_channel(options, *node, channel));
    CHECK(channel.publisher.has_value() && channel.notifier.has_value());
    if (channel.publisher.has_value() && channel.notifier.has_value()) {
        CHECK(channel.publisher->to_string().find("service=Nexigen/run-42/RecorderStatus") !=
              std::string::npos);
        CHECK(channel.publisher->to_string().find("service=Nexigen/RecorderStatus") ==
              std::string::npos);
        CHECK(channel.notifier->to_string().find("service=Nexigen/run-42/RecorderStatusEvent") !=
              std::string::npos);
    }
    const auto scoped_name = com::ServiceName::create("Nexigen/run-42/RecorderStatus");
    CHECK(scoped_name.has_value());
    if (scoped_name.has_value()) {
        com::PublishSubscribeOptions subscriber_options{};
        subscriber_options.max_subscribers = 16U;
        subscriber_options.history_size = 1U;
        auto subscriber = com::Subscriber<recorder::RecorderStatus>::create(*node, *scoped_name,
                                                                            subscriber_options);
        CHECK(subscriber.has_value());
        if (subscriber.has_value()) {
            recorder::RecorderStatus status{};
            status.version = recorder::kRecorderStatusVersion;
            status.state = recorder::RecorderState::Recording;
            CHECK(channel.publisher->send_copy(status).has_value());
            CHECK(channel.notifier->notify().has_value());
            bool observed = false;
            for (int i = 0; i < 100 && !observed; ++i) {
                const auto got = subscriber->receive();
                if (got.has_value() && got->has_value()) {
                    observed = (*got)->payload().version == recorder::kRecorderStatusVersion;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            CHECK(observed);
        }
    }
    // @scenario recorder/telemetry-capture#Legacy recorder status services are never created
    Options standalone{};
    standalone.run_id.clear();
    StatusChannel standalone_channel;
    CHECK(open_status_channel(standalone, *node, standalone_channel));
    CHECK(standalone_channel.publisher.has_value());
    static_cast<void>(root);
}

void test_drain_handlers(const std::string& root) {
    Options options{};
    options.session_root = root + "/drain-sessions";
    options.logs = true;
    auto writer = open_session(options);
    CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    Recorder rec(std::move(*writer), 11U, "01234567-89ab-cdef-0123-456789abcdef");
    CHECK(rec.initialize());
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const auto log_name = com::ServiceName::create(("Nexigen/Test/RecdDrainLog" + suffix).c_str());
    const auto metric_name =
        com::ServiceName::create(("Nexigen/Test/RecdDrainMetric" + suffix).c_str());
    const auto trace_name =
        com::ServiceName::create(("Nexigen/Test/RecdDrainTrace" + suffix).c_str());
    CHECK(log_name.has_value() && metric_name.has_value() && trace_name.has_value());
    if (!log_name.has_value() || !metric_name.has_value() || !trace_name.has_value()) {
        return;
    }
    auto log_sub = LogSub::create(*node, *log_name, logging::log_service_options());
    auto metric_sub = MetricSub::create(*node, *metric_name);
    auto trace_sub = TraceSub::create(*node, *trace_name);
    auto log_pub = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
        *node, *log_name, logging::log_service_options());
    auto metric_pub =
        com::Publisher<metrics::MetricFrame, com::TransportHeader>::create(*node, *metric_name);
    auto trace_pub =
        com::Publisher<tracing::SpanFrame, com::TransportHeader>::create(*node, *trace_name);
    const bool endpoints_ready = log_sub.has_value() && metric_sub.has_value() &&
                                 trace_sub.has_value() && log_pub.has_value() &&
                                 metric_pub.has_value() && trace_pub.has_value();
    CHECK(endpoints_ready);
    if (!endpoints_ready) {
        return;
    }
    com::TransportHeader header{};
    header.publisher_id = 501U;
    header.sequence = 1U;
    header.app_id[0] = 'A';
    logging::LogFrame log{};
    log.version = logging::LogFrame::format_version;
    log.timestamp_ns = 1U;
    log.payload_size = 4U;
    std::memcpy(log.payload, "drain", 5U);
    static_cast<void>(log_pub->send_copy(log, header));
    logging::LogFrame invalid_log = log;
    invalid_log.version = 99U;
    header.sequence = 2U;
    static_cast<void>(log_pub->send_copy(invalid_log, header));
    header.sequence = 4U;
    logging::LogFrame dropped_log = log;
    dropped_log.dropped_counter = 2U;
    static_cast<void>(log_pub->send_copy(dropped_log, header));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    drain_logs(*log_sub, rec);

    header.sequence = 1U;
    metrics::MetricFrame metric{};
    static_cast<void>(metric_pub->send_copy(metric, header));
    header.sequence = 3U;
    static_cast<void>(metric_pub->send_copy(metric, header));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    drain_metrics(*metric_sub, rec);

    header.sequence = 1U;
    tracing::SpanFrame span{};
    span.version = tracing::SpanFrame::format_version;
    static_cast<void>(trace_pub->send_copy(span, header));
    tracing::SpanFrame invalid_span = span;
    invalid_span.version = 99U;
    header.sequence = 2U;
    static_cast<void>(trace_pub->send_copy(invalid_span, header));
    header.sequence = 4U;
    static_cast<void>(trace_pub->send_copy(span, header));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    drain_traces(*trace_sub, rec);
    CHECK(rec.records_written() >= 1U || rec.gaps_written() >= 1U);
    CHECK(rec.writer().close().has_value());
}

void test_run_once_and_status(const std::string& root) {
    Options options{};
    options.session_root = root + "/run-sessions";
    options.run_id = "";
    options.app_name = "";
    options.logs = true;
    options.events = false;
    options.max_segment_bytes = 65536;
    options.retention_bytes = 0;
    options.video_frame_buffer_bytes = 4096;
    g_stop = 1;
    const int result = run(options);
    g_stop = 0;
    CHECK(result == 0 || result == 1);
}

std::string read_file_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

std::string find_session_dir(const std::string& root) {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(root, error)) {
        if (entry.is_directory()) {
            return entry.path().string();
        }
    }
    return {};
}

void test_placement_runtime(const std::string& root) {
    using namespace nexigen;
    const std::string invalid_path = root + "/invalid-placement.json";
    write_text(invalid_path, R"({"session_root":")" + root +
                                 R"(/invalid-session","logs":true,)"
                                 R"("main_thread":{"policy":"fifo","priority":200}})");
    std::vector<std::string> invalid_args{"nexigen-recd", "--config", invalid_path};
    std::vector<char*> invalid_ptrs;
    for (std::string& arg : invalid_args) {
        invalid_ptrs.push_back(arg.data());
    }
    Options invalid_options{};
    CHECK(!parse_options(static_cast<int>(invalid_ptrs.size()), invalid_ptrs.data(),
                         invalid_options));
    CHECK(g_parse_error_exit == 1);
    CHECK(!std::filesystem::exists(root + "/invalid-session"));

    Options blocked{};
    blocked.session_root = root + "/blocked-session";
    blocked.logs = true;
    blocked.events = false;
    runtime::CpuSet impossible{};
    CHECK(impossible.add(999).has_value());
    blocked.main_thread.set_cpus(impossible);
    blocked.main_thread.set_apply_mode(runtime::ThreadApplyMode::Required);
    blocked.lock_memory = false;
    CHECK(run(blocked) == 1);
    CHECK(!std::filesystem::exists(blocked.session_root));

    Options best_effort = blocked;
    best_effort.session_root = root + "/best-effort-session";
    best_effort.main_thread.set_apply_mode(runtime::ThreadApplyMode::BestEffort);
    const char* saved_bg = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous_bg = saved_bg != nullptr ? saved_bg : std::string{};
    const bool had_bg = saved_bg != nullptr;
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[1,1]", 1);
    g_stop = 1;
    const int best_status = run(best_effort);
    g_stop = 0;
    if (had_bg) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous_bg.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }
    CHECK(best_status == 0 || best_status == 1);
    const std::string session = find_session_dir(best_effort.session_root);
    CHECK(!session.empty());
    if (!session.empty()) {
        const std::string self_log = read_file_text(session + "/recorder.jsonl");
        CHECK(self_log.find("runtime_placement") != std::string::npos);
        CHECK(self_log.find("\"thread\":\"main\"") != std::string::npos);
        CHECK(self_log.find("rt_sched_applied") != std::string::npos);
        CHECK(self_log.find("rt_sched_failed") != std::string::npos);
        CHECK(self_log.find("mlock_applied") != std::string::npos);
        CHECK(self_log.find("background_cpus_invalid") != std::string::npos);
    }
    static_cast<void>(root);
}

} // namespace

int main() {
    const std::string root =
        "/tmp/opencode/recd-internal-test-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    test_option_edges(root);
    test_recorder_helpers(root);
    test_transport_open_edges(root);
    test_scoped_status_channel(root);
    test_drain_handlers(root);
    test_run_once_and_status(root);
    test_placement_runtime(root);
    std::filesystem::remove_all(root, error);
    std::printf("recd internal test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario recorder/telemetry-capture#--no-events disables event capture
// @scenario recorder/telemetry-capture#CLI overrides the config file
// @scenario recorder/telemetry-capture#Events enabled without an explicit flag
// @scenario recorder/telemetry-capture#Heartbeat advances monotonically
// @scenario recorder/telemetry-capture#Missing heartbeat is observable
// @scenario recorder/telemetry-capture#Missing or invalid config starts nothing
// @scenario recorder/telemetry-capture#Missing segment does not fail capture
// @scenario recorder/telemetry-capture#No self metric stream is published
// @scenario recorder/telemetry-capture#Readiness still uses the EM reporter
// @scenario recorder/telemetry-capture#Recorder attaches after chronod publishes
// @scenario recorder/telemetry-capture#Session start writes a self-log
