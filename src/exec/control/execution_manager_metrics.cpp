// nexigen::exec — execution-manager metric surface
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/control/execution_manager_metrics.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metric_record.hpp>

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

/// @brief Compiled state behind `ExecutionManagerMetrics`.
class ExecutionManagerMetrics::Impl {
public:
    /// @brief Counter instrument owned by this meter.
    ///
    /// Multi-threaded sharding keeps a future harvester or diagnostic reader
    /// safe while the supervisor records; the counter remains cumulative.
    using Counter =
        metrics::Counter<metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                         metrics::ResetPolicy::Cumulative>;

    /// @brief Histogram type of the supervisor-tick jitter metric.
    using TickJitterHistogram =
        metrics::ExplicitBucketHistogram<metrics::ConcurrencyPolicy::MultiThreaded,
                                         metrics::AccessPolicy::Readable,
                                         metrics::ResetPolicy::Cumulative>;

    /// @brief One registered group and its counter.
    struct GroupCounter {
        std::string group{};       ///< Resource-group name.
        Counter* counter{nullptr}; ///< Registry-owned `exec.cpu.throttled_usec.<group>`.
    };
    struct AggregateCounter {
        std::string name{};        ///< Fixed aggregate metric name.
        Counter* counter{nullptr}; ///< Registry-owned aggregate counter.
    };

    Impl(std::uint32_t max_groups, std::string_view run_id, std::uint32_t max_explicit_histograms)
        : sink_(make_sink(run_id)),
          provider_(provider_config(max_groups, max_explicit_histograms), *sink_) {
        const core::Result<metrics::Meter*> meter = provider_.get_meter("exec", "1.0.0");
        if (meter.has_value()) {
            meter_ = *meter;
        }
    }

    /// @brief Build the zero-interval provider configuration.
    ///
    /// @param max_groups Counter capacity to reserve.
    /// @param max_explicit_histograms Explicit-histogram capacity to reserve.
    /// @return Configuration with one meter slot, the requested histogram
    ///         capacity and no background harvester.
    [[nodiscard]] static metrics::ValidatedMetricProviderConfig
    provider_config(std::uint32_t max_groups, std::uint32_t max_explicit_histograms = 1U) noexcept {
        metrics::MetricCapacityConfig::Builder capacity_builder;
        capacity_builder.set_max_meters(1U)
            .set_max_counters(
                std::max(1U, max_groups) +
                static_cast<std::uint32_t>(execution_manager_aggregate_counters.size()))
            .set_max_gauges(0U)
            .set_max_states(0U)
            .set_max_statistics(0U)
            .set_max_explicit_histograms(max_explicit_histograms)
            .set_max_exponential_histograms(0U);
        auto capacity = capacity_builder.build();
        metrics::ValidatedMetricProviderConfig::Builder builder;
        builder.set_collect_interval(std::chrono::nanoseconds{0});
        if (capacity) {
            builder.set_capacity(std::move(*capacity));
        }
        const auto config = builder.build();
        return *config;
    }

    [[nodiscard]] core::Result<void, RegistrationFailure> register_group(std::string_view group) {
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

    [[nodiscard]] core::Result<void, RegistrationFailure> register_tick_jitter() {
        const std::string_view instrument = tick_jitter_metric_name;
        if (tick_jitter_ != nullptr) {
            return std::unexpected(
                RegistrationFailure{core::ErrorCode::InvalidArgument, instrument});
        }
        if (meter_ == nullptr) {
            return std::unexpected(
                RegistrationFailure{core::ErrorCode::NotInitialized, instrument});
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

    [[nodiscard]] core::Result<void, RegistrationFailure> register_aggregate_counters() {
        for (const std::string_view name : execution_manager_aggregate_counters) {
            if (find_aggregate(name) != nullptr) {
                continue;
            }
            if (meter_ == nullptr) {
                return std::unexpected(RegistrationFailure{core::ErrorCode::NotInitialized, name});
            }
            const core::Result<Counter*> created =
                meter_->create_counter<metrics::ConcurrencyPolicy::MultiThreaded>(name, "1");
            if (!created.has_value()) {
                return std::unexpected(RegistrationFailure{created.error(), name});
            }
            aggregates_.push_back(AggregateCounter{std::string(name), *created});
        }
        return {};
    }

    void add_aggregate(std::string_view name, std::uint64_t delta = 1U) noexcept {
        if (Counter* const counter = find_aggregate(name); counter != nullptr) {
            counter->add(delta);
        }
    }

    [[nodiscard]] std::uint64_t aggregate_value(std::string_view name) const noexcept {
        const Counter* const counter = find_aggregate(name);
        return counter == nullptr ? 0U : counter->read();
    }

    [[nodiscard]] core::Status start() noexcept {
        if (sink_ == nullptr || sink_started_ ||
            (counters_.empty() && aggregates_.empty() && tick_jitter_ == nullptr)) {
            return {};
        }
        const core::Status started = sink_->start();
        if (started.has_value()) {
            sink_started_ = true;
        }
        return started;
    }

    void add_throttled_usec(std::string_view group, std::uint64_t throttled_usec) noexcept {
        if (Counter* const counter = find(group); counter != nullptr) {
            counter->add(throttled_usec);
        }
    }

    void record_tick_jitter_us(double tick_us) noexcept {
        if (tick_jitter_ != nullptr) {
            tick_jitter_->record(tick_us);
        }
    }

    [[nodiscard]] bool has_tick_jitter() const noexcept { return tick_jitter_ != nullptr; }

    [[nodiscard]] metrics::HistogramSnapshot tick_jitter_snapshot() const noexcept {
        return tick_jitter_ == nullptr ? metrics::HistogramSnapshot{} : tick_jitter_->read();
    }

    [[nodiscard]] std::optional<metrics::MetricRecord> tick_jitter_record() const noexcept {
        if (tick_jitter_ == nullptr) {
            return std::nullopt;
        }
        return tick_jitter_->snapshot();
    }

    [[nodiscard]] std::uint64_t throttled_usec(std::string_view group) const noexcept {
        const Counter* const counter = find(group);
        return counter == nullptr ? 0U : counter->read();
    }

    [[nodiscard]] bool has_group(std::string_view group) const noexcept {
        return find(group) != nullptr;
    }

    [[nodiscard]] core::Status publish() noexcept {
        if (!sink_started_ || sink_ == nullptr || !sink_->active() ||
            (counters_.empty() && aggregates_.empty() && tick_jitter_ == nullptr)) {
            return {};
        }
        return provider_.collect_now();
    }

    [[nodiscard]] Counter* find(std::string_view group) noexcept {
        for (GroupCounter& entry : counters_) {
            if (entry.group == group) {
                return entry.counter;
            }
        }
        return nullptr;
    }

    [[nodiscard]] const Counter* find(std::string_view group) const noexcept {
        for (const GroupCounter& entry : counters_) {
            if (entry.group == group) {
                return entry.counter;
            }
        }
        return nullptr;
    }

    [[nodiscard]] Counter* find_aggregate(std::string_view name) noexcept {
        for (AggregateCounter& entry : aggregates_) {
            if (entry.name == name) {
                return entry.counter;
            }
        }
        return nullptr;
    }

    [[nodiscard]] const Counter* find_aggregate(std::string_view name) const noexcept {
        for (const AggregateCounter& entry : aggregates_) {
            if (entry.name == name) {
                return entry.counter;
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::string to_string() const {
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
            const GroupCounter& entry = counters_[index];
            text += entry.group;
            text += '=';
            text += entry.counter != nullptr ? std::to_string(entry.counter->read()) : "0";
        }
        text += "])";
        return text;
    }

private:
    std::unique_ptr<ExecutionManagerMetricSink> sink_{}; ///< Transport sink, or null fallback.
    metrics::MetricProvider provider_;                   ///< Instrument registry and factory.
    metrics::Meter* meter_{nullptr};       ///< Execution-manager meter, or null on startup failure.
    std::vector<GroupCounter> counters_{}; ///< One counter per budgeted group.
    std::vector<AggregateCounter> aggregates_{}; ///< Fixed aggregate counters.
    TickJitterHistogram* tick_jitter_{nullptr};  ///< `exec.supervisor.tick_jitter_us`, when set.
    bool sink_started_{false};                   ///< The transport sink was started successfully.
};

ExecutionManagerMetrics::ExecutionManagerMetrics(std::uint32_t max_groups, std::string_view run_id,
                                                 std::uint32_t max_explicit_histograms)
    : impl_(std::make_unique<Impl>(max_groups, run_id, max_explicit_histograms)) {}

ExecutionManagerMetrics::~ExecutionManagerMetrics() = default;

std::string ExecutionManagerMetrics::metric_name(std::string_view group) {
    std::string name(throttled_usec_metric_prefix);
    name.append(group);
    return name;
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionManagerMetrics::register_group(std::string_view group) {
    return impl_->register_group(group);
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionManagerMetrics::register_tick_jitter() {
    return impl_->register_tick_jitter();
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionManagerMetrics::register_aggregate_counters() {
    return impl_->register_aggregate_counters();
}

void ExecutionManagerMetrics::add_aggregate(std::string_view name, std::uint64_t delta) noexcept {
    impl_->add_aggregate(name, delta);
}

std::uint64_t ExecutionManagerMetrics::aggregate_value(std::string_view name) const noexcept {
    return impl_->aggregate_value(name);
}

core::Status ExecutionManagerMetrics::start() noexcept {
    return impl_->start();
}

void ExecutionManagerMetrics::add_throttled_usec(std::string_view group,
                                                 std::uint64_t throttled_usec) noexcept {
    impl_->add_throttled_usec(group, throttled_usec);
}

void ExecutionManagerMetrics::record_tick_jitter_us(double tick_us) noexcept {
    impl_->record_tick_jitter_us(tick_us);
}

bool ExecutionManagerMetrics::has_tick_jitter() const noexcept {
    return impl_->has_tick_jitter();
}

metrics::HistogramSnapshot ExecutionManagerMetrics::tick_jitter_snapshot() const noexcept {
    return impl_->tick_jitter_snapshot();
}

std::optional<metrics::MetricRecord> ExecutionManagerMetrics::tick_jitter_record() const noexcept {
    return impl_->tick_jitter_record();
}

std::uint64_t ExecutionManagerMetrics::throttled_usec(std::string_view group) const noexcept {
    return impl_->throttled_usec(group);
}

bool ExecutionManagerMetrics::has_group(std::string_view group) const noexcept {
    return impl_->has_group(group);
}

core::Status ExecutionManagerMetrics::publish() noexcept {
    return impl_->publish();
}

std::string ExecutionManagerMetrics::to_string() const {
    return impl_->to_string();
}

} // namespace nexigen::exec
