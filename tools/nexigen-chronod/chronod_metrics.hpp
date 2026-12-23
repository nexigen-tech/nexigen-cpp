// nexigen-chronod — metric catalogue for meter `chronod`/`1.0.0`.
//
// The catalogue is telemetry-transport agnostic: it registers instruments on a
// borrowed `metrics::Meter` and records/harvests synchronously on the publish
// tick. `nexigen-chronod` owns the provider and the iceoryx2 sink; unit tests
// can bind a fake sink and verify the same instrument semantics.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/state_gauge.hpp>

namespace nexigen::chronod {

/// @brief Meter name published by `nexigen-chronod`.
inline constexpr std::string_view kMeterName = "chronod";
/// @brief Meter version published by `nexigen-chronod`.
inline constexpr std::string_view kMeterVersion = "1.0.0";

/// @brief Canonical state-gauge spelling for a time-base status.
///
/// @param status Published status.
/// @return `NotReady`, `Ready`, `Degraded` or `Lost`.
[[nodiscard]] constexpr std::string_view status_state_name(chrono::TimeBaseStatus status) noexcept {
    switch (status) {
        case chrono::TimeBaseStatus::NotReady: return "NotReady";
        case chrono::TimeBaseStatus::Ready:    return "Ready";
        case chrono::TimeBaseStatus::Degraded: return "Degraded";
        case chrono::TimeBaseStatus::Lost:     return "Lost";
    }
    return "Unknown";
}

/// @brief Canonical state-gauge spelling for a synchronization mode.
///
/// @param mode Published synchronization mode.
/// @return `Standalone`, `PtpSynced` or `Holdover`.
[[nodiscard]] constexpr std::string_view sync_mode_state_name(chrono::SyncMode mode) noexcept {
    switch (mode) {
        case chrono::SyncMode::Standalone: return "Standalone";
        case chrono::SyncMode::PtpSynced:  return "PtpSynced";
        case chrono::SyncMode::Holdover:   return "Holdover";
    }
    return "Unknown";
}

/// @brief Registered `chronod` instruments and synchronous recording helpers.
///
/// All instruments are single-threaded because `nexigen-chronod` records and
/// harvests them on the same publish tick with a zero-interval provider.
struct MetricCatalogue {
    using Counter =
        metrics::Counter<metrics::ConcurrencyPolicy::SingleThreaded,
                         metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>;
    using Gauge = metrics::Gauge<std::int64_t, metrics::ConcurrencyPolicy::SingleThreaded,
                                 metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>;
    using Histogram = metrics::ExplicitBucketHistogram<metrics::ConcurrencyPolicy::SingleThreaded,
                                                       metrics::AccessPolicy::Readable,
                                                       metrics::ResetPolicy::Cumulative>;
    using State =
        metrics::StateGauge<metrics::ConcurrencyPolicy::SingleThreaded,
                            metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>;

    /// @brief Explicit bucket upper bounds for `chronod.publish_latency_ns`.
    static constexpr std::array<double, 10> publish_latency_bounds{
        1'000.0,   5'000.0,     10'000.0,    50'000.0,     100'000.0,
        500'000.0, 1'000'000.0, 5'000'000.0, 10'000'000.0, 50'000'000.0};
    /// @brief Explicit bucket upper bounds for `chronod.domain_uncertainty_ns`.
    static constexpr std::array<double, 8> uncertainty_bounds{
        1'000.0,     10'000.0,     50'000.0,      100'000.0,
        1'000'000.0, 10'000'000.0, 100'000'000.0, 1'000'000'000.0};

    Counter* publish_total{nullptr};
    Counter* clock_read_failures_total{nullptr};
    Counter* domain_bind_failures_total{nullptr};
    Counter* history_entries_total{nullptr};
    Counter* history_write_failures_total{nullptr};
    Counter* telemetry_mirror_failures_total{nullptr};
    Counter* telemetry_spool_dropped_total{nullptr};
    Counter* telemetry_replay_records_total{nullptr};
    Gauge* domains_bound{nullptr};
    Histogram* publish_latency_ns{nullptr};
    Histogram* domain_uncertainty_ns{nullptr};
    State* time_base_status{nullptr};
    State* sync_mode{nullptr};

    std::uint64_t seen_history_entries{0U};
    std::uint64_t seen_history_failures{0U};

    /// @brief Register every catalogue instrument on `meter`.
    ///
    /// Fail-fast: the first registration error is reported through
    /// `failed_name` (the metric name) and the method returns `false`.
    ///
    /// @param meter Meter `chronod`/`1.0.0`.
    /// @param failed_name Receives the failing metric name on error.
    /// @return `true` when every instrument was registered.
    [[nodiscard]] bool register_on(metrics::Meter& meter, std::string_view& failed_name) noexcept {
        if (!create_counter(meter, "chronod.publish_total", publish_total, failed_name) ||
            !create_counter(meter, "chronod.clock_read_failures_total", clock_read_failures_total,
                            failed_name) ||
            !create_counter(meter, "chronod.domain_bind_failures_total", domain_bind_failures_total,
                            failed_name) ||
            !create_counter(meter, "chronod.history_entries_total", history_entries_total,
                            failed_name) ||
            !create_counter(meter, "chronod.history_write_failures_total",
                            history_write_failures_total, failed_name) ||
            !create_counter(meter, "chronod.telemetry_mirror_failures_total",
                            telemetry_mirror_failures_total, failed_name) ||
            !create_counter(meter, "chronod.telemetry_spool_dropped_total",
                            telemetry_spool_dropped_total, failed_name) ||
            !create_counter(meter, "chronod.telemetry_replay_records_total",
                            telemetry_replay_records_total, failed_name)) {
            return false;
        }
        if (auto created = meter.create_gauge<std::int64_t>("chronod.domains_bound");
            created.has_value()) {
            domains_bound = *created;
        } else {
            failed_name = "chronod.domains_bound";
            return false;
        }
        if (!create_histogram(meter, "chronod.publish_latency_ns", publish_latency_bounds.data(),
                              publish_latency_bounds.size(), "ns", publish_latency_ns,
                              failed_name) ||
            !create_histogram(meter, "chronod.domain_uncertainty_ns", uncertainty_bounds.data(),
                              uncertainty_bounds.size(), "ns", domain_uncertainty_ns,
                              failed_name)) {
            return false;
        }
        if (auto created = meter.create_state("chronod.time_base_status"); created.has_value()) {
            time_base_status = *created;
        } else {
            failed_name = "chronod.time_base_status";
            return false;
        }
        if (auto created = meter.create_state("chronod.sync_mode"); created.has_value()) {
            sync_mode = *created;
        } else {
            failed_name = "chronod.sync_mode";
            return false;
        }
        return true;
    }

    /// @brief Record one successful generation publication and its duration.
    void record_publish(std::uint64_t latency_ns) noexcept {
        if (publish_total != nullptr) {
            publish_total->inc();
        }
        if (publish_latency_ns != nullptr) {
            publish_latency_ns->record(static_cast<double>(latency_ns));
        }
    }

    /// @brief Record one skipped tick caused by a failing clock read.
    void record_clock_failure() noexcept {
        if (clock_read_failures_total != nullptr) {
            clock_read_failures_total->inc();
        }
    }

    /// @brief Account for declared domains that failed to bind.
    void add_domain_bind_failures(std::uint64_t count) noexcept {
        if (domain_bind_failures_total != nullptr && count > 0U) {
            domain_bind_failures_total->add(count);
        }
    }

    /// @brief Publish the number of currently bound hardware domains.
    void set_domains_bound(std::uint64_t count) noexcept {
        if (domains_bound != nullptr) {
            domains_bound->set(static_cast<std::int64_t>(count));
        }
    }

    /// @brief Record the maximum domain uncertainty observed in a publication.
    void record_domain_uncertainty(std::uint64_t uncertainty_ns) noexcept {
        if (domain_uncertainty_ns != nullptr) {
            domain_uncertainty_ns->record(static_cast<double>(uncertainty_ns));
        }
    }

    /// @brief Publish the current time-base status state.
    void set_time_base_status(chrono::TimeBaseStatus status) noexcept {
        if (time_base_status != nullptr) {
            static_cast<void>(time_base_status->set(status_state_name(status)));
        }
    }

    /// @brief Publish the current synchronization-mode state.
    void set_sync_mode(chrono::SyncMode mode) noexcept {
        if (sync_mode != nullptr) {
            static_cast<void>(sync_mode->set(sync_mode_state_name(mode)));
        }
    }

    /// @brief Synchronize cumulative history writer counters into deltas.
    void update_history(std::uint64_t entries, std::uint64_t failures) noexcept {
        if (entries > seen_history_entries && history_entries_total != nullptr) {
            history_entries_total->add(entries - seen_history_entries);
        }
        if (entries >= seen_history_entries) {
            seen_history_entries = entries;
        }
        if (failures > seen_history_failures && history_write_failures_total != nullptr) {
            history_write_failures_total->add(failures - seen_history_failures);
        }
        if (failures >= seen_history_failures) {
            seen_history_failures = failures;
        }
    }

    /// @brief Account for a telemetry mirror failure episode/increment.
    void add_mirror_failures(std::uint64_t count) noexcept {
        if (telemetry_mirror_failures_total != nullptr && count > 0U) {
            telemetry_mirror_failures_total->add(count);
        }
    }

    /// @brief Account for spool-drop increments.
    void add_spool_dropped(std::uint64_t count) noexcept {
        if (telemetry_spool_dropped_total != nullptr && count > 0U) {
            telemetry_spool_dropped_total->add(count);
        }
    }

    /// @brief Account for replayed-record increments.
    void add_replay_records(std::uint64_t count) noexcept {
        if (telemetry_replay_records_total != nullptr && count > 0U) {
            telemetry_replay_records_total->add(count);
        }
    }

private:
    static bool create_counter(metrics::Meter& meter, std::string_view name, Counter*& out,
                               std::string_view& failed_name) noexcept {
        auto created = meter.create_counter(name);
        if (!created.has_value()) {
            failed_name = name;
            return false;
        }
        out = *created;
        return true;
    }

    static bool create_histogram(metrics::Meter& meter, std::string_view name, const double* bounds,
                                 std::size_t bound_count, std::string_view unit, Histogram*& out,
                                 std::string_view& failed_name) noexcept {
        auto created = meter.create_explicit_histogram(
            name, std::span<const double>(bounds, bound_count), unit);
        if (!created.has_value()) {
            failed_name = name;
            return false;
        }
        out = *created;
        return true;
    }
};

} // namespace nexigen::chronod
