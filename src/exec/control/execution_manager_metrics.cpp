// nexigen::exec — execution-manager metric surface
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/control/execution_manager_metrics.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <span>
#include <string_view>

#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>

namespace nexigen::exec {

static_assert(max_budgeted_group_name_length + throttled_usec_metric_prefix.size() ==
                  metrics::max_name_length,
              "the budgeted group-name limit must fill the metric-name limit exactly");

namespace {

/// @brief Discarding fallback used when no transport sink factory is installed.
class NullExecutionManagerMetricSink final : public ExecutionManagerMetricSink {
public:
    [[nodiscard]] core::Status start() noexcept override { return {}; }

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept override {
        return {};
    }

    [[nodiscard]] core::Status flush() noexcept override { return {}; }

    [[nodiscard]] bool active() const noexcept override { return false; }

    [[nodiscard]] std::string to_string() const override {
        return "NullExecutionManagerMetricSink";
    }
};

/// @brief Build the transport sink or the discarding fallback.
///
/// @param run_id Suite run id forwarded to the installed factory.
/// @return A started sink; the fallback when no factory exists or the factory
///         cannot open its transport.
[[nodiscard]] std::unique_ptr<ExecutionManagerMetricSink> make_sink(std::string_view run_id) {
    if (const ExecutionManagerMetricSinkFactory factory = execution_manager_metric_sink_factory();
        factory != nullptr) {
        if (std::unique_ptr<ExecutionManagerMetricSink> sink = factory(run_id); sink != nullptr) {
            return sink;
        }
    }
    return std::make_unique<NullExecutionManagerMetricSink>();
}

} // namespace

ExecutionManagerMetrics::ExecutionManagerMetrics(std::uint32_t max_groups, std::string_view run_id,
                                                 std::uint32_t max_explicit_histograms)
    : sink_(make_sink(run_id)),
      provider_(provider_config(max_groups, max_explicit_histograms), *sink_) {
    const core::Result<metrics::Meter*> meter = provider_.get_meter("exec", "1.0.0");
    if (meter.has_value()) {
        meter_ = *meter;
    }
}

ExecutionManagerMetrics::~ExecutionManagerMetrics() = default;

metrics::MetricProviderConfig
ExecutionManagerMetrics::provider_config(std::uint32_t max_groups,
                                         std::uint32_t max_explicit_histograms) noexcept {
    metrics::MetricProviderConfig config{};
    // No harvester thread: the suite supervisor forks per instance, and the
    // process must stay single-threaded across those forks. `publish()` harvests
    // synchronously on the supervisor tick instead.
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_meters = 1U;
    config.max_counters = std::max(1U, max_groups);
    config.max_gauges = 0U;
    config.max_states = 0U;
    config.max_statistics = 0U;
    config.max_explicit_histograms = max_explicit_histograms;
    config.max_exponential_histograms = 0U;
    return config;
}

std::string ExecutionManagerMetrics::metric_name(std::string_view group) {
    std::string name(throttled_usec_metric_prefix);
    name.append(group);
    return name;
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionManagerMetrics::register_group(std::string_view group) {
    if (group.empty() || has_group(group) || group.size() > max_budgeted_group_name_length) {
        return std::unexpected(RegistrationFailure{core::ErrorCode::InvalidArgument, group});
    }
    if (meter_ == nullptr) {
        return std::unexpected(RegistrationFailure{core::ErrorCode::NotInitialized, group});
    }

    const std::string name = metric_name(group);
    const core::Result<Counter*> created =
        meter_->create_counter<metrics::ConcurrencyPolicy::MultiThreaded>(name, "us");
    if (!created.has_value()) {
        return std::unexpected(RegistrationFailure{created.error(), group});
    }
    counters_.push_back(GroupCounter{std::string(group), *created});
    return {};
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionManagerMetrics::register_tick_jitter() {
    const std::string_view instrument = tick_jitter_metric_name;
    if (tick_jitter_ != nullptr) {
        return std::unexpected(RegistrationFailure{core::ErrorCode::InvalidArgument, instrument});
    }
    if (meter_ == nullptr) {
        return std::unexpected(RegistrationFailure{core::ErrorCode::NotInitialized, instrument});
    }
    const std::span<const double> bounds{tick_jitter_bounds};
    const core::Result<TickJitterHistogram*> created =
        meter_->create_explicit_histogram<metrics::ConcurrencyPolicy::MultiThreaded,
                                          metrics::AccessPolicy::Readable,
                                          metrics::ResetPolicy::Cumulative>(instrument, bounds,
                                                                            "us");
    if (!created.has_value()) {
        return std::unexpected(RegistrationFailure{created.error(), instrument});
    }
    tick_jitter_ = *created;
    return {};
}

void ExecutionManagerMetrics::add_throttled_usec(std::string_view group,
                                                 std::uint64_t throttled_usec) noexcept {
    if (Counter* const counter = find(group); counter != nullptr) {
        counter->add(throttled_usec);
    }
}

void ExecutionManagerMetrics::record_tick_jitter_us(double tick_us) noexcept {
    if (tick_jitter_ != nullptr) {
        tick_jitter_->record(tick_us);
    }
}

bool ExecutionManagerMetrics::has_tick_jitter() const noexcept {
    return tick_jitter_ != nullptr;
}

metrics::HistogramSnapshot ExecutionManagerMetrics::tick_jitter_snapshot() const noexcept {
    return tick_jitter_ == nullptr ? metrics::HistogramSnapshot{} : tick_jitter_->read();
}

std::optional<metrics::MetricRecord> ExecutionManagerMetrics::tick_jitter_record() const noexcept {
    if (tick_jitter_ == nullptr) {
        return std::nullopt;
    }
    return tick_jitter_->snapshot();
}

std::uint64_t ExecutionManagerMetrics::throttled_usec(std::string_view group) const noexcept {
    const Counter* const counter = find(group);
    return counter == nullptr ? 0U : counter->read();
}

bool ExecutionManagerMetrics::has_group(std::string_view group) const noexcept {
    return find(group) != nullptr;
}

core::Status ExecutionManagerMetrics::start() noexcept {
    if (sink_ == nullptr || sink_started_ || (counters_.empty() && tick_jitter_ == nullptr)) {
        return {};
    }
    const core::Status started = sink_->start();
    if (started.has_value()) {
        sink_started_ = true;
    }
    return started;
}

core::Status ExecutionManagerMetrics::publish() noexcept {
    if (!sink_started_ || sink_ == nullptr || !sink_->active() ||
        (counters_.empty() && tick_jitter_ == nullptr)) {
        return {};
    }
    return provider_.collect_now();
}

ExecutionManagerMetrics::Counter* ExecutionManagerMetrics::find(std::string_view group) noexcept {
    for (GroupCounter& entry : counters_) {
        if (entry.group == group) {
            return entry.counter;
        }
    }
    return nullptr;
}

const ExecutionManagerMetrics::Counter*
ExecutionManagerMetrics::find(std::string_view group) const noexcept {
    for (const GroupCounter& entry : counters_) {
        if (entry.group == group) {
            return entry.counter;
        }
    }
    return nullptr;
}

std::string ExecutionManagerMetrics::to_string() const {
    std::string text = "ExecutionManagerMetrics(groups=";
    text += std::to_string(counters_.size());
    text += ", sink_active=";
    text += (sink_started_ && sink_ != nullptr && sink_->active()) ? "true" : "false";
    text += ", tick_jitter=";
    text += tick_jitter_ != nullptr ? "true" : "false";
    text += ", counters=[";
    for (std::size_t index = 0; index < counters_.size(); ++index) {
        if (index != 0U) {
            text += ", ";
        }
        text += counters_[index].group;
        text += '=';
        text += std::to_string(counters_[index].counter->read());
    }
    text += "])";
    return text;
}

} // namespace nexigen::exec
