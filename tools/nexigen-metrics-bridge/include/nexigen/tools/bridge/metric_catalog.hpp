// nexigen::tools::bridge — fixed typed metric catalog, labels, and window
// conversion (change nexigen-metrics-bridge; design D4/D4b/D5/D6).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/metrics/metric_gap_reason.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_validity.hpp>
#include <nexigen/metrics/observable_counter.hpp>
#include <nexigen/metrics/state_gauge.hpp>
#include <nexigen/tools/probe/protocol/probe_batch.hpp>
#include <nexigen/tools/probe/protocol/probe_gap_reason.hpp>
#include <nexigen/tools/probe/protocol/probe_health_status.hpp>
#include <nexigen/tools/probe/protocol/probe_series_envelope.hpp>

namespace nexigen::tools::bridge {

/// @brief Typed instrument family selected by the catalog.
enum class BridgeMetricKind : std::uint8_t {
    Statistics,              ///< `DescriptiveStatistics<SingleThreaded, Readable, ResetOnRead>`.
    ObservableCounterU64,    ///< `ObservableCounter<std::uint64_t>`.
    ObservableCounterDouble, ///< `ObservableCounter<double>`.
    State,                   ///< `StateGauge<SingleThreaded, Readable, Cumulative>`.
};

/// @brief Fixed bounded identity of one catalog series (no dynamic storage).
struct SeriesKey {
    std::array<char, 16> source{};  ///< Canonical source label (`cpu`, `pmu`, ...).
    std::array<char, 64> entity{};  ///< Entity label (`host`, `cpu0`, ...).
    std::array<char, 128> cgroup{}; ///< Optional cgroup label.
    std::array<char, 64> device{};  ///< Optional device label.
    std::array<char, 64> metric{};  ///< Metric name.
    std::array<char, 64> unit{};    ///< Optional unit.
    BridgeMetricKind kind{BridgeMetricKind::Statistics}; ///< Instrument family.

    /// @brief Build a bounded key from string views.
    /// @return `true` when every field fits and metric/source are non-empty.
    [[nodiscard]] static bool make(std::string_view source, std::string_view entity,
                                   std::string_view cgroup, std::string_view device,
                                   std::string_view metric, std::string_view unit,
                                   BridgeMetricKind kind, SeriesKey& out) noexcept;

    [[nodiscard]] std::string_view source_view() const noexcept;
    [[nodiscard]] std::string_view entity_view() const noexcept;
    [[nodiscard]] std::string_view cgroup_view() const noexcept;
    [[nodiscard]] std::string_view device_view() const noexcept;
    [[nodiscard]] std::string_view metric_view() const noexcept;
    [[nodiscard]] std::string_view unit_view() const noexcept;

    /// @brief Compare every field.
    friend bool operator==(const SeriesKey&, const SeriesKey&) noexcept = default;

    /// @brief Render the key for diagnostics.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Fixed self-observable counter ids admitted outside `max_series`.
enum class SelfCounterId : std::uint8_t {
    Up = 0,
    L1Errors,
    L1SeriesDropped,
    SeriesOverflow,
    L2Connected,
    L2Gaps,
    L2UnknownSeries,
    PublishCoalesced,
    PublishDropped,
    ThreadSpecFailed,
    TimeBaseAttached,
    TimeBaseErrors,
    SpoolErrors,
    EmReportFailures,
    PhmHealthReportErrors,
    PhmCheckpointErrors,
    SpoolAppended,
    SpoolReplayed,
    SpoolDropped,
    Count,
};

/// @brief One instrument handle set for a registered series.
struct BridgeSeries {
    metrics::DescriptiveStatistics<metrics::ConcurrencyPolicy::SingleThreaded,
                                   metrics::AccessPolicy::Readable,
                                   metrics::ResetPolicy::ResetOnRead>* statistics{nullptr};
    metrics::DescriptiveStatistics<metrics::ConcurrencyPolicy::SingleThreaded,
                                   metrics::AccessPolicy::Readable,
                                   metrics::ResetPolicy::Cumulative>* lifetime{nullptr};
    metrics::ObservableCounter<std::uint64_t, metrics::ConcurrencyPolicy::SingleThreaded,
                               metrics::AccessPolicy::Readable>* counter_u64{nullptr};
    metrics::ObservableCounter<double, metrics::ConcurrencyPolicy::SingleThreaded,
                               metrics::AccessPolicy::Readable>* counter_double{nullptr};
    metrics::StateGauge<metrics::ConcurrencyPolicy::SingleThreaded, metrics::AccessPolicy::Readable,
                        metrics::ResetPolicy::Cumulative>* state{nullptr};

    /// @brief Whether the handle selected for the key's kind is present.
    [[nodiscard]] bool valid(BridgeMetricKind kind) const noexcept;
};

/// @brief One queued explicit gap or unavailable frame.
struct PendingGap {
    SeriesKey key{}; ///< Affected series identity/kind.
    metrics::MetricValidity validity{metrics::MetricValidity::Gap};  ///< Gap kind.
    metrics::MetricGapReason reason{metrics::MetricGapReason::None}; ///< Explicit reason.
    bool has_bounds{false};      ///< Whether start/end are valid.
    std::uint64_t start_ns{0};   ///< Gap start canonical monotonic ns.
    std::uint64_t end_ns{0};     ///< Gap end canonical monotonic ns.
    std::uint64_t lost_count{0}; ///< Observations lost.
};

/// @brief Fixed catalog descriptor for a base or detail L1 metric.
struct CatalogMetricDescriptor {
    std::string_view metric{};                           ///< Metric name.
    std::string_view unit{};                             ///< Canonical unit.
    BridgeMetricKind kind{BridgeMetricKind::Statistics}; ///< Instrument family.
    bool detail_only{false};                             ///< Requires `detail=true`.
};

/// @brief Fixed known L1 descriptors (base + opt-in detail families).
[[nodiscard]] std::span<const CatalogMetricDescriptor> l1_catalog() noexcept;

/// @brief Known classification of one probe metric.
struct ProbeMetricClass {
    BridgeMetricKind kind{BridgeMetricKind::Statistics}; ///< Target instrument family.
    std::string_view default_unit{};                     ///< Default unit when probe omits one.
};

/// @brief Classify a known probe series from its labels.
/// @param labels Probe wire labels.
/// @return Descriptor or `std::nullopt` for unknown metrics.
[[nodiscard]] std::optional<ProbeMetricClass>
classify_probe_metric(const tools::probe::protocol::ProbeSeriesLabels& labels) noexcept;

/// @brief Canonical lowercase label spelling for one probe source kind.
[[nodiscard]] std::string_view
probe_source_lowercase(tools::probe::protocol::ProbeSourceKind source) noexcept;

/// @brief Map probe gap reasons onto the generic metric gap vocabulary.
[[nodiscard]] metrics::MetricGapReason
map_probe_gap_reason(tools::probe::protocol::ProbeGapReason reason) noexcept;

/// @brief Bounded typed metric catalog and window statistics.
///
/// All storage is fixed at construction. Unknown, over-limit, overlong, or
/// duplicate series are rejected and accounted in `bridge.*` self counters;
/// existing series are never evicted silently.
class MetricCatalog {
public:
    /// @brief Maximum per-kind user series slots before lazy registration fails.
    static constexpr std::size_t kMaxSeriesCeiling = 1024U;
    /// @brief Maximum queued explicit gap frames between publish ticks.
    static constexpr std::size_t kMaxPendingGaps = 64U;

    /// @brief Bind the two meters and fixed budgets.
    /// @param host_meter Meter `host`/`1` for catalog series.
    /// @param self_meter Meter `bridge`/`1` for fixed self-series.
    /// @param max_series Shared user series budget (1..1024).
    /// @param lifetime_stats Whether `.lifetime` cumulative summaries are created.
    /// @param detail Whether opt-in detail catalog families are admitted.
    /// @param self_prefix Generated self-series name prefix (validated config).
    MetricCatalog(metrics::Meter* host_meter, metrics::Meter* self_meter, std::uint32_t max_series,
                  bool lifetime_stats, bool detail, std::string self_prefix = "bridge.") noexcept;

    /// @brief Register every always-admitted `bridge.*` self instrument.
    /// @return Success, or the first provider creation error.
    [[nodiscard]] core::Status register_self_instruments() noexcept;

    /// @brief Increment one fixed self counter and publish its new total.
    /// @param id Counter id.
    /// @param delta Non-negative delta.
    void add_self(SelfCounterId id, std::uint64_t delta = 1U) noexcept;
    /// @brief Set one fixed self counter to an absolute value.
    /// @param id Counter id.
    /// @param value New absolute value.
    void set_self(SelfCounterId id, std::uint64_t value) noexcept;
    /// @brief Read one fixed self counter value.
    /// @param id Counter id.
    /// @return Current observed value (0 before registration).
    [[nodiscard]] std::uint64_t self_value(SelfCounterId id) const noexcept;
    /// @brief Record the current `bridge.phm.health_state`.
    /// @param state New health state name (`Ok`, `Warning`, or `Error`).
    void set_phm_health_state(std::string_view state) noexcept;
    /// @brief Current `bridge.phm.health_state` value.
    [[nodiscard]] std::string_view phm_health_state() const noexcept;

    /// @brief Record one L1 sample into the bounded catalog.
    ///
    /// Unknown/overlong/over-limit keys are dropped and counted. Finite values
    /// are folded into the statistics window (and optional `.lifetime`) or
    /// observed into the counter instrument.
    ///
    /// @param source Source label.
    /// @param entity Entity label.
    /// @param device Optional device label.
    /// @param metric Metric name.
    /// @param value Sample value.
    /// @return `true` when recorded; `false` when dropped.
    [[nodiscard]] bool record_l1(std::string_view source, std::string_view entity,
                                 std::string_view device, std::string_view metric,
                                 double value) noexcept;

    /// @brief Convert and record one probe batch into catalog instruments.
    ///
    /// Every finite point feeds the selected window statistics or observable
    /// counter; coalescing increments `bridge.publish.coalesced_total`. Probe
    /// gap markers queue explicit gap frames; `t_utc_ns` and `utc_valid_bits`
    /// are ignored in v1.
    ///
    /// @param batch Decoded probe streaming batch.
    void record_probe_batch(const tools::probe::protocol::ProbeBatch& batch) noexcept;

    /// @brief Convert probe health into lifecycle/source state gauges.
    /// @param health Decoded probe health aggregate.
    void record_probe_health(const tools::probe::protocol::ProbeHealthStatus& health) noexcept;

    /// @brief Queue an explicit probe-stream gap frame from a standalone marker.
    ///
    /// Standalone protocol `Gap` frames carry no series labels (they represent
    /// stream backpressure/resync); they are surfaced as a gap on the probe
    /// lifecycle state series with the marker's canonical bounds/lost count.
    ///
    /// @param gap Decoded standalone probe gap marker.
    void record_probe_gap(const tools::probe::protocol::ProbeGapMarker& gap) noexcept;

    /// @brief Queue an explicit gap or unavailable frame for a key.
    /// @param key Affected series.
    /// @param validity Gap or Unavailable classification.
    /// @param reason Explicit gap reason.
    /// @param start_ns Gap start canonical monotonic ns (0/out-of-order = invalid).
    /// @param end_ns Gap end canonical monotonic ns.
    /// @param lost_count Observations lost.
    void queue_gap(const SeriesKey& key, metrics::MetricValidity validity,
                   metrics::MetricGapReason reason, std::uint64_t start_ns, std::uint64_t end_ns,
                   std::uint64_t lost_count) noexcept;

    /// @brief Build one explicit `MetricFrame` from a pending gap.
    /// @param gap Gap record to encode.
    /// @param fallback_start_ns Publish-window start for invalid bounds.
    /// @param fallback_end_ns Publish-window end stamp.
    /// @param out Destination frame (identity/record filled; sink stamps app/pid).
    /// @return `true` when the labels/identity fit and the frame was built.
    [[nodiscard]] bool build_gap_frame(const PendingGap& gap, std::uint64_t fallback_start_ns,
                                       std::uint64_t fallback_end_ns,
                                       metrics::MetricFrame& out) const noexcept;

    /// @brief Clear all queued gaps after publication.
    void clear_pending_gaps() noexcept { pending_gap_count_ = 0U; }
    /// @brief Queued explicit gaps.
    [[nodiscard]] std::span<const PendingGap> pending_gaps() const noexcept {
        return std::span<const PendingGap>(pending_gaps_.data(), pending_gap_count_);
    }
    /// @brief Reset per-series window coalesce flags after a publish tick.
    void reset_publish_window() noexcept;
    /// @brief Number of admitted user series slots (including `.lifetime`).
    [[nodiscard]] std::uint32_t series_count() const noexcept { return series_slots_used_; }
    /// @brief Number of registered series entries.
    [[nodiscard]] std::uint32_t entry_count() const noexcept { return entry_count_; }
    /// @brief Find an existing series entry, or null.
    [[nodiscard]] const BridgeSeries* find_series(const SeriesKey& key) const noexcept;
    /// @brief Maximum configured shared user series budget.
    [[nodiscard]] std::uint32_t max_series() const noexcept { return max_series_; }
    /// @brief Whether detail families are enabled.
    [[nodiscard]] bool detail_enabled() const noexcept { return detail_; }
    /// @brief Whether `.lifetime` summaries are enabled.
    [[nodiscard]] bool lifetime_stats_enabled() const noexcept { return lifetime_stats_; }

    /// @brief Cold-path diagnostic summary.
    [[nodiscard]] std::string to_string() const;

private:
    struct Entry {
        SeriesKey key{};
        BridgeSeries series{};
        bool recorded_this_window{false};
    };

    [[nodiscard]] BridgeSeries* ensure_series(const SeriesKey& key) noexcept;
    [[nodiscard]] bool create_lifetime_statistics(const SeriesKey& key,
                                                  const contracts::MetricLabels& labels,
                                                  BridgeSeries& series) noexcept;
    [[nodiscard]] bool create_series_instruments(const SeriesKey& key,
                                                 const contracts::MetricLabels& labels,
                                                 BridgeSeries& series) noexcept;
    void record_probe_series(const tools::probe::protocol::ProbeSeriesEnvelope& envelope) noexcept;
    void record_probe_points(Entry& entry, const SeriesKey& key,
                             const tools::probe::protocol::ProbeSeriesEnvelope& envelope) noexcept;
    void record_probe_gaps(const SeriesKey& key,
                           const tools::probe::protocol::ProbeSeriesEnvelope& envelope) noexcept;
    [[nodiscard]] Entry* find_entry(const SeriesKey& key) noexcept;
    [[nodiscard]] const Entry* find_entry(const SeriesKey& key) const noexcept;
    [[nodiscard]] std::optional<CatalogMetricDescriptor>
    classify_l1(std::string_view metric) const noexcept;
    [[nodiscard]] bool make_labels(const SeriesKey& key,
                                   contracts::MetricLabels& out) const noexcept;
    [[nodiscard]] bool append_probe_point(const SeriesKey& key, double value) noexcept;

    metrics::Meter* host_meter_{nullptr};
    metrics::Meter* self_meter_{nullptr};
    std::uint32_t max_series_{128U};
    bool lifetime_stats_{false};
    bool detail_{false};
    std::array<Entry, kMaxSeriesCeiling> entries_{};
    std::uint32_t entry_count_{0U};
    std::uint32_t series_slots_used_{0U};
    std::array<metrics::ObservableCounter<std::uint64_t, metrics::ConcurrencyPolicy::SingleThreaded,
                                          metrics::AccessPolicy::Readable>*,
               static_cast<std::size_t>(SelfCounterId::Count)>
        self_counters_{};
    std::array<std::uint64_t, static_cast<std::size_t>(SelfCounterId::Count)> self_values_{};
    metrics::StateGauge<metrics::ConcurrencyPolicy::SingleThreaded, metrics::AccessPolicy::Readable,
                        metrics::ResetPolicy::Cumulative>* health_state_{nullptr};
    std::array<char, 32> health_state_text_{};
    std::array<PendingGap, kMaxPendingGaps> pending_gaps_{};
    std::size_t pending_gap_count_{0U};
    std::string self_prefix_{"bridge."};
};

/// @brief Names of the fixed `bridge.*` self counters in id order.
[[nodiscard]] std::string_view self_counter_name(SelfCounterId id) noexcept;

} // namespace nexigen::tools::bridge
