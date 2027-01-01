// nexigen::app — logger self-metrics binding after the provider starts (change
// wire-logging-suppression; spec app/application).
#include "app_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include <nexigen/logging/composite_logger.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/null_logger.hpp>

namespace {

using nexigen::metrics::MetricKind;
using nexigen::metrics::MetricRecord;

/// @brief Fixed-buffer metric sink; keeps the last harvested batch.
struct RecordingSink {
    static constexpr std::uint32_t capacity = 64U;
    static inline std::array<MetricRecord, capacity> records{};
    static inline std::uint32_t count{0U};

    [[nodiscard]] core::Status
    on_event(const nexigen::metrics::MetricBatchSnapshot& batch) noexcept {
        count = 0U;
        if (batch.records == nullptr) {
            return {};
        }
        const std::uint32_t copied = std::min(batch.record_count, capacity);
        for (std::uint32_t i = 0U; i < copied; ++i) {
            records[i] = batch.records[i];
        }
        count = copied;
        return {};
    }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    [[nodiscard]] std::string to_string() const { return "RecordingSink"; }
};

static_assert(nexigen::metrics::concepts::MetricSink<RecordingSink>);

/// @brief Logger member whose meter binding always rejects.
struct RejectingBindLogger : logging::NullLogger {
    /// @brief Reject every meter binding with `InvalidArgument`.
    /// @tparam Meter Meter type; ignored.
    /// @return `InvalidArgument`.
    template <class Meter> [[nodiscard]] core::Status bind_meter(Meter*) noexcept {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
};

static_assert(logging::concepts::Logger<RejectingBindLogger>);

/// @brief Policy whose composite logger rejects the startup meter binding.
struct RejectingCompositePolicy {
    using Logger = logging::CompositeLogger<logging::NullLogger, RejectingBindLogger>;
    using MetricsSink = RecordingSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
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

static_assert(app::TelemetryCorePolicy<RejectingCompositePolicy>);

/// @brief Policy with a real logger (so `bind_meter` creates counters) and a
/// recording metric sink.
struct SelfMetricsPolicy {
    using Logger = logging::ConsoleLogger<128, 128, 32, nexigen::metrics::Meter>;
    using MetricsSink = RecordingSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const logging::Settings& settings,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        logging::ConsoleLogDraft cfg{};
        const core::Status applied = logging::apply_to(settings, cfg);
        if (!applied) {
            return applied;
        }
        out.emplace();
        return out->initialize(cfg);
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const nexigen::metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
};

/// @brief Find one record by meter and metric name.
/// @param meter Meter name.
/// @param name Metric name.
/// @return Record, or `nullptr`.
const MetricRecord* find_record(std::string_view meter, std::string_view name) noexcept {
    for (std::uint32_t i = 0U; i < RecordingSink::count; ++i) {
        const MetricRecord& record = RecordingSink::records[i];
        if (nexigen::metrics::detail::view_name(record.identity.meter_name) == meter &&
            nexigen::metrics::detail::view_name(record.identity.metric_name) == name) {
            return &record;
        }
    }
    return nullptr;
}

void test_logger_self_metrics_are_harvested() {
    auto app = make_test_infra<SelfMetricsPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    NX_CHECK(app->logger().has_value());
    if (!app->logger().has_value()) {
        return;
    }
    (*app->logger())->info("self metrics line");
    NX_CHECK(app->metrics().has_value());
    NX_CHECK((*app->metrics())->collect_now().has_value());

    const MetricRecord* accepted = find_record("logging", "accepted");
    // @scenario app/application#Harvest contains the logger counters
    NX_CHECK(accepted != nullptr);
    if (accepted != nullptr) {
        NX_CHECK(accepted->kind == MetricKind::Counter);
        NX_CHECK(accepted->concurrency == nexigen::metrics::ConcurrencyPolicy::MultiThreaded);
        NX_CHECK(accepted->scalar.counter >= 1U);
    }
    NX_CHECK(find_record("logging", "dropped.rate_limited") != nullptr);
    NX_CHECK(find_record("logging", "dropped.buffer_full") != nullptr);
    NX_CHECK(find_record("logging", "dropped.slot_exhausted") != nullptr);
    NX_CHECK(find_record("logging", "suppressed_repeat_total") != nullptr);
    NX_CHECK(find_record("logging", "suppressed_rate_total") != nullptr);
    NX_CHECK(app->shutdown().has_value());
}

/// @brief Policy whose logger emits one record before the meter is bound.
struct PreBindPolicy {
    using Logger = logging::ConsoleLogger<128, 128, 32, nexigen::metrics::Meter>;
    using MetricsSink = RecordingSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const logging::Settings& settings,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        logging::ConsoleLogDraft cfg{};
        const core::Status applied = logging::apply_to(settings, cfg);
        if (!applied) {
            return applied;
        }
        cfg.policy.initial_level = core::LogLevel::Warning;
        out.emplace();
        const core::Status initialized = out->initialize(cfg);
        if (!initialized) {
            return initialized;
        }
        out->warning("before bind record"); // no meter yet: must stay uncounted
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const nexigen::metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
};

void test_records_before_binding_are_uncounted() {
    auto app = make_test_infra<PreBindPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings = settings.with_logging(settings.logging().with_options(
        settings.logging().options().with_initial_log_level(core::LogLevel::Warning)));
    NX_CHECK(app->initialize(settings).has_value());
    NX_CHECK(app->logger().has_value());
    if (!app->logger().has_value() || !app->metrics().has_value()) {
        return;
    }
    (*app->logger())->warning("after bind record");
    NX_CHECK((*app->metrics())->collect_now().has_value());
    const MetricRecord* accepted = find_record("logging", "accepted");
    // @scenario app/application#Records before binding are not counted
    NX_CHECK(accepted != nullptr);
    if (accepted != nullptr) {
        NX_CHECK(accepted->scalar.counter == 1U);
    }
    NX_CHECK(app->shutdown().has_value());
}

void test_counter_capacity_failure_rolls_back() {
    auto app = make_test_infra<SelfMetricsPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings = settings.with_metrics(
        settings.metrics().with_options(settings.metrics().options().with_capacity(
            settings.metrics().options().capacity().with_max_counters(0U))));
    // @scenario app/application#Logger counter capacity failure fails startup
    const core::Status started = app->initialize(settings);
    NX_CHECK(!started.has_value());
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
}

void test_rejection_surfaces_at_startup() {
    auto app = make_test_infra<RejectingCompositePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    const core::Status started = app->initialize(test_settings());
    // @scenario logging/composite-logger#Rejection surfaces at startup
    NX_CHECK(!started.has_value());
    if (!started.has_value()) {
        NX_CHECK(started.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
}

void test_direct_logger_without_meter() {
    const std::string directory = unique_path("app-direct-logger");
    make_dir(directory);
    logging::FileLogDraft config{};
    config.base_dir = directory;
    config.file_name = "app.jsonl";
    config.file.rotation.kind = logging::RotationSchedule::None;
    // @scenario app/application#Direct logger construction without a meter still works
    std::atomic<bool> ok{true};
    std::thread producer{[&] {
        logging::FileLogger<> logger{};
        ok = logger.initialize(config).has_value();
        for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ok = ok && logger.writer_started();
        logger.info("direct logger record {}", 7);
        ok = ok && logger.flush().has_value();
        ok = ok && logger.quiesce().has_value();
    }};
    producer.join();
    NX_CHECK(ok.load());
    std::ifstream input{directory + "/app.jsonl", std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    NX_CHECK(text.find("direct logger record 7") != std::string::npos);
    static_cast<void>(std::remove((directory + "/app.jsonl").c_str()));
    static_cast<void>(::rmdir(directory.c_str()));
}

} // namespace

void suite_logging_self_metrics() {
    run_suite("logging_self_metrics", test_logger_self_metrics_are_harvested);
    run_suite("logging_counter_capacity", test_counter_capacity_failure_rolls_back);
    run_suite("logging_pre_bind", test_records_before_binding_are_uncounted);
    run_suite("logging_bind_rejection", test_rejection_surfaces_at_startup);
    run_suite("logging_direct_no_meter", test_direct_logger_without_meter);
}
