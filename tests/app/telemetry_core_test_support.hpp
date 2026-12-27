// Shared harness, policies and fixtures for the split telemetry-core test TUs.
#pragma once

#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include "app_test_support.hpp"
#include <nexigen/app/detail/telemetry_core_impl.hpp>

#include <array>
#include <limits>
#include <set>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <fcntl.h>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metric_batch_snapshot.hpp>
#include <nexigen/metrics/metric_record.hpp>

namespace telemetry_core_test_support {

using nexigen::metrics::MetricKind;
using nexigen::metrics::MetricRecord;

[[nodiscard]] inline std::string read_source_file(std::string_view relative) {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream input{root / std::string(relative), std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

[[nodiscard]] inline bool source_contains_all(const std::string& source,
                                              std::initializer_list<std::string_view> tokens) {
    for (const std::string_view token : tokens) {
        if (source.find(token) == std::string::npos) {
            return false;
        }
    }
    return true;
}

/// @brief Policy recording the order of its emplacement hooks.
struct OrderingPolicy {
    using Logger = CaptureLogger;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static inline std::vector<std::string> calls{};

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        calls.push_back("logger");
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        calls.push_back("metrics_sink");
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        calls.push_back("trace_sink");
        out.emplace();
        return {};
    }
};

/// @brief Policy capturing the application name observed by each hook.
struct IdentityCapturePolicy {
    using Logger = CaptureLogger;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static inline std::string logger_name{};
    static inline std::string metrics_name{};
    static inline std::string trace_name{};

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity& identity) noexcept {
        logger_name = std::string(identity.app_name);
        out.emplace();
        return {};
    }
    static core::Status
    emplace_metrics_sink(std::optional<MetricsSink>& out, const metrics::Settings&,
                         const nexigen::app::TelemetryIdentity& identity) noexcept {
        metrics_name = std::string(identity.app_name);
        out.emplace();
        return {};
    }
    static core::Status
    emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                       const nexigen::app::TelemetryIdentity& identity) noexcept {
        trace_name = std::string(identity.app_name);
        out.emplace();
        return {};
    }
};

/// @brief Metric sink retaining the records of the last harvested batch.
struct CapturingMetricSink {
    static constexpr std::uint32_t capacity = 32U;
    static inline std::array<MetricRecord, capacity> records{};
    static inline std::uint32_t count{0U};

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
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
    [[nodiscard]] std::string to_string() const { return "CapturingMetricSink"; }
};

static_assert(metrics::concepts::MetricSink<CapturingMetricSink>);

struct CapturingMetricPolicy {
    using Logger = CaptureLogger;
    using MetricsSink = CapturingMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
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

/// @brief Logger counting its destruction.
struct TrackingLogger : CaptureLogger {
    static inline int destroyed{0};
    ~TrackingLogger() { ++destroyed; }
};

/// @brief Metric sink counting its destruction.
struct TrackingMetricSink : metrics::NullMetricSink {
    static inline int destroyed{0};
    ~TrackingMetricSink() { ++destroyed; }
};

/// @brief Trace sink counting its destruction.
struct TrackingTraceSink : tracing::NullTraceSink {
    static inline int destroyed{0};
    ~TrackingTraceSink() { ++destroyed; }
};

struct ComponentTrackingPolicy {
    using Logger = TrackingLogger;
    using MetricsSink = TrackingMetricSink;
    using TraceSink = TrackingTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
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

/// @brief Policy whose trace sink emplacement fails after logger and metrics exist.
struct RollbackTrackingPolicy {
    using Logger = TrackingLogger;
    using MetricsSink = TrackingMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>&, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
};

/// @brief Trace sink whose flush always fails (tracing quiescence logging).
struct FailingFlushTraceSink {
    [[nodiscard]] core::Status start() noexcept { return {}; }
    [[nodiscard]] core::Status on_event(const tracing::SpanRecord&) noexcept { return {}; }
    [[nodiscard]] core::Status flush() noexcept {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    void stop() noexcept {}
    [[nodiscard]] std::string to_string() const { return "FailingFlushTraceSink"; }
};

static_assert(tracing::concepts::TraceSink<FailingFlushTraceSink>);

/// @brief Policy toggling whether each emplace hook constructs its optional.
template <bool EmplaceLogger, bool EmplaceMetrics, bool EmplaceTrace,
          class TraceSinkType = tracing::NullTraceSink>
struct EmplaceEdgePolicy {
    using Logger = CaptureLogger;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = TraceSinkType;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        if constexpr (EmplaceLogger) {
            out.emplace();
        }
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        if constexpr (EmplaceMetrics) {
            out.emplace();
        }
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        if constexpr (EmplaceTrace) {
            out.emplace();
        }
        return {};
    }
};

using NoEmplaceLoggerPolicy = EmplaceEdgePolicy<false, true, true>;
using NoEmplaceMetricsPolicy = EmplaceEdgePolicy<true, false, true>;
using NoEmplaceTracePolicy = EmplaceEdgePolicy<true, true, false>;
using FailingFlushTracePolicy = EmplaceEdgePolicy<true, true, true, FailingFlushTraceSink>;

/// @brief Policy with a real file logger so the writer thread exists.
struct BackgroundPoolPolicy {
    using Logger = logging::FileLogger<128, 128, 32>;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;

    static core::Status
    emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                   const nexigen::app::TelemetryIdentity&,
                   const nexigen::runtime::CpuSet& background_cpus = {}) noexcept {
        logging::FileLogDraft config{};
        if (const core::Status mapped = logging::apply_to(settings, config); !mapped) {
            return mapped;
        }
        config.worker_thread.set_cpus(background_cpus);
        config.file.rotation.kind = logging::RotationSchedule::None;
        out.emplace();
        return out->initialize(config);
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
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

[[nodiscard]] inline std::vector<pid_t> task_ids() {
    std::vector<pid_t> ids;
    DIR* const directory = ::opendir("/proc/self/task");
    if (directory == nullptr) {
        return ids;
    }
    while (dirent* const entry = ::readdir(directory)) {
        const long parsed = std::strtol(entry->d_name, nullptr, 10);
        if (parsed > 0) {
            ids.push_back(static_cast<pid_t>(parsed));
        }
    }
    static_cast<void>(::closedir(directory));
    return ids;
}

[[nodiscard]] inline bool task_affinity_equals(pid_t tid, const cpu_set_t& expected) noexcept {
    cpu_set_t current;
    CPU_ZERO(&current);
    if (::sched_getaffinity(tid, sizeof(current), &current) != 0) {
        return false;
    }
    return CPU_EQUAL(&current, &expected) != 0;
}

/// @brief Count newly created threads whose affinity equals `expected`.
///
/// Polls `/proc/self/task` for up to `timeout_ms` so a just-created worker has
/// time to publish its affinity.
[[nodiscard]] inline std::size_t count_fresh_tasks_with_affinity(const std::vector<pid_t>& before,
                                                                 const cpu_set_t& expected,
                                                                 int timeout_ms = 3000) {
    std::size_t matched = 0;
    for (int spins = 0; spins < timeout_ms; ++spins) {
        const std::vector<pid_t> current = task_ids();
        matched = 0;
        for (const pid_t tid : current) {
            if (std::find(before.begin(), before.end(), tid) == before.end() &&
                task_affinity_equals(tid, expected)) {
                ++matched;
            }
        }
        if (matched >= 4U) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return matched;
}

/// @brief Count newly created threads using a specific scheduler policy.
///
/// Runs after the affinity wait, so the four background workers already exist.
[[nodiscard]] inline std::size_t count_fresh_tasks_with_scheduler(const std::vector<pid_t>& before,
                                                                  int policy) {
    std::size_t matched = 0;
    for (const pid_t tid : task_ids()) {
        if (std::find(before.begin(), before.end(), tid) == before.end() &&
            ::sched_getscheduler(tid) == policy) {
            ++matched;
        }
    }
    return matched;
}

/// @brief Read the signal-block mask (`SigBlk`) of one thread from procfs.
[[nodiscard]] inline std::optional<std::uint64_t> task_signal_block_mask(pid_t tid) {
    std::ifstream status("/proc/self/task/" + std::to_string(tid) + "/status");
    std::string line;
    while (std::getline(status, line)) {
        if (!line.starts_with("SigBlk:")) {
            continue;
        }
        const std::size_t offset = line.find_first_not_of(" \t", 7U);
        if (offset == std::string::npos) {
            return std::nullopt;
        }
        return static_cast<std::uint64_t>(std::strtoull(line.c_str() + offset, nullptr, 16));
    }
    return std::nullopt;
}

/// @brief Count fresh threads whose blocked mask contains every required bit.
[[nodiscard]] inline std::size_t count_fresh_tasks_blocking(const std::vector<pid_t>& before,
                                                            std::uint64_t required_mask,
                                                            int timeout_ms = 3000) {
    std::size_t matched = 0;
    for (int spins = 0; spins < timeout_ms; ++spins) {
        matched = 0;
        for (const pid_t tid : task_ids()) {
            if (std::find(before.begin(), before.end(), tid) != before.end()) {
                continue;
            }
            const std::optional<std::uint64_t> mask = task_signal_block_mask(tid);
            if (mask.has_value() && (*mask & required_mask) == required_mask) {
                ++matched;
            }
        }
        if (matched >= 4U) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return matched;
}

template <class... Optionals> [[nodiscard]] inline bool all_have_value(const Optionals&... values) {
    return (values.has_value() && ...);
}

[[nodiscard]] inline int count_log_lines(std::string_view needle) {
    int count = 0;
    for (const std::string& line : g_log_lines) {
        if (line.find(needle) != std::string::npos) {
            ++count;
        }
    }
    return count;
}

inline void check_post_shutdown_control_plane(auto& app, auto& metrics_provider,
                                              auto& tracer_provider) {
    // @scenario app/application#Control plane is closed after shutdown
    const auto late_meter = app.meter("late", "1.0");
    NX_CHECK(!late_meter.has_value() && late_meter.error() == core::ErrorCode::NotInitialized);
    const auto late_tracer = app.tracer_for("late");
    NX_CHECK(!late_tracer.has_value() && late_tracer.error() == core::ErrorCode::NotInitialized);
    const auto late_provider_meter = (*metrics_provider)->get_meter("late", "1.0");
    NX_CHECK(!late_provider_meter.has_value() &&
             late_provider_meter.error() == core::ErrorCode::NotInitialized);
    const auto late_collect = (*metrics_provider)->collect_now();
    NX_CHECK(!late_collect.has_value() && late_collect.error() == core::ErrorCode::NotInitialized);
    const auto late_flush = (*metrics_provider)->flush();
    NX_CHECK(!late_flush.has_value() && late_flush.error() == core::ErrorCode::NotInitialized);
    const auto late_provider_tracer = (*tracer_provider)->get_tracer("late");
    NX_CHECK(!late_provider_tracer.has_value() &&
             late_provider_tracer.error() == core::ErrorCode::NotInitialized);
    const auto late_tracer_flush = (*tracer_provider)->flush();
    NX_CHECK(!late_tracer_flush.has_value() &&
             late_tracer_flush.error() == core::ErrorCode::NotInitialized);
}

} // namespace telemetry_core_test_support

using namespace telemetry_core_test_support;

void test_infrastructure_lifecycle();
void test_infrastructure_failures();
void test_infrastructure_required_thread_rollback();
void test_infrastructure_signals();
void test_infrastructure_tick_allocation();
void test_watcher_empty_spec_inherits();
void test_watcher_required_failure();
void test_infrastructure_conflict();
void test_infrastructure_stop_and_mask();
void test_time_base_loss();
void test_infrastructure_handles_survive_shutdown();
void test_infrastructure_emplace_and_domain_edges();
void test_infrastructure_tracing_quiesce_failure();
void test_watcher_default_report_and_ignored_signal();
void test_infrastructure_bootstrap_write_failure();
void test_infrastructure_logs_quiesce_failures();
void test_infrastructure_logger_quiesced_last();
void test_infrastructure_bootstrap_diagnostics();
void test_infrastructure_logs_startup_failures();
void test_infrastructure_background_pool();
void test_infrastructure_initialization_order();
void test_infrastructure_diagnostics_binding();
void test_infrastructure_trace_failure_rollback();
void test_infrastructure_signal_mask_workers();
void test_infrastructure_chrono_handle_lifetime();
void test_infrastructure_factory_contract();
void test_infrastructure_allocation_failure_contract();
void test_infrastructure_component_lifetime();
void test_infrastructure_policy_identity();
void test_infrastructure_metric_creation();
void test_infrastructure_lifetime_documentation();
void test_application_lifecycle_example_source();
void test_cli_settings_example_source();
