// nexigen::app policy tests: ready-made infrastructure policies.
//
// Covers the COM-free policies, their diagnostics, FilePolicy path/capacity
// failures, a JSONL round trip, and NullPolicy's no-output behavior.

#include "app_test_support.hpp"

#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>
#include <nexigen/metrics/metric_batch_snapshot.hpp>
#include <nexigen/metrics/metric_record.hpp>
#include <nexigen/tracing/span_record.hpp>

namespace fs = std::filesystem;

// @scenario app/policies#COM policy is COM-gated
static_assert(app::TelemetryCorePolicy<app::policies::ConsolePolicy>);
static_assert(app::TelemetryCorePolicy<app::policies::FilePolicy>);
static_assert(app::TelemetryCorePolicy<app::policies::NullPolicy>);
// @scenario app/application#Stack construction is impossible
static_assert(!std::is_constructible_v<app::TelemetryCore<app::policies::ConsolePolicy>>,
              "TelemetryCore constructor must remain private to the factory");

namespace {

/// Logger without the binding hook: the policy contract must reject it.
struct NoBindLogger {};

struct NoBindPolicy {
    using Logger = NoBindLogger;
    using MetricsSink = nexigen::metrics::NullMetricSink;
    using TraceSink = nexigen::tracing::NullTraceSink;
    using Sink = nexigen::chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>&, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const nexigen::metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out,
                                           const nexigen::tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
};

// @scenario app/application#Policy types are validated at compile time
// @scenario app/policies#Invalid policy is rejected at compile time
static_assert(!app::TelemetryCorePolicy<NoBindPolicy>,
              "a logger without bind_meter must not satisfy the policy contract");

} // namespace

namespace {

const app::TelemetryIdentity& policy_identity() {
    static const app::TelemetryIdentity identity{"policy",
                                                 nexigen::core::AppId::from_literal("POL")};
    return identity;
}

std::string read_file(const fs::path& path) {
    std::ifstream in{path};
    return std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

fs::path find_file(const fs::path& root, std::string_view name) {
    std::error_code error;
    for (const auto& entry : fs::recursive_directory_iterator(root, error)) {
        if (error) {
            break;
        }
        if (entry.is_regular_file() && entry.path().filename() == name) {
            return entry.path();
        }
    }
    return {};
}

// @scenario app/compile-surface#Policy behavior and diagnostics are unchanged
void test_policy_diagnostics() {
    {
        app::policies::ConsolePolicy policy;
        // @scenario app/policies#Console policy diagnostics
        NX_CHECK(policy.to_string() == "ConsolePolicy()");
        NX_CHECK(std::format("{}", policy) == policy.to_string());
        nlohmann::json json = policy;
        NX_CHECK(json.at("type") == "ConsolePolicy");
        app::policies::ConsolePolicy restored;
        from_json(json, restored);
    }
    {
        app::policies::FilePolicy policy;
        // @scenario app/policies#File policy diagnostics
        NX_CHECK(policy.to_string() == "FilePolicy()");
        NX_CHECK(std::format("{}", policy) == policy.to_string());
        nlohmann::json json = policy;
        NX_CHECK(json.at("type") == "FilePolicy");
        app::policies::FilePolicy restored;
        from_json(json, restored);
    }
    {
        app::policies::NullPolicy policy;
        // @scenario app/policies#Null policy diagnostics
        NX_CHECK(policy.to_string() == "NullPolicy()");
        NX_CHECK(std::format("{}", policy) == policy.to_string());
        nlohmann::json json = policy;
        NX_CHECK(json.at("type") == "NullPolicy");
        app::policies::NullPolicy restored;
        from_json(json, restored);
    }
}

void test_console_policy_rejects_excess_capacity() {
    logging::Settings log_settings{};
    log_settings = log_settings.with_ring_capacity_set(true);
    log_settings =
        log_settings.with_options(log_settings.options().with_spsc_ring_buffer_capacity(1U << 20U));
    std::optional<app::policies::ConsolePolicy::Logger> logger;
    const core::Status status =
        app::policies::ConsolePolicy::emplace_logger(logger, log_settings, policy_identity());
    // @scenario app/policies#Console policy rejects excess capacities
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    // The policy may have emplaced the storage, but no worker may be running.
    if (logger.has_value()) {
        NX_CHECK(!logger->writer_started());
        NX_CHECK(logger->quiesce().has_value());
    }

    // A thread capacity above the instantiation is also rejected.
    logging::Settings too_many_threads{};
    too_many_threads = too_many_threads.with_max_threads_set(true);
    too_many_threads =
        too_many_threads.with_options(too_many_threads.options().with_max_producer_threads(
            static_cast<std::uint32_t>(app::policies::ConsolePolicy::Logger::max_threads() + 1U)));
    std::optional<app::policies::ConsolePolicy::Logger> threads;
    const core::Status thread_status =
        app::policies::ConsolePolicy::emplace_logger(threads, too_many_threads, policy_identity());
    NX_CHECK(!thread_status.has_value());
    NX_CHECK(thread_status.error() == core::ErrorCode::InvalidArgument);

    // A message capacity above the instantiation is also rejected.
    logging::Settings too_many_messages{};
    too_many_messages = too_many_messages.with_message_capacity_set(true);
    too_many_messages = too_many_messages.with_options(
        too_many_messages.options().with_message_capacity(static_cast<std::uint32_t>(
            app::policies::ConsolePolicy::Logger::message_capacity() + 1U)));
    std::optional<app::policies::ConsolePolicy::Logger> second;
    const core::Status message_status =
        app::policies::ConsolePolicy::emplace_logger(second, too_many_messages, policy_identity());
    NX_CHECK(!message_status.has_value());
    NX_CHECK(message_status.error() == core::ErrorCode::InvalidArgument);
}

void test_file_policy_rejects_invalid_settings() {
    const std::string root = unique_path("app-policy-file-invalid");
    fs::remove_all(root);

    // Missing file sink is rejected by logging::apply_to().
    logging::Settings empty_root{};
    std::optional<app::policies::FilePolicy::Logger> root_logger;
    const core::Status root_status =
        app::policies::FilePolicy::emplace_logger(root_logger, empty_root, policy_identity());
    NX_CHECK(!root_status.has_value());
    NX_CHECK(root_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(!root_logger.has_value());

    logging::Settings log_settings{};
    log_settings =
        log_settings.with_sinks(log_settings.sinks().with_file(logging::FileSinkSettings{root}));
    log_settings = log_settings.with_ring_capacity_set(true);
    log_settings =
        log_settings.with_options(log_settings.options().with_spsc_ring_buffer_capacity(1U << 20U));
    std::optional<app::policies::FilePolicy::Logger> logger;
    const core::Status capacity =
        app::policies::FilePolicy::emplace_logger(logger, log_settings, policy_identity());
    // @scenario app/policies#Logger capacity is checked
    NX_CHECK(!capacity.has_value());
    NX_CHECK(capacity.error() == core::ErrorCode::InvalidArgument);

    // The file policy uses the logger's actual message capacity.
    logging::Settings message_settings{};
    message_settings = message_settings.with_sinks(
        message_settings.sinks().with_file(logging::FileSinkSettings{root}));
    message_settings = message_settings.with_message_capacity_set(true);
    message_settings = message_settings.with_options(
        message_settings.options().with_message_capacity(static_cast<std::uint32_t>(
            app::policies::FilePolicy::Logger::message_capacity() + 1U)));
    std::optional<app::policies::FilePolicy::Logger> message_logger;
    const core::Status message_status = app::policies::FilePolicy::emplace_logger(
        message_logger, message_settings, policy_identity());
    // @scenario app/policies#File policy uses the logger's message capacity
    NX_CHECK(!message_status.has_value());
    NX_CHECK(message_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(!message_logger.has_value());

    // A valid sink but an overlong application identity is rejected by the
    // validated-config factory before the worker starts.
    {
        logging::Settings valid_file{};
        valid_file =
            valid_file.with_sinks(valid_file.sinks().with_file(logging::FileSinkSettings{root}));
        const std::string long_name(64U, 'a');
        const app::TelemetryIdentity long_identity{long_name,
                                                   nexigen::core::AppId::from_literal("POL")};
        std::optional<app::policies::FilePolicy::Logger> long_logger;
        const core::Status long_status =
            app::policies::FilePolicy::emplace_logger(long_logger, valid_file, long_identity);
        NX_CHECK(!long_status.has_value());
        NX_CHECK(long_status.error() == core::ErrorCode::InvalidArgument);
        if (long_logger.has_value()) {
            NX_CHECK(!long_logger->writer_started());
            NX_CHECK(long_logger->quiesce().has_value());
        }
    }

    metrics::Settings metrics_settings{};
    std::optional<app::policies::FilePolicy::MetricsSink> metric_sink;
    const core::Status metrics = app::policies::FilePolicy::emplace_metrics_sink(
        metric_sink, metrics_settings, policy_identity());
    NX_CHECK(!metrics.has_value());
    NX_CHECK(metrics.error() == core::ErrorCode::InvalidArgument);

    tracing::Settings tracing_settings{};
    std::optional<app::policies::FilePolicy::TraceSink> trace_sink;
    const core::Status traces = app::policies::FilePolicy::emplace_trace_sink(
        trace_sink, tracing_settings, policy_identity());
    // @scenario app/policies#Missing metric or trace path is rejected
    NX_CHECK(!traces.has_value());
    NX_CHECK(traces.error() == core::ErrorCode::InvalidArgument);

    // Only sinks.iceoryx2 is configured and sinks.file is absent: FilePolicy
    // reports the missing file configuration instead of reading iceoryx2 keys.
    logging::Settings iceoryx_log{};
    {
        auto iceoryx2 = iceoryx_log.sinks().com();
        iceoryx2.service_name = "Nexigen/custom/Log";
        iceoryx_log = iceoryx_log.with_sinks(iceoryx_log.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<app::policies::FilePolicy::Logger> iceoryx_logger;
    NX_CHECK(
        !app::policies::FilePolicy::emplace_logger(iceoryx_logger, iceoryx_log, policy_identity())
             .has_value());
    metrics::Settings iceoryx_metrics{};
    {
        auto iceoryx2 = iceoryx_metrics.sinks().com();
        iceoryx2.service_name = "Nexigen/custom/Metrics";
        iceoryx_metrics =
            iceoryx_metrics.with_sinks(iceoryx_metrics.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<app::policies::FilePolicy::MetricsSink> iceoryx_metric_sink;
    NX_CHECK(!app::policies::FilePolicy::emplace_metrics_sink(iceoryx_metric_sink, iceoryx_metrics,
                                                              policy_identity())
                  .has_value());
    tracing::Settings iceoryx_tracing{};
    {
        auto iceoryx2 = iceoryx_tracing.sinks().com();
        iceoryx2.service_name = "Nexigen/custom/Tracing";
        iceoryx_tracing =
            iceoryx_tracing.with_sinks(iceoryx_tracing.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<app::policies::FilePolicy::TraceSink> iceoryx_trace_sink;
    NX_CHECK(!app::policies::FilePolicy::emplace_trace_sink(iceoryx_trace_sink, iceoryx_tracing,
                                                            policy_identity())
                  .has_value());
    // @scenario app/policies#File policy does not read COM sink fields
    NX_CHECK(!iceoryx_logger.has_value() && !iceoryx_metric_sink.has_value() &&
             !iceoryx_trace_sink.has_value());
}

void test_file_policy_writes_three_streams() {
    const fs::path root = unique_path("app-policy-file");
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root, error);
    NX_CHECK(!error);

    logging::Settings log_settings{};
    log_settings = log_settings.with_sinks(
        log_settings.sinks().with_file(logging::FileSinkSettings{root.string()}));
    std::optional<app::policies::FilePolicy::Logger> logger;
    NX_CHECK(app::policies::FilePolicy::emplace_logger(logger, log_settings, policy_identity())
                 .has_value());
    NX_CHECK(logger.has_value());
    if (!logger.has_value()) {
        return;
    }
    logger->info("policy file record {}", 7);
    NX_CHECK(logger->flush().has_value());
    const fs::path log_file = find_file(root, "app.jsonl");
    NX_CHECK(!log_file.empty());
    const std::string log_text = read_file(log_file);
    // @scenario app/policies#Valid paths produce three JSONL streams
    NX_CHECK(log_text.find("policy file record 7") != std::string::npos);
    NX_CHECK(log_text.find("\"app\":\"policy\"") != std::string::npos);

    metrics::Settings metrics_settings{};
    {
        auto file = metrics_settings.sinks().file();
        file.path = (root / "metrics.jsonl").string();
        metrics_settings =
            metrics_settings.with_sinks(metrics_settings.sinks().with_file(std::move(file)));
    }
    std::optional<app::policies::FilePolicy::MetricsSink> metric_sink;
    NX_CHECK(app::policies::FilePolicy::emplace_metrics_sink(metric_sink, metrics_settings,
                                                             policy_identity())
                 .has_value());
    NX_CHECK(metric_sink.has_value());
    NX_CHECK(fs::exists(root / "metrics.jsonl"));
    if (metric_sink.has_value()) {
        metrics::MetricRecord metric{};
        metric.kind = metrics::MetricKind::Counter;
        metric.scalar.counter = 9;
        metrics::MetricBatchSnapshot batch{};
        batch.records = &metric;
        batch.record_count = 1;
        batch.record_capacity = 1;
        NX_CHECK(metric_sink->on_event(batch).has_value());
        NX_CHECK(metric_sink->flush().has_value());
        const std::string metric_text = read_file(root / "metrics.jsonl");
        NX_CHECK(metric_text.find("\"app\":\"policy\"") != std::string::npos);
    }

    tracing::Settings tracing_settings{};
    {
        auto file = tracing_settings.sinks().file();
        file.path = (root / "traces.jsonl").string();
        tracing_settings =
            tracing_settings.with_sinks(tracing_settings.sinks().with_file(std::move(file)));
    }
    std::optional<app::policies::FilePolicy::TraceSink> trace_sink;
    NX_CHECK(app::policies::FilePolicy::emplace_trace_sink(trace_sink, tracing_settings,
                                                           policy_identity())
                 .has_value());
    NX_CHECK(trace_sink.has_value());
    if (trace_sink.has_value()) {
        NX_CHECK(trace_sink->start().has_value());
        NX_CHECK(fs::exists(root / "traces.jsonl"));
        tracing::SpanRecord span{};
        span.kind = tracing::SpanKind::Internal;
        span.status = tracing::SpanStatus::Unset;
        span.start = *chrono::Timestamp::now();
        span.end = span.start;
        span.file_name = "policies_test.cpp";
        span.function_name = "test_file_policy_writes_three_streams";
        span.line = 1;
        std::snprintf(span.name, sizeof(span.name), "file span");
        NX_CHECK(trace_sink->on_event(span).has_value());
        NX_CHECK(trace_sink->flush().has_value());
        const std::string trace_text = read_file(root / "traces.jsonl");
        NX_CHECK(trace_text.find("file span") != std::string::npos);
        NX_CHECK(trace_text.find("\"app\":\"policy\"") != std::string::npos);
    }

    fs::remove_all(root, error);
}

void test_null_policy_has_no_output() {
    std::fflush(stdout); // flush earlier suite output before redirecting
    int pipe_fds[2]{};
    NX_CHECK(::pipe(pipe_fds) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(pipe_fds[1], STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(pipe_fds[1]));

    logging::Settings log_settings{};
    metrics::Settings metrics_settings{};
    tracing::Settings tracing_settings{};
    std::optional<app::policies::NullPolicy::Logger> logger;
    std::optional<app::policies::NullPolicy::MetricsSink> metric_sink;
    std::optional<app::policies::NullPolicy::TraceSink> trace_sink;
    const bool logger_ok =
        app::policies::NullPolicy::emplace_logger(logger, log_settings, policy_identity())
            .has_value();
    const bool metrics_ok = app::policies::NullPolicy::emplace_metrics_sink(
                                metric_sink, metrics_settings, policy_identity())
                                .has_value();
    const bool traces_ok = app::policies::NullPolicy::emplace_trace_sink(
                               trace_sink, tracing_settings, policy_identity())
                               .has_value();
    if (logger.has_value()) {
        logger->info("this must not be written");
        static_cast<void>(logger->flush());
    }
    if (metric_sink.has_value()) {
        metrics::MetricRecord metric{};
        metric.kind = metrics::MetricKind::Counter;
        metric.scalar.counter = 5;
        metrics::MetricBatchSnapshot batch{};
        batch.records = &metric;
        batch.record_count = 1;
        batch.record_capacity = 1;
        NX_CHECK(metric_sink->on_event(batch).has_value());
        static_cast<void>(metric_sink->flush());
    }
    if (trace_sink.has_value()) {
        tracing::SpanRecord span{};
        span.kind = tracing::SpanKind::Internal;
        span.status = tracing::SpanStatus::Unset;
        span.start = *chrono::Timestamp::now();
        span.end = span.start;
        span.file_name = "policies_test.cpp";
        span.function_name = "test_null_policy_has_no_output";
        span.line = 1;
        std::snprintf(span.name, sizeof(span.name), "null span");
        NX_CHECK(trace_sink->on_event(span).has_value());
        static_cast<void>(trace_sink->flush());
    }
    std::fflush(stdout);

    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(saved_out));

    char buffer[64]{};
    const ssize_t bytes = ::read(pipe_fds[0], buffer, sizeof(buffer));
    NX_CHECK(bytes == 0);
    static_cast<void>(::close(pipe_fds[0]));

    // @scenario app/policies#Every record is accepted and discarded
    NX_CHECK(logger_ok);
    NX_CHECK(metrics_ok);
    NX_CHECK(traces_ok);
}

void test_console_policy_delivery() {
    std::fflush(stdout);
    int pipe_fds[2]{};
    NX_CHECK(::pipe(pipe_fds) == 0);
    if (pipe_fds[0] < 0) {
        return;
    }
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(pipe_fds[1], STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(pipe_fds[1]));

    std::atomic<bool> console_ok{true};
    std::thread console_producer([&console_ok] {
        logging::Settings log_settings{};
        std::optional<app::policies::ConsolePolicy::Logger> logger;
        if (!app::policies::ConsolePolicy::emplace_logger(logger, log_settings, policy_identity())
                 .has_value() ||
            !logger.has_value()) {
            console_ok.store(false);
            return;
        }
        logger->info("console policy marker {}", 7);
        if (!logger->flush().has_value() || !logger->quiesce().has_value()) {
            console_ok.store(false);
        }
    });
    console_producer.join();
    NX_CHECK(console_ok.load());
    std::optional<app::policies::ConsolePolicy::MetricsSink> metric_sink;
    NX_CHECK(app::policies::ConsolePolicy::emplace_metrics_sink(metric_sink, metrics::Settings{},
                                                                policy_identity())
                 .has_value());
    if (metric_sink.has_value()) {
        metrics::MetricRecord record{};
        record.kind = metrics::MetricKind::Counter;
        record.scalar.counter = 3;
        std::snprintf(record.identity.meter_name, sizeof(record.identity.meter_name),
                      "console.policy");
        std::snprintf(record.identity.meter_version, sizeof(record.identity.meter_version), "1");
        std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "counter");
        metrics::MetricBatchSnapshot batch{};
        batch.records = &record;
        batch.record_count = 1;
        batch.record_capacity = 1;
        NX_CHECK(metric_sink->on_event(batch).has_value());
        NX_CHECK(metric_sink->flush().has_value());
    }
    std::optional<app::policies::ConsolePolicy::TraceSink> trace_sink;
    NX_CHECK(app::policies::ConsolePolicy::emplace_trace_sink(trace_sink, tracing::Settings{},
                                                              policy_identity())
                 .has_value());
    if (trace_sink.has_value()) {
        NX_CHECK(trace_sink->start().has_value());
        tracing::SpanRecord span{};
        span.kind = tracing::SpanKind::Internal;
        span.status = tracing::SpanStatus::Unset;
        span.start = *chrono::Timestamp::now();
        span.end = span.start;
        span.file_name = "policies_test.cpp";
        span.function_name = "test_console_policy_delivery";
        span.line = 1;
        std::snprintf(span.name, sizeof(span.name), "console span");
        NX_CHECK(trace_sink->on_event(span).has_value());
        NX_CHECK(trace_sink->flush().has_value());
    }
    std::fflush(stdout);
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(saved_out));

    std::string captured;
    char buffer[256]{};
    for (;;) {
        const ssize_t n = ::read(pipe_fds[0], buffer, sizeof buffer);
        if (n <= 0) {
            break;
        }
        captured.append(buffer, static_cast<std::size_t>(n));
    }
    static_cast<void>(::close(pipe_fds[0]));
    // @scenario app/policies#Logs go through the console logger
    NX_CHECK(captured.find("console policy marker 7") != std::string::npos);
    // @scenario app/policies#Metrics and spans use console sinks
    NX_CHECK(captured.find("console.policy/1 counter Counter value=3") != std::string::npos);
    NX_CHECK(captured.find("console span") != std::string::npos);
}

struct ColdPathCountingPolicy {
    using Logger = logging::NullLogger;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;
    static inline int logger_hooks{0};
    static inline int metrics_hooks{0};
    static inline int trace_hooks{0};

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const app::TelemetryIdentity&) noexcept {
        ++logger_hooks;
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const app::TelemetryIdentity&) noexcept {
        ++metrics_hooks;
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const app::TelemetryIdentity&) noexcept {
        ++trace_hooks;
        out.emplace();
        return {};
    }
};

void test_policy_hooks_run_only_on_cold_path() {
    ColdPathCountingPolicy::logger_hooks = 0;
    ColdPathCountingPolicy::metrics_hooks = 0;
    ColdPathCountingPolicy::trace_hooks = 0;
    auto infra = make_test_infra<ColdPathCountingPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        return;
    }
    NX_CHECK(infra->initialize(test_settings()).has_value());
    const int hooks_after_init = ColdPathCountingPolicy::logger_hooks +
                                 ColdPathCountingPolicy::metrics_hooks +
                                 ColdPathCountingPolicy::trace_hooks;
    NX_CHECK(hooks_after_init == 3);
    int ticks = 0;
    [[maybe_unused]] const std::size_t before = ::mallinfo2().uordblks;
    const app::StopReason reason = infra->run([&] {
        ++ticks;
        if (ticks == 100) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    [[maybe_unused]] const std::size_t after = ::mallinfo2().uordblks;
    // @scenario app/policies#Hooks run only on the cold path
    NX_CHECK(reason == app::StopReason::Requested);
    NX_CHECK(ColdPathCountingPolicy::logger_hooks == 1);
    NX_CHECK(ColdPathCountingPolicy::metrics_hooks == 1);
    NX_CHECK(ColdPathCountingPolicy::trace_hooks == 1);
#ifndef NX_SANITIZER_BUILD
    NX_CHECK(after == before);
#endif
    NX_CHECK(infra->shutdown().has_value());
}

} // namespace

void run_app_policies_suites() {
    run_suite("policy_diagnostics", test_policy_diagnostics);
    run_suite("console_policy_invalid", test_console_policy_rejects_excess_capacity);
    run_suite("console_policy_delivery", test_console_policy_delivery);
    run_suite("file_policy_invalid", test_file_policy_rejects_invalid_settings);
    run_suite("file_policy_streams", test_file_policy_writes_three_streams);
    run_suite("null_policy_no_output", test_null_policy_has_no_output);
    run_suite("policy_hooks_cold_path", test_policy_hooks_run_only_on_cold_path);
}
