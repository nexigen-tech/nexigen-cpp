// Split from app_test.cpp: nexigen::app TelemetryCore lifecycle and signal handling.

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

namespace {

using nexigen::metrics::MetricKind;
using nexigen::metrics::MetricRecord;

[[nodiscard]] std::string read_source_file(std::string_view relative) {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream input{root / std::string(relative), std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

[[nodiscard]] bool source_contains_all(const std::string& source,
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
        logging::FileLoggerConfig config{};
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

[[nodiscard]] std::vector<pid_t> task_ids() {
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

[[nodiscard]] bool task_affinity_equals(pid_t tid, const cpu_set_t& expected) noexcept {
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
[[nodiscard]] std::size_t count_fresh_tasks_with_affinity(const std::vector<pid_t>& before,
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
[[nodiscard]] std::size_t count_fresh_tasks_with_scheduler(const std::vector<pid_t>& before,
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
[[nodiscard]] std::optional<std::uint64_t> task_signal_block_mask(pid_t tid) {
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
[[nodiscard]] std::size_t count_fresh_tasks_blocking(const std::vector<pid_t>& before,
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

template <class... Optionals> [[nodiscard]] bool all_have_value(const Optionals&... values) {
    return (values.has_value() && ...);
}

[[nodiscard]] int count_log_lines(std::string_view needle) {
    int count = 0;
    for (const std::string& line : g_log_lines) {
        if (line.find(needle) != std::string::npos) {
            ++count;
        }
    }
    return count;
}

void check_post_shutdown_control_plane(auto& app, auto& metrics_provider, auto& tracer_provider) {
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

} // namespace

void test_infrastructure_lifecycle() {
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }

    // @scenario app/application#Factory access before initialization is rejected
    NX_CHECK(!app->meter("sim", "1.0").has_value());
    NX_CHECK(app->meter("sim", "1.0").error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer_for("sim").has_value());
    NX_CHECK(app->tracer_for("sim").error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
    NX_CHECK(app->metrics().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer().has_value());
    NX_CHECK(app->tracer().error() == core::ErrorCode::NotInitialized);

    // @scenario app/application#Repeated initialization is idempotent
    NX_CHECK(app->initialize(test_settings()).has_value());
    NX_CHECK(app->initialize(test_settings()).has_value()); // idempotent

    g_log_lines.clear();
    (*app->logger())->info("lifecycle record");
    NX_CHECK(g_log_lines.size() == 1U);

    const auto base_now = chrono::Timestamp::now();
    NX_CHECK(base_now.has_value());
    if (base_now) {
        NX_CHECK(app->chrono().on_tick(base_now->nanoseconds()) != chrono::ClientState::Lost);
    }

    const auto meter = app->meter("sim", "1.0");
    NX_CHECK(meter.has_value());
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    (*counter)->inc();
    (*counter)->inc();
    NX_CHECK((*counter)->read() == 2ULL);

    const auto tracer = app->tracer_for("sim.control");
    NX_CHECK(tracer.has_value());
    {
        auto span = (*tracer)->start_span("tick", tracing::SpanKind::Internal);
        NX_CHECK(span.set_attribute("n", 1));
    }

    int ticks = 0;
    // @scenario app/application#Host can request a stop
    const app::StopReason reason = app->run([&] {
        ++ticks;
        if (ticks == 3) {
            app->request_stop(app::StopReason::Requested);
        }
    });
    NX_CHECK(reason == app::StopReason::Requested);
    NX_CHECK(ticks == 3);

    NX_CHECK(app->shutdown().has_value());
    // @scenario app/application#Double shutdown is harmless
    NX_CHECK(app->shutdown().has_value()); // idempotent
    // @scenario app/application#Shutdown reason is logged once
    NX_CHECK(count_log_lines("shutdown reason: requested") == 1);
    NX_CHECK(!app->meter("x", "1").has_value());
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
    NX_CHECK(app->metrics().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer().has_value());
    NX_CHECK(app->tracer().error() == core::ErrorCode::NotInitialized);
}

void test_infrastructure_failures() {
    auto bool_app = make_test_infra<TestPolicy>();
    NX_CHECK(bool_app != nullptr);
    if (bool_app) {
        NX_CHECK(bool_app->initialize(test_settings()).has_value());
        NX_CHECK(bool_app->run([] { return false; }) == app::StopReason::Requested);
        NX_CHECK(bool_app->shutdown().has_value());
    }

    auto fail_logger = make_test_infra<FailLoggerPolicy>();
    NX_CHECK(fail_logger != nullptr);
    if (fail_logger) {
        NX_CHECK(!fail_logger->initialize(test_settings()).has_value());
        NX_CHECK(fail_logger->shutdown().has_value());
    }
    auto fail_metrics = make_test_infra<FailMetricsPolicy>();
    NX_CHECK(fail_metrics != nullptr);
    if (fail_metrics) {
        NX_CHECK(!fail_metrics->initialize(test_settings()).has_value());
        NX_CHECK(fail_metrics->shutdown().has_value());
    }
    auto fail_trace = make_test_infra<FailTracePolicy>();
    NX_CHECK(fail_trace != nullptr);
    if (fail_trace) {
        NX_CHECK(!fail_trace->initialize(test_settings()).has_value());
        NX_CHECK(fail_trace->shutdown().has_value());
    }
    auto missing_base = make_test_infra<TestPolicy>();
    NX_CHECK(missing_base != nullptr);
    if (missing_base) {
        app::Settings settings{};
        settings.chrono.segment_name = "/nexigen-timebase-does-not-exist";
        NX_CHECK(!missing_base->initialize(settings).has_value());
        NX_CHECK(missing_base->shutdown().has_value());
    }
    auto flush_fail = make_test_infra<FlushFailPolicy>();
    NX_CHECK(flush_fail != nullptr);
    if (flush_fail) {
        NX_CHECK(flush_fail->initialize(test_settings()).has_value());
        const core::Status status = flush_fail->shutdown();
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
    }
}

std::atomic<int> g_affinity_failures{0};

void test_infrastructure_required_thread_rollback() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < 64 && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);

    // Background placement is affinity-only and best-effort. A rejected
    // affinity call on every background thread must not roll back a valid
    // initialization, and shutdown stays idempotent.
    auto infra = make_test_infra<RtPolicy>();
    NX_CHECK(infra != nullptr);
    if (infra) {
        app::Settings settings = test_settings();
        settings.app_name = "rt-test";
        settings.logging.sinks.file = logging::FileSinkSettings{"/tmp/opencode/app-rt-logs"};
        settings.metrics.options.collect_interval = std::chrono::nanoseconds{1'000'000};
        settings.background_cpus =
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu);
        g_affinity_failures.store(0, std::memory_order_relaxed);
        auto fail_affinity = [](nexigen::core::fault_injection::FaultPoint point) noexcept {
            if (point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity) {
                g_affinity_failures.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
            return false;
        };
        nexigen::core::fault_injection::set_fault_hook(fail_affinity);
        // @scenario app/application#Best-effort partial application does not trigger rollback
        NX_CHECK(infra->initialize(settings).has_value());
        NX_CHECK(g_affinity_failures.load(std::memory_order_relaxed) > 0);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(infra->shutdown().has_value());
        NX_CHECK(infra->shutdown().has_value()); // idempotent
    }
#else
    std::printf("infrastructure_required_thread_rollback: fault injection disabled; skipped\n");
#endif
}

void test_infrastructure_signals() {
    auto int_app = make_test_infra<TestPolicy>();
    NX_CHECK(int_app != nullptr);
    if (!int_app) {
        return;
    }
    NX_CHECK(int_app->initialize(test_settings()).has_value());
    g_log_lines.clear();
    std::atomic<bool> running{false};
    std::jthread raiser{[&running] {
        while (!running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGINT));
    }};
    const app::StopReason reason = int_app->run([&running] {
        running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    // @scenario app/application#Signal stops the loop
    NX_CHECK(reason == app::StopReason::Sigint);
    // @scenario app/application#Signals cannot terminate the process abruptly
    NX_CHECK(int_app->shutdown().has_value());
    raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sigint (2)") == 1);

    auto term_app = make_test_infra<TestPolicy>();
    NX_CHECK(term_app != nullptr);
    if (!term_app) {
        return;
    }
    NX_CHECK(term_app->initialize(test_settings()).has_value());
    std::atomic<bool> term_running{false};
    std::jthread term_raiser{[&term_running] {
        while (!term_running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const app::StopReason term_reason = term_app->run([&term_running] {
        term_running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    NX_CHECK(term_reason == app::StopReason::Sigterm);
    NX_CHECK(term_app->shutdown().has_value());
    term_raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sigterm (15)") == 1);

    auto hup_app = make_test_infra<TestPolicy>();
    NX_CHECK(hup_app != nullptr);
    if (!hup_app) {
        return;
    }
    NX_CHECK(hup_app->initialize(test_settings()).has_value());
    g_log_lines.clear();
    std::atomic<bool> hup_running{false};
    std::jthread hup_raiser{[&hup_running] {
        while (!hup_running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGHUP));
    }};
    const app::StopReason hup_reason = hup_app->run([&hup_running] {
        hup_running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    // @scenario app/application#SIGHUP cannot terminate the process abruptly
    NX_CHECK(hup_reason == app::StopReason::Sighup);
    NX_CHECK(hup_app->shutdown().has_value());
    hup_raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sighup (1)") == 1);
}

void test_infrastructure_tick_allocation() {
    auto infra = make_test_infra<TestPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        return;
    }
    const std::string core_header = read_source_file("include/nexigen/app/telemetry_core.hpp");
    const std::string core_source = read_source_file("src/app/telemetry_core.cpp");
    NX_CHECK(core_header.find("parse_command_line") == std::string::npos);
    NX_CHECK(core_header.find("make_app_settings_paths") == std::string::npos);
    NX_CHECK(core_source.find("parse_command_line") == std::string::npos);
    NX_CHECK(core_source.find("make_app_settings_paths") == std::string::npos);
    NX_CHECK(infra->initialize(test_settings()).has_value());
    int ticks = 0;
    [[maybe_unused]] const std::size_t before = ::mallinfo2().uordblks;
    const app::StopReason reason = infra->run([&] {
        ++ticks;
        if (ticks == 1000) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    [[maybe_unused]] const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(reason == app::StopReason::Requested);
#ifndef NX_SANITIZER_BUILD
    // @scenario app/command-line#Tick path is unaffected
    NX_CHECK(after == before);
#endif
    NX_CHECK(infra->shutdown().has_value());
}

void test_watcher_empty_spec_inherits() {
    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR2);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        void request_stop(app::StopReason) const noexcept {}
    };
    std::uint64_t inherited = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(inherited).has_value());
    app::detail::SignalWatcher watcher{};
    const core::Status started =
        watcher.start<WatchTarget>(nullptr, blocked, nexigen::runtime::ThreadSpec{});
    NX_CHECK(started.has_value());
    if (started) {
        for (int i = 0; i < 2000 && !watcher.thread_ready(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(watcher.thread_ready());
        NX_CHECK(watcher.thread_report().requested() == 0U);
        NX_CHECK(watcher.thread_mask() == inherited);
        watcher.stop();
    }
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_watcher_required_failure() {
    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR2);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        void request_stop(app::StopReason) const noexcept {}
    };
    nexigen::runtime::ThreadSpec failing_spec{};
    NX_CHECK(failing_spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
    failing_spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    if (!nexigen::runtime::probe_thread_spec(failing_spec).has_value()) {
        const auto count_fds = [] {
            std::size_t count = 0U;
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++count;
            }
            return count;
        };
        const std::size_t fds_before = count_fds();
        app::detail::SignalWatcher failing_watcher{};
        core::Status failed{};
        // @scenario app/application#Required worker-attribute failure starts no non-RT fallback
        failed = failing_watcher.start<WatchTarget>(nullptr, blocked, failing_spec);
        NX_CHECK(!failed.has_value());
        NX_CHECK(!failing_watcher.active());
        NX_CHECK(!failing_watcher.thread_ready());
        NX_CHECK(failing_watcher.thread_report().first_error() != core::ErrorCode::Ok);
        NX_CHECK(count_fds() == fds_before);
    }
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_infrastructure_conflict() {
    // SignalWatcher double-start guard (analysis #22; change
    // fix-p2-observability-and-writers): a second start on the same
    // watcher returns Conflict and installs no extra signalfd — the
    // previous implementation leaked an fd and a thread from every retry
    // (reachable through the detail API, not through TelemetryCore).
    {
        sigset_t previous{};
        sigset_t blocked{};
        ::sigemptyset(&previous);
        ::sigemptyset(&blocked);
        ::sigaddset(&blocked, SIGUSR2);
        NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);
        std::size_t fds_with_watcher = 0;
        app::detail::SignalWatcher watcher_probe{};
        // The watcher never fires (SIGUSR2 stays blocked, nothing raises
        // it); the target stub only answers the type requirement.
        struct WatchTarget {
            void request_stop(app::StopReason) const noexcept {}
        };
        nexigen::runtime::ThreadSpec watcher_spec{};
        NX_CHECK(watcher_spec.set_name("sig-watch").has_value());
        const core::Status started =
            watcher_probe.start<WatchTarget>(nullptr, blocked, watcher_spec);
        NX_CHECK(started.has_value());
        if (started) {
            for (int i = 0; i < 2000 && !watcher_probe.thread_ready(); ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            NX_CHECK(watcher_probe.thread_ready());
            NX_CHECK((watcher_probe.thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++fds_with_watcher;
            }
            NX_CHECK(fds_with_watcher >= 1U);
            const core::Status second_start =
                watcher_probe.start<WatchTarget>(nullptr, blocked, nexigen::runtime::ThreadSpec{});
            NX_CHECK(!second_start.has_value());
            NX_CHECK(second_start.error() == core::ErrorCode::Conflict);
            std::size_t fds_after_conflict = 0;
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++fds_after_conflict;
            }
            NX_CHECK(fds_after_conflict == fds_with_watcher);
            NX_CHECK(watcher_probe.active());
            watcher_probe.stop();
        }
        NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
    }
    auto first = make_test_infra<TestPolicy>();
    auto second = make_test_infra<TestPolicy>();
    NX_CHECK(first != nullptr && second != nullptr);
    if (!first || !second) {
        return;
    }
    NX_CHECK(first->initialize(test_settings()).has_value());
    // @scenario app/application#Second infrastructure is rejected
    const core::Status conflict = second->initialize(test_settings());
    NX_CHECK(!conflict.has_value());
    NX_CHECK(conflict.error() == core::ErrorCode::Conflict);
    // @scenario app/application#Shutdown releases signal ownership
    NX_CHECK(first->shutdown().has_value());
    NX_CHECK(second->initialize(test_settings()).has_value());
    NX_CHECK(second->shutdown().has_value());

    // A failed initialization releases ownership for the next infrastructure.
    auto failing = make_test_infra<FailLoggerPolicy>();
    NX_CHECK(failing != nullptr);
    if (failing) {
        // @scenario app/application#Failed initialization releases ownership
        NX_CHECK(!failing->initialize(test_settings()).has_value());
        auto after_failure = make_test_infra<TestPolicy>();
        NX_CHECK(after_failure != nullptr);
        if (after_failure) {
            NX_CHECK(after_failure->initialize(test_settings()).has_value());
            NX_CHECK(after_failure->shutdown().has_value());
        }
    }

    // Different policies still conflict on the process-global guard.
    auto trace_first = make_test_infra<TestPolicy>();
    auto trace_second = make_test_infra<FailTracePolicy>();
    NX_CHECK(trace_first != nullptr && trace_second != nullptr);
    if (trace_first && trace_second) {
        NX_CHECK(trace_first->initialize(test_settings()).has_value());
        // @scenario app/application#Different policies still conflict
        const core::Status policy_conflict = trace_second->initialize(test_settings());
        NX_CHECK(!policy_conflict.has_value());
        NX_CHECK(policy_conflict.error() == core::ErrorCode::Conflict);
        NX_CHECK(trace_first->shutdown().has_value());
        NX_CHECK(trace_second->shutdown().has_value());
    }
}

void test_infrastructure_stop_and_mask() {
    {
        auto first = make_test_infra<TestPolicy>();
        NX_CHECK(first != nullptr);
        if (first) {
            NX_CHECK(first->initialize(test_settings()).has_value());
            first->request_stop(app::StopReason::None);
            NX_CHECK(!first->stop_requested());
            first->request_stop(app::StopReason::Requested);
            first->request_stop(app::StopReason::Sigint);
            // @scenario app/application#First stop reason wins
            NX_CHECK(first->stop_reason() == app::StopReason::Requested);
            NX_CHECK(first->shutdown().has_value());
        }
    }
    {
        auto second = make_test_infra<TestPolicy>();
        NX_CHECK(second != nullptr);
        if (second) {
            NX_CHECK(second->initialize(test_settings()).has_value());
            second->request_stop(app::StopReason::Sigint);
            second->request_stop(app::StopReason::Requested);
            NX_CHECK(second->stop_reason() == app::StopReason::Sigint);
            NX_CHECK(second->shutdown().has_value());
        }
    }

    auto masked = make_test_infra<TestPolicy>();
    NX_CHECK(masked != nullptr);
    if (!masked) {
        return;
    }
    NX_CHECK(masked->initialize(test_settings()).has_value());
    std::atomic<bool> both_blocked{false};
    std::jthread probe{[&] {
        sigset_t current;
        sigemptyset(&current);
        if (::pthread_sigmask(SIG_BLOCK, nullptr, &current) == 0) {
            both_blocked.store(::sigismember(&current, SIGINT) == 1 &&
                                   ::sigismember(&current, SIGTERM) == 1 &&
                                   ::sigismember(&current, SIGHUP) == 1,
                               std::memory_order_release);
        }
    }};
    probe.join();
    NX_CHECK(both_blocked.load(std::memory_order_acquire));
    NX_CHECK(masked->shutdown().has_value());
}

void test_time_base_loss() {
    const std::string name = "/nexigen-tb-loss-" + std::to_string(static_cast<long>(::getpid()));
    auto created = chrono::detail::TimeBaseSegment::create(name, 0x1U);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    chrono::detail::TimeBaseSegment segment = std::move(*created);

    // A published but stale base: the client attaches successfully, then the run
    // loop must stop with the dedicated reason instead of spinning.
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now) {
        return;
    }
    chrono::TimeBaseBlock block{};
    block.status = chrono::TimeBaseStatus::Ready;
    block.boot_token = 0x1U;
    block.domain_count = 1U;
    block.rows[0].domain_id = chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = 1U;
    block.rows[0].canonical_anchor_ns = 1;
    block.rows[0].valid_from_native = 1U;
    block.rows[0].valid_to_native = std::numeric_limits<std::uint64_t>::max();
    block.rows[0].valid_from_canonical = 1U;
    block.rows[0].valid_to_canonical = std::numeric_limits<std::uint64_t>::max();
    chrono::detail::TimeBaseWriter writer{*segment.block()};
    writer.publish(block, 1U); // heartbeat far behind the current canonical instant

    app::Settings settings{};
    settings.chrono.segment_name = name;
    settings.chrono.stale_after = std::chrono::milliseconds{1};
    settings.chrono.holdover = std::chrono::milliseconds{2};

    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(settings).has_value());
    g_log_lines.clear();
    int ticks = 0;
    const app::StopReason reason = app->run([&] { ++ticks; });
    // @scenario app/application#Lost time base is a distinct reason
    NX_CHECK(reason == app::StopReason::TimeBaseLost);
    NX_CHECK(ticks == 0);
    NX_CHECK(app->shutdown().has_value());
    NX_CHECK(count_log_lines("shutdown reason: time_base_lost") == 1);
}

void test_infrastructure_handles_survive_shutdown() {
    CountingMetricSink::batches.store(0, std::memory_order_relaxed);
    auto app = make_test_infra<CountingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    const auto meter = app->meter("survive", "1.0");
    NX_CHECK(meter.has_value());
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    const auto gauge = (*meter)->create_gauge("level");
    NX_CHECK(gauge.has_value());
    const auto statistics = (*meter)->create_statistics("latency");
    NX_CHECK(statistics.has_value());
    const auto tracer = app->tracer_for("survive");
    NX_CHECK(tracer.has_value());
    const auto metrics_provider = app->metrics();
    const auto tracer_provider = app->tracer();
    NX_CHECK(metrics_provider.has_value());
    NX_CHECK(tracer_provider.has_value());
    if (!all_have_value(counter, gauge, statistics, tracer, metrics_provider, tracer_provider)) {
        return;
    }

    (*counter)->add(3U);
    (*gauge)->set(4);
    (*statistics)->record(1.5);
    const auto logger_handle = app->logger();
    NX_CHECK(logger_handle.has_value());
    (*logger_handle)->info("before shutdown");
    NX_CHECK(app->shutdown().has_value());

    // Every factory is closed after shutdown, but the storage behind issued
    // handles is alive.
    check_post_shutdown_control_plane(*app, metrics_provider, tracer_provider);

    // @scenario app/application#Issued handles survive shutdown
    (*counter)->add(2U);
    NX_CHECK((*counter)->read() == 5U); // recording stays memory-safe and visible
    (*gauge)->set(9);
    NX_CHECK((*gauge)->read() == 9);
    (*statistics)->record(2.5);
    NX_CHECK((*statistics)->read().count == 2U);
    auto span = (*tracer)->start_span("late", tracing::SpanKind::Internal);
    NX_CHECK(!span.active());
    NX_CHECK(span.error() == core::ErrorCode::NotInitialized);
    (*logger_handle)->info("after shutdown");

    // Re-initialization is rejected and the invariant holds for the object.
    const auto reinit = app->initialize(test_settings());
    NX_CHECK(!reinit.has_value() && reinit.error() == core::ErrorCode::NotInitialized);

    // Destruction does not drain again: the metric batch count is stable.
    const std::uint32_t batches_after_shutdown = CountingMetricSink::batches.load();
    app.reset();
    // @scenario app/application#Telemetry storage survives shutdown
    NX_CHECK(CountingMetricSink::batches.load() == batches_after_shutdown);
}

void test_infrastructure_emplace_and_domain_edges() {
    auto no_logger = make_test_infra<NoEmplaceLoggerPolicy>();
    NX_CHECK(no_logger != nullptr);
    if (no_logger) {
        const auto status = no_logger->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_logger->shutdown().has_value());
    }

    auto no_metrics = make_test_infra<NoEmplaceMetricsPolicy>();
    NX_CHECK(no_metrics != nullptr);
    if (no_metrics) {
        const auto status = no_metrics->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_metrics->shutdown().has_value());
    }

    auto no_trace = make_test_infra<NoEmplaceTracePolicy>();
    NX_CHECK(no_trace != nullptr);
    if (no_trace) {
        const auto status = no_trace->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_trace->shutdown().has_value());
    }

    // More required domains than TimeBaseClientConfig can hold fails before
    // any transport attach; one required domain exercises the copy loop.
    auto too_many = make_test_infra<TestPolicy>();
    NX_CHECK(too_many != nullptr);
    if (too_many) {
        app::Settings settings = test_settings();
        settings.chrono.required_domains.assign(9U, chrono::k_monotonic_raw_domain_id);
        const auto status = too_many->initialize(settings);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(too_many->shutdown().has_value());
    }
    auto one_domain = make_test_infra<TestPolicy>();
    NX_CHECK(one_domain != nullptr);
    if (one_domain) {
        app::Settings settings = test_settings();
        settings.chrono.required_domains.assign(1U, chrono::k_monotonic_raw_domain_id);
        NX_CHECK(one_domain->initialize(settings).has_value());
        NX_CHECK(one_domain->shutdown().has_value());
    }
}

void test_infrastructure_tracing_quiesce_failure() {
    g_log_lines.clear();
    auto app = make_test_infra<FailingFlushTracePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
    }
    bool logged = false;
    for (const std::string& line : g_log_lines) {
        if (line.find("tracing quiesce failed") != std::string::npos) {
            logged = true;
        }
    }
    NX_CHECK(logged);
}

void test_watcher_default_report_and_ignored_signal() {
    app::detail::SignalWatcher empty{};
    NX_CHECK(!empty.active());
    NX_CHECK(!empty.thread_ready());
    NX_CHECK(empty.thread_mask() == 0U);
    NX_CHECK(empty.thread_report().requested() == 0U);

    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR1);
    ::sigaddset(&blocked, SIGTERM);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        std::atomic<int> reason{-1};
        void request_stop(app::StopReason value) noexcept {
            reason.store(static_cast<int>(value), std::memory_order_release);
        }
    };
    WatchTarget target{};
    // Both signals are pending before the watcher starts; the lowest-numbered
    // pending signal (SIGUSR1) is drained and ignored, then SIGTERM dispatches.
    NX_CHECK(::kill(::getpid(), SIGUSR1) == 0);
    NX_CHECK(::kill(::getpid(), SIGTERM) == 0);
    app::detail::SignalWatcher watcher{};
    NX_CHECK(
        watcher.start<WatchTarget>(&target, blocked, nexigen::runtime::ThreadSpec{}).has_value());
    for (int spin = 0; spin < 100000 && target.reason.load(std::memory_order_acquire) < 0; ++spin) {
        std::this_thread::yield();
    }
    NX_CHECK(target.reason.load(std::memory_order_acquire) ==
             static_cast<int>(app::StopReason::Sigterm));
    watcher.stop();
    NX_CHECK(!watcher.active());
    // Drain any still-pending test signal so restoring the mask cannot raise it
    // with its default disposition.
    const timespec zero{0, 0};
    while (::sigtimedwait(&blocked, nullptr, &zero) > 0) {}
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_infrastructure_bootstrap_write_failure() {
    std::fflush(stderr);
    const int full = ::open("/dev/full", O_WRONLY);
    NX_CHECK(full >= 0);
    if (full < 0) {
        return;
    }
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_err >= 0);
    NX_CHECK(::dup2(full, STDERR_FILENO) == STDERR_FILENO);
    static_cast<void>(::close(full));
    {
        auto infra = make_test_infra<TestPolicy>();
        NX_CHECK(infra != nullptr);
        if (infra) {
            app::Settings settings{};
            settings.chrono.segment_name = "/nexigen-timebase-missing-bootstrap-full";
            NX_CHECK(!infra->initialize(settings).has_value());
            NX_CHECK(infra->shutdown().has_value());
        }
    }
    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    static_cast<void>(::close(saved_err));
}

void test_infrastructure_logs_quiesce_failures() {
    g_log_lines.clear();
    auto app = make_test_infra<FailingMetricSinkPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    // @scenario app/application#Quiescence failures reach the log
    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::SystemError);

    bool logged = false;
    for (const std::string& line : g_log_lines) {
        if (line.find("metrics quiesce failed") != std::string::npos) {
            logged = true;
        }
    }
    NX_CHECK(logged);
}

void test_infrastructure_logger_quiesced_last() {
    SequencedLogger::events.clear();
    auto app = make_test_infra<OrderedQuiescePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::SystemError);

    const std::vector<std::string>& events = SequencedLogger::events;
    // @scenario app/application#Logger is quiesced last
    NX_CHECK(!events.empty());
    NX_CHECK(events.back() == "quiesce"); // logger quiesced last

    // The metrics quiescence failure was logged while the logger was still
    // active, i.e. before the final quiesce call.
    bool warning_before_quiesce = false;
    for (std::size_t i = 0; i + 1 < events.size(); ++i) {
        if (events[i].find("metrics quiesce failed") != std::string::npos) {
            warning_before_quiesce = true;
        }
    }
    NX_CHECK(warning_before_quiesce);
}

void test_infrastructure_bootstrap_diagnostics() {
    int pipefd[2]{};
    NX_CHECK(::pipe(pipefd) == 0);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_err >= 0);
    NX_CHECK(::dup2(pipefd[1], STDERR_FILENO) == STDERR_FILENO);
    ::close(pipefd[1]);

    {
        auto app = make_test_infra<TestPolicy>();
        NX_CHECK(app != nullptr);
        if (app) {
            app::Settings settings{};
            settings.chrono.segment_name = "/nexigen-timebase-missing-bootstrap";
            NX_CHECK(!app->initialize(settings).has_value());
            NX_CHECK(app->shutdown().has_value());
        }
    }

    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_err);
    char buffer[1024]{};
    const ssize_t n = ::read(pipefd[0], buffer, sizeof buffer - 1U);
    ::close(pipefd[0]);
    NX_CHECK(n > 0);
    if (n > 0) {
        // @scenario app/application#Attach failure reaches the bootstrap channel
        NX_CHECK(std::strstr(buffer, "nexigen-bootstrap") != nullptr);
        NX_CHECK(std::strstr(buffer, "source=chrono") != nullptr);
        NX_CHECK(std::strstr(buffer, "kind=degraded") != nullptr);
    }
}

void test_infrastructure_logs_startup_failures() {
    g_log_lines.clear();
    auto app = make_test_infra<FailMetricsPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    const core::Status status = app->initialize(test_settings());
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);

    std::size_t chrono_index = std::string::npos;
    std::size_t metrics_index = std::string::npos;
    for (std::size_t i = 0; i < g_log_lines.size(); ++i) {
        if (g_log_lines[i].find("chrono started") != std::string::npos) {
            chrono_index = i;
        }
        if (g_log_lines[i].find("metrics sink") != std::string::npos &&
            g_log_lines[i].find("InvalidArgument") != std::string::npos) {
            metrics_index = i;
        }
    }
    // The time-base client was bound to the logger before the metrics stage
    // ran, which is what makes the startup failure loggable.
    // @scenario app/application#Provider startup failures are logged
    NX_CHECK(chrono_index != std::string::npos);
    NX_CHECK(metrics_index != std::string::npos);
    NX_CHECK(chrono_index < metrics_index);
}

void test_infrastructure_background_pool() {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < CPU_SETSIZE && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
    if (first_cpu < 0) {
        return;
    }

    const std::string directory = unique_path("app-background-pool");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    NX_CHECK(!error);

    auto settings = test_settings();
    settings.app_name = "background-pool";
    settings.logging.sinks.file = logging::FileSinkSettings{directory};
    settings.metrics.options.collect_interval = std::chrono::nanoseconds{1'000'000};
    nexigen::tracing::Settings tracing = settings.tracing();
    tracing.options.max_tracers = 4;
    settings.set_tracing(std::move(tracing));
    settings.background_cpus = nexigen::runtime::CpuSet::from_core_mask(
        std::uint64_t{1} << static_cast<std::uint32_t>(first_cpu));

    auto infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }

    // Every background thread — logger writer, metrics harvester, tracing
    // worker, and signal watcher — inherits the pool; the run thread does not.
    const std::vector<pid_t> before = task_ids();
    NX_CHECK(infra->initialize(settings).has_value());
    cpu_set_t expected;
    CPU_ZERO(&expected);
    CPU_SET(static_cast<std::size_t>(first_cpu), &expected);
    // @scenario app/runtime#Every background thread inherits the pool
    NX_CHECK(count_fresh_tasks_with_affinity(before, expected) >= 4U);
    // @scenario app/runtime#Background threads stay on the time-sharing scheduler
    NX_CHECK(count_fresh_tasks_with_scheduler(before, SCHED_OTHER) >= 4U);
    cpu_set_t run_thread_after;
    CPU_ZERO(&run_thread_after);
    NX_CHECK(::sched_getaffinity(0, sizeof(run_thread_after), &run_thread_after) == 0);
    // @scenario app/runtime#The run thread is unaffected
    NX_CHECK(CPU_EQUAL(&allowed, &run_thread_after) != 0);
    NX_CHECK(infra->shutdown().has_value());

    // An empty pool requests no placement: every background thread keeps the
    // process's inherited affinity. TelemetryCore is one-shot after shutdown,
    // so a fresh instance hosts the second scenario.
    settings.background_cpus = nexigen::runtime::CpuSet{};
    auto empty_infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(empty_infra != nullptr);
    if (!empty_infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }
    const std::vector<pid_t> before_empty = task_ids();
    NX_CHECK(empty_infra->initialize(settings).has_value());
    // @scenario app/runtime#Empty pool requests no placement
    NX_CHECK(count_fresh_tasks_with_affinity(before_empty, allowed) >= 4U);
    NX_CHECK(empty_infra->shutdown().has_value());

    std::filesystem::remove_all(directory, error);
}

void test_infrastructure_initialization_order() {
    OrderingPolicy::calls.clear();
    auto app = make_test_infra<OrderingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    // @scenario app/application#Logger is ready before providers start
    NX_CHECK((OrderingPolicy::calls ==
              std::vector<std::string>{"logger", "metrics_sink", "trace_sink"}));
    NX_CHECK(app->shutdown().has_value());

    OrderingPolicy::calls.clear();
    auto missing = make_test_infra<OrderingPolicy>();
    NX_CHECK(missing != nullptr);
    if (!missing) {
        return;
    }
    app::Settings settings{};
    settings.chrono.segment_name = "/nexigen-timebase-missing-order";
    const core::Status failed = missing->initialize(settings);
    // @scenario app/application#Missing time base fails initialization
    NX_CHECK(!failed.has_value());
    NX_CHECK(OrderingPolicy::calls.empty());
    NX_CHECK(missing->shutdown().has_value());
}

void test_infrastructure_diagnostics_binding() {
    g_log_lines.clear();
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    std::size_t chrono_index = std::string::npos;
    std::size_t metrics_index = std::string::npos;
    std::size_t tracing_index = std::string::npos;
    for (std::size_t i = 0; i < g_log_lines.size(); ++i) {
        if (g_log_lines[i].find("chrono started") != std::string::npos) {
            chrono_index = i;
        }
        if (g_log_lines[i].find("metrics started") != std::string::npos) {
            metrics_index = i;
        }
        if (g_log_lines[i].find("tracing started") != std::string::npos) {
            tracing_index = i;
        }
    }
    // @scenario app/application#Diagnostics are bound before providers start
    NX_CHECK(chrono_index != std::string::npos);
    NX_CHECK(metrics_index != std::string::npos);
    NX_CHECK(tracing_index != std::string::npos);
    NX_CHECK(chrono_index < metrics_index);
    NX_CHECK(metrics_index < tracing_index);
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_trace_failure_rollback() {
    TrackingLogger::destroyed = 0;
    TrackingMetricSink::destroyed = 0;
    sigset_t before{};
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, nullptr, &before) == 0);
    auto failing = make_test_infra<RollbackTrackingPolicy>();
    NX_CHECK(failing != nullptr);
    if (!failing) {
        return;
    }
    // @scenario app/application#Failure rolls back partial initialization
    const core::Status status = failing->initialize(test_settings());
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(TrackingLogger::destroyed == 1);
    NX_CHECK(TrackingMetricSink::destroyed == 1);
    sigset_t after{};
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, nullptr, &after) == 0);
    NX_CHECK(::sigismember(&before, SIGINT) == ::sigismember(&after, SIGINT));
    NX_CHECK(::sigismember(&before, SIGTERM) == ::sigismember(&after, SIGTERM));
    NX_CHECK(::sigismember(&before, SIGHUP) == ::sigismember(&after, SIGHUP));
    auto next = make_test_infra<TestPolicy>();
    NX_CHECK(next != nullptr);
    if (next) {
        NX_CHECK(next->initialize(test_settings()).has_value());
        NX_CHECK(next->shutdown().has_value());
    }
}

void test_infrastructure_signal_mask_workers() {
    const std::string directory = unique_path("app-signal-mask-workers");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    NX_CHECK(!error);
    auto settings = test_settings();
    settings.app_name = "signal-mask-workers";
    settings.logging.sinks.file = logging::FileSinkSettings{directory};
    settings.metrics.options.collect_interval = std::chrono::nanoseconds{1'000'000};
    nexigen::tracing::Settings tracing = settings.tracing();
    tracing.options.max_tracers = 4;
    settings.set_tracing(std::move(tracing));
    auto infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }
    const std::vector<pid_t> before = task_ids();
    NX_CHECK(infra->initialize(settings).has_value());
    const std::uint64_t int_term_mask = (1ULL << (SIGINT - 1)) | (1ULL << (SIGTERM - 1));
    const std::uint64_t hup_mask = 1ULL << (SIGHUP - 1);
    // @scenario app/application#Workers inherit the blocked mask
    NX_CHECK(count_fresh_tasks_blocking(before, int_term_mask) >= 4U);
    // @scenario app/application#Workers inherit the SIGHUP mask
    NX_CHECK(count_fresh_tasks_blocking(before, hup_mask) >= 4U);
    NX_CHECK(infra->shutdown().has_value());
    std::filesystem::remove_all(directory, error);
}

void test_infrastructure_chrono_handle_lifetime() {
    // @scenario app/application#Chrono access requires successful initialization
    NX_CHECK(!chrono::TimeBaseClock::attached());
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings.chrono.required_domains = {chrono::k_host_counter_domain_id};
    NX_CHECK(app->initialize(settings).has_value());
    NX_CHECK(chrono::TimeBaseClock::attached());
    auto& handle = app->chrono();
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (now) {
        NX_CHECK(handle.on_tick(now->nanoseconds()) != chrono::ClientState::Lost);
    }
    // @scenario app/application#Chrono access exposes the clock service
    NX_CHECK(handle.status() == chrono::TimeBaseStatus::Ready);
    NX_CHECK(handle.coefficient(chrono::k_monotonic_raw_domain_id) != nullptr);
    NX_CHECK(handle.coefficient(chrono::k_host_counter_domain_id) != nullptr);
    NX_CHECK(app->shutdown().has_value());
    NX_CHECK(!chrono::TimeBaseClock::attached());
}

void test_infrastructure_factory_contract() {
    auto created = app::make_telemetry_core<TestPolicy, 64, 4>();
    // @scenario app/application#Factory returns heap ownership
    NX_CHECK(created.has_value());
    NX_CHECK(created.has_value() && *created != nullptr);
    if (!created.has_value() || *created == nullptr) {
        return;
    }
    NX_CHECK((*created)->initialize(test_settings()).has_value());
    NX_CHECK((*created)->shutdown().has_value());
}

void test_infrastructure_allocation_failure_contract() {
    const std::string source =
        read_source_file("include/nexigen/app/detail/telemetry_core_impl.hpp");
    // @scenario app/application#Allocation failure is a status
    NX_CHECK(source.contains("Type* const raw = new (std::nothrow) Type{};"));
    NX_CHECK(source.contains("new (std::nothrow) detail::TelemetryCoreImpl<Policy, "
                             "TracerCapacity, TracerThreads>{}"));
    NX_CHECK(source.contains("delete raw;"));
    NX_CHECK(source.contains("return std::unexpected(core::ErrorCode::SystemError);"));
    NX_CHECK(source.contains("make_telemetry_core() noexcept {"));
}

void test_infrastructure_component_lifetime() {
    TrackingLogger::destroyed = 0;
    TrackingMetricSink::destroyed = 0;
    TrackingTraceSink::destroyed = 0;
    auto app = make_test_infra<ComponentTrackingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    NX_CHECK(app->shutdown().has_value());
    // @scenario app/application#Components outlive the providers
    NX_CHECK(TrackingLogger::destroyed == 0);
    NX_CHECK(TrackingMetricSink::destroyed == 0);
    NX_CHECK(TrackingTraceSink::destroyed == 0);
    app.reset();
    NX_CHECK(TrackingLogger::destroyed == 1);
    NX_CHECK(TrackingMetricSink::destroyed == 1);
    NX_CHECK(TrackingTraceSink::destroyed == 1);
}

void test_infrastructure_policy_identity() {
    IdentityCapturePolicy::logger_name.clear();
    IdentityCapturePolicy::metrics_name.clear();
    IdentityCapturePolicy::trace_name.clear();
    auto app = make_test_infra<IdentityCapturePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings.app_name = "named-app";
    NX_CHECK(app->initialize(settings).has_value());
    // @scenario app/application#Logger and sinks receive the application name
    NX_CHECK(IdentityCapturePolicy::logger_name == "named-app");
    NX_CHECK(IdentityCapturePolicy::metrics_name == "named-app");
    NX_CHECK(IdentityCapturePolicy::trace_name == "named-app");
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_metric_creation() {
    CapturingMetricSink::count = 0U;
    auto app = make_test_infra<CapturingMetricPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    const auto meter = app->meter("sim", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter.has_value()) {
        return;
    }
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    if (!counter.has_value()) {
        return;
    }
    (*counter)->inc();
    (*counter)->inc();
    const auto provider = app->metrics();
    NX_CHECK(provider.has_value());
    if (!provider.has_value()) {
        return;
    }
    // @scenario app/application#Metrics access exposes the provider
    NX_CHECK((*provider)->collect_now().has_value());
    const MetricRecord* found = nullptr;
    for (std::uint32_t i = 0U; i < CapturingMetricSink::count; ++i) {
        const MetricRecord& record = CapturingMetricSink::records[i];
        if (nexigen::metrics::detail::view_name(record.identity.meter_name) == "sim" &&
            nexigen::metrics::detail::view_name(record.identity.metric_name) == "ticks") {
            found = &record;
        }
    }
    // @scenario app/application#Metric creation goes through the infrastructure
    NX_CHECK(found != nullptr);
    if (found != nullptr) {
        NX_CHECK(found->kind == MetricKind::Counter);
        NX_CHECK(found->scalar.counter == 2U);
    }
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_lifetime_documentation() {
    const std::string meter_header = read_source_file("include/nexigen/metrics/meter.hpp");
    const std::string core_header = read_source_file("include/nexigen/app/telemetry_core.hpp");
    // @scenario app/application#Handles do not survive the infrastructure
    NX_CHECK(meter_header.find("destroyed is a lifetime violation.") != std::string::npos);
    NX_CHECK(core_header.find("handles stay valid until the `TelemetryCore`") != std::string::npos);
    NX_CHECK(core_header.find("object is destroyed.") != std::string::npos);
}

void test_application_lifecycle_example_source() {
    const std::string source = read_source_file("examples/app/ex_app_lifecycle.cpp");
    const std::string cmake = read_source_file("examples/app/CMakeLists.txt");
    // @scenario app/application#Example exercises logging, metrics and tracing
    NX_CHECK(source_contains_all(source, {"(*infra->logger())->info(\"infrastructure ready\")",
                                          "infra->meter(\"demo\", \"1.0\")", "create_counter",
                                          "(*ticks)->inc()", "infra->tracer_for(\"demo.loop\")",
                                          "start_span(\"loop\"", "span.set_attribute", "span.end()",
                                          "infra->chrono().on_tick", "return 0;"}));
    NX_CHECK(cmake.find("nexigen_add_example(ex_app_lifecycle ex_app_lifecycle.cpp "
                        "nexigen::app)") != std::string::npos);

    // @scenario app/application#Example uses a direct main flow
    NX_CHECK(source_contains_all(source, {"int main()", "struct SimplePolicy", "using Logger",
                                          "using MetricsSink", "using TraceSink"}));
    NX_CHECK(source.find("Application<") == std::string::npos);
    NX_CHECK(source.find("load_app_settings") == std::string::npos);
    NX_CHECK(source.find("parse_command_line") == std::string::npos);

    // @scenario app/application#Example stops and flushes
    NX_CHECK(source_contains_all(source, {"if (count == 3) {",
                                          "infra->request_stop(app::StopReason::Requested);",
                                          "if (reason != app::StopReason::Requested)",
                                          "if (!infra->shutdown().has_value())", "return 0;"}));

    // @scenario app/application#Example reports failures
    NX_CHECK(source_contains_all(source, {"int fail(std::string_view message)",
                                          "std::fprintf(stderr,", "if (!created.has_value())",
                                          "if (!infra->initialize(settings).has_value())",
                                          "if (!infra->shutdown().has_value())", "return 1;"}));
}

void test_cli_settings_example_source() {
    const std::string source = read_source_file("examples/app/ex_app_cli_settings.cpp");
    const std::string cmake = read_source_file("examples/app/CMakeLists.txt");

    // @scenario app/application#Inputs are prepared before parsing
    NX_CHECK(source_contains_all(
        source,
        {"prepare_directories() || !prepare_settings(fail_demo)", "prepare_directories",
         "prepare_settings", "create_directories(std::filesystem::path(kLocalSettingsDir)",
         "kLocalSettingsDir = \"./nexigen-example-settings\"",
         "kOutputDir = \"./nexigen-example-output\"", "\"logging.json\"", "\"metrics.json\"",
         "\"tracing.json\"", "\"chrono.json\"", "\"collect_interval_ns\": 1000000000",
         "if (!has_directory_option(args))", "args.emplace_back(\"--settings\");",
         "args.emplace_back(kLocalSettingsDir);", "app::parse_command_line"}));
    NX_CHECK(source.find("--global-settings") == std::string::npos);

    // @scenario app/application#Existing output directory is cleared
    NX_CHECK(source_contains_all(
        source, {"std::filesystem::remove_all(std::filesystem::path(kOutputDir), ec)",
                 "create_directories(std::filesystem::path(kOutputDir), ec)"}));

    // @scenario app/application#Command-line options drive initialization
    NX_CHECK(source_contains_all(
        source, {"const bool fail_demo = strip_token(args, \"--fail-demo\");",
                 "has_directory_option(args)", "app::parse_command_line", "options = *parsed;",
                 "app::load_app_settings(options, loaded)", "infra->initialize(loaded)"}));

    // @scenario app/application#Help prints usage without initializing
    NX_CHECK(source_contains_all(
        source, {"if (options.help) {", "const std::string_view usage = app::command_line_usage();",
                 "static_cast<void>(std::fwrite(usage.data(), 1, usage.size(), stdout));",
                 "return 0;", "if (early_exit.has_value()) {"}));
    NX_CHECK(cmake.find("add_test(NAME ex_app_cli_settings_help COMMAND "
                        "ex_app_cli_settings --help)") != std::string::npos);

    // @scenario app/application#All four artifact kinds are written
    NX_CHECK(source_contains_all(source,
                                 {"kLogPath = \"./nexigen-example-output/app.jsonl\"",
                                  "kMetricsPath = \"./nexigen-example-output/metrics.jsonl\"",
                                  "kTracesPath = \"./nexigen-example-output/traces.jsonl\"",
                                  "\"path\": \"./nexigen-example-output/chrono.jsonl\"",
                                  "using Sink = chrono::JsonFileSink;",
                                  "{std::string_view(\"chrono.json\"), kChronoSettings}",
                                  "artifact_present(kLogPath)", "count_lines(kMetricsPath",
                                  "count_trace_ids(kTracesPath", "scan_trace_shape(kTracesPath"}));

    // @scenario app/application#Periodic collection runs every second
    const std::string interval = "\"collect_interval_ns\": 1000000000";
    NX_CHECK(source.find(interval) != std::string::npos);
    NX_CHECK(source.find(interval) != source.rfind(interval));
    NX_CHECK(
        source_contains_all(source, {"kMinMetricBatches = 10", "metric_batches < kMinMetricBatches",
                                     "kRunDuration{15}", "verify_artifacts"}));

    // @scenario app/application#Several traces with nested spans
    NX_CHECK(source_contains_all(source,
                                 {"start_span(\"startup\"", "start_span(\"create-instruments\"",
                                  "start_span(\"tick-loop\"", "start_span(\"tick-batch\"",
                                  "tracing::SpanKind::Producer", "tracing::SpanKind::Consumer",
                                  "set_attribute(\"batch\"", "start_span(\"shutdown\"",
                                  "kMinTraceIds = 3", "kMinParentEdges = 1", "kMinSpanKinds = 2",
                                  "count_trace_ids(kTracesPath", "scan_trace_shape(kTracesPath"}));

    // @scenario app/application#Trace shape is self-verified
    NX_CHECK(source_contains_all(
        source,
        {"if (trace_ids < kMinTraceIds) {", "print_error(\"too few distinct trace ids: \"",
         "if (parent_edges < kMinParentEdges) {", "print_error(\"no parent-child span edges in \"",
         "if (span_kinds < kMinSpanKinds) {", "print_error(\"too few span kinds: \"",
         "if (!verify_artifacts(counts)) {", "return 1;"}));

    // @scenario app/application#Run is bounded
    NX_CHECK(source_contains_all(source, {"constexpr std::chrono::seconds kRunDuration{15};",
                                          "const auto deadline = start + kRunDuration;",
                                          "while (std::chrono::steady_clock::now() < deadline)",
                                          "std::chrono::steady_clock::now() < batch_deadline",
                                          "return 0;"}));

    // @scenario app/application#Failures are reported
    NX_CHECK(source_contains_all(
        source, {"int fail(std::string_view message)", "int fail_status(std::string_view action,",
                 "print_error(", "if (!prepare_directories() || !prepare_settings(fail_demo))",
                 "if (!parsed.has_value()) {", "if (!loaded_status) {", "if (!initialized) {",
                 "if (!shutdown_status) {", "return 1;", "return 2;"}));

    // @scenario app/application#Failure demo exercises a real failure path
    NX_CHECK(source_contains_all(
        source, {"const bool fail_demo = strip_token(args, \"--fail-demo\");",
                 "kMalformedMetricsSettings = R\"({\"collect_interval_ns\": )\"",
                 "fail_demo ? kMalformedMetricsSettings : kMetricsSettings",
                 "app::load_app_settings(options, loaded)", "if (!loaded_status) {",
                 "print_loaded_diagnostics(loaded)",
                 "return fail_status(\"app::load_app_settings\", loaded_status);"}));
}

void suite_background_pool() {
    run_suite("background_pool", test_infrastructure_background_pool);
}

void run_app_infrastructure_suites() {
    run_suite("lifecycle", test_infrastructure_lifecycle);
    run_suite("handles_survive_shutdown", test_infrastructure_handles_survive_shutdown);
    run_suite("quiesce_failure_logging", test_infrastructure_logs_quiesce_failures);
    run_suite("emplace_and_domain_edges", test_infrastructure_emplace_and_domain_edges);
    run_suite("tracing_quiesce_failure", test_infrastructure_tracing_quiesce_failure);
    run_suite("watcher_default_and_ignored", test_watcher_default_report_and_ignored_signal);
    run_suite("bootstrap_write_failure", test_infrastructure_bootstrap_write_failure);
    run_suite("logger_quiesced_last", test_infrastructure_logger_quiesced_last);
    run_suite("bootstrap_diagnostics", test_infrastructure_bootstrap_diagnostics);
    run_suite("startup_failure_logging", test_infrastructure_logs_startup_failures);
    run_suite("failures", test_infrastructure_failures);
    run_suite("time_base_loss", test_time_base_loss);
    run_suite("required_thread_rollback", test_infrastructure_required_thread_rollback);
    run_suite("conflict", test_infrastructure_conflict);
    run_suite("watcher_empty_spec", test_watcher_empty_spec_inherits);
    run_suite("watcher_required_failure", test_watcher_required_failure);
    run_suite("stop_and_mask", test_infrastructure_stop_and_mask);
    run_suite("signals", test_infrastructure_signals);
    run_suite("tick_allocation", test_infrastructure_tick_allocation);
    run_suite("init_order", test_infrastructure_initialization_order);
    run_suite("diagnostics_binding", test_infrastructure_diagnostics_binding);
    run_suite("trace_failure_rollback", test_infrastructure_trace_failure_rollback);
    run_suite("signal_mask_workers", test_infrastructure_signal_mask_workers);
    run_suite("chrono_handle_lifetime", test_infrastructure_chrono_handle_lifetime);
    run_suite("factory_contract", test_infrastructure_factory_contract);
    run_suite("allocation_failure_contract", test_infrastructure_allocation_failure_contract);
    run_suite("component_lifetime", test_infrastructure_component_lifetime);
    run_suite("policy_identity", test_infrastructure_policy_identity);
    run_suite("metric_creation", test_infrastructure_metric_creation);
    run_suite("lifetime_documentation", test_infrastructure_lifetime_documentation);
    run_suite("application_example_source", test_application_lifecycle_example_source);
    run_suite("cli_settings_example_source", test_cli_settings_example_source);
}
