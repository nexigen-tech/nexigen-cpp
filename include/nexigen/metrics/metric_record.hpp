// nexigen::metrics — one harvested metric (design D12; spec
// metrics/metric-provider "Record and batch snapshot serialization").
#pragma once

#include <cstddef>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/metric_identity.hpp>
#include <nexigen/metrics/metric_value.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_gap_reason.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/metric_validity.hpp>
#include <nexigen/metrics/reset_policy.hpp>
#include <nexigen/metrics/scalar_value.hpp>
#include <nexigen/metrics/state_value.hpp>
#include <nexigen/metrics/statistics_snapshot.hpp>

namespace nexigen::metrics {

namespace detail {

/// @brief Abort the process when a payload accessor sees a mismatched kind.
///
/// Unconditional in every build: the accessors are the type-safe entry point,
/// and reading a non-active union member would otherwise be undefined behavior.
/// `-fno-exceptions` makes `std::abort` the matching cold-path failure mode.
[[noreturn]] inline void reject_payload_access() noexcept {
    std::abort();
}

} // namespace detail

/// @brief One harvested metric: identity, classification, gap metadata, payload.
///
/// The kind-specific payload is a union sized to the largest variant; `kind`
/// selects the active member, and the policy fields record the compile-time
/// template arguments the instrument was created with. The validity/gap fields
/// precede the union: valid records default to `Valid`/`None`/zero, while gap
/// records keep the affected identity/labels and never replace a value with
/// zero. The whole record is trivially copyable and fixed-size so it can be
/// embedded in a `MetricFrame`.
///
/// @note Spec `metrics/metric-provider`, requirement "Background harvesting
///       and collection period" (each record carries the full identity).
/// @note Spec `metrics/snapshot-format`, requirement "MetricRecord
///       deserialization selects the union member by kind".
struct MetricRecord {
    MetricIdentity identity{};            ///< Owning meter, metric name, and unit.
    MetricKind kind{MetricKind::Counter}; ///< Instrument family / active payload.
    ConcurrencyPolicy concurrency{ConcurrencyPolicy::SingleThreaded}; ///< Writer policy.
    AccessPolicy access{AccessPolicy::Readable};                      ///< Read surface.
    ResetPolicy reset{ResetPolicy::Cumulative};                       ///< Window policy.
    MetricValidity validity{MetricValidity::Valid};    ///< Validity/gap classification.
    MetricGapReason gap_reason{MetricGapReason::None}; ///< Gap reason when not valid.
    std::uint64_t gap_start_ns{0}; ///< Inclusive gap window start (monotonic ns).
    std::uint64_t gap_end_ns{0};   ///< Inclusive gap window end (monotonic ns).
    std::uint64_t lost_count{0};   ///< Observations lost in the gap window.
    /// @brief Kind-specific payload; only the member selected by `kind` is valid.
    union {
        ScalarValue scalar{};          ///< Active for `Counter` and `Gauge`.
        StatisticsSnapshot statistics; ///< Active for `DescriptiveStatistics`.
        HistogramSnapshot histogram;   ///< Active for both histogram kinds.
        StateValue state;              ///< Active for `State`.
    };

    /// @brief Access the scalar payload of a counter or gauge record.
    ///
    /// @return Scalar payload reference.
    /// @warning Aborts the process when `kind` is not `Counter` or `Gauge`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] ScalarValue& scalar_value() noexcept {
        if (kind != MetricKind::Counter && kind != MetricKind::Gauge &&
            kind != MetricKind::ObservableCounter) {
            detail::reject_payload_access();
        }
        return scalar;
    }

    /// @brief Const overload of `scalar_value()`.
    ///
    /// @return Const scalar payload reference.
    /// @warning Aborts the process when `kind` is not `Counter` or `Gauge`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] const ScalarValue& scalar_value() const noexcept {
        if (kind != MetricKind::Counter && kind != MetricKind::Gauge &&
            kind != MetricKind::ObservableCounter) {
            detail::reject_payload_access();
        }
        return scalar;
    }

    /// @brief Access the statistics payload of a descriptive-statistics record.
    ///
    /// @return Statistics payload reference.
    /// @warning Aborts the process when `kind` is not `DescriptiveStatistics`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] StatisticsSnapshot& statistics_value() noexcept {
        if (kind != MetricKind::DescriptiveStatistics) {
            detail::reject_payload_access();
        }
        return statistics;
    }

    /// @brief Const overload of `statistics_value()`.
    ///
    /// @return Const statistics payload reference.
    /// @warning Aborts the process when `kind` is not `DescriptiveStatistics`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] const StatisticsSnapshot& statistics_value() const noexcept {
        if (kind != MetricKind::DescriptiveStatistics) {
            detail::reject_payload_access();
        }
        return statistics;
    }

    /// @brief Access the histogram payload of either histogram record.
    ///
    /// @return Histogram payload reference.
    /// @warning Aborts the process when `kind` is not a histogram kind.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] HistogramSnapshot& histogram_value() noexcept {
        if (kind != MetricKind::ExplicitHistogram && kind != MetricKind::ExponentialHistogram) {
            detail::reject_payload_access();
        }
        return histogram;
    }

    /// @brief Const overload of `histogram_value()`.
    ///
    /// @return Const histogram payload reference.
    /// @warning Aborts the process when `kind` is not a histogram kind.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] const HistogramSnapshot& histogram_value() const noexcept {
        if (kind != MetricKind::ExplicitHistogram && kind != MetricKind::ExponentialHistogram) {
            detail::reject_payload_access();
        }
        return histogram;
    }

    /// @brief Access the state payload of a state-gauge record.
    ///
    /// @return State payload reference.
    /// @warning Aborts the process when `kind` is not `State`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] StateValue& state_value() noexcept {
        if (kind != MetricKind::State) {
            detail::reject_payload_access();
        }
        return state;
    }

    /// @brief Const overload of `state_value()`.
    ///
    /// @return Const state payload reference.
    /// @warning Aborts the process when `kind` is not `State`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] const StateValue& state_value() const noexcept {
        if (kind != MetricKind::State) {
            detail::reject_payload_access();
        }
        return state;
    }

    /// @brief Return the active payload as a uniform `MetricValue`.
    ///
    /// @return Value holding the member selected by `kind`.
    /// @note Spec `metrics/snapshot-format`, requirement "MetricRecord exposes
    ///       type-safe payload accessors".
    [[nodiscard]] MetricValue value() const {
        switch (kind) {
            case MetricKind::Counter: return MetricValue{scalar.counter};
            case MetricKind::Gauge:
                return scalar.is_double ? MetricValue{scalar.gauge_double}
                                        : MetricValue{scalar.gauge_int};
            case MetricKind::ObservableCounter:
                return scalar.is_double ? MetricValue{scalar.gauge_double}
                                        : MetricValue{scalar.counter};
            case MetricKind::DescriptiveStatistics: return MetricValue{statistics};
            case MetricKind::State:                 return MetricValue{state};
            default:                                return MetricValue{histogram};
        }
    }

    /// @brief Render the record as a cold-path diagnostic string.
    ///
    /// @return Human-readable text carrying the identity and active payload.
    /// @note Spec `metrics/policy-enums`, requirement "Public type diagnostic
    ///       strings"; diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<MetricRecord>);
/// @brief Pinned byte size of `MetricRecord`.
/// @note Spec `metrics/snapshot-format`, requirement "Labelled, gap-aware
///       snapshot serialization".
inline constexpr std::size_t metric_record_size = sizeof(MetricRecord);
/// @brief Pinned offset of the record payload union.
inline constexpr std::size_t metric_record_payload_offset = offsetof(MetricRecord, scalar);
static_assert(metric_record_size == 5632U, "MetricRecord layout is a wire constant");
static_assert(metric_record_payload_offset == 1440U, "record payload offset is a wire constant");
static_assert(offsetof(MetricRecord, kind) == 1409U, "record kind follows identity");
static_assert(offsetof(MetricRecord, validity) == 1413U, "validity follows the policies");
static_assert(offsetof(MetricRecord, gap_reason) == 1414U, "gap reason follows validity");
static_assert(offsetof(MetricRecord, gap_start_ns) == 1416U, "gap start offset is a wire constant");
static_assert(offsetof(MetricRecord, gap_end_ns) == 1424U, "gap end offset is a wire constant");
static_assert(offsetof(MetricRecord, lost_count) == 1432U, "lost count offset is a wire constant");

/// @brief Free diagnostic helper mirroring `MetricRecord::to_string()`.
///
/// @param record Record to render.
/// @return The same text the member returns.
/// @note Spec `metrics/policy-enums`, requirement "Public type diagnostic
///       strings"; diagnostic only (project mandate 9).
[[nodiscard]] std::string to_string(const MetricRecord& record);

/// @brief Write a record as JSON (cold path).
///
/// @param j Output JSON object with identity, the four policies, and the
///        payload selected by `kind`.
/// @param record Record to serialize.
/// @note Spec `metrics/snapshot-format`, requirement "MetricRecord
///       deserialization selects the union member by kind"; JSON only (project
///       mandate 10).
void to_json(nlohmann::json& j, const MetricRecord& record);
/// @brief Parse a record from JSON without throwing.
///
/// Reads `identity` and the four policy enums first, then exactly one payload
/// object according to `kind`: `scalar`, `statistics`, `state`, or `histogram`.
/// An unknown kind leaves the payload untouched.
///
/// @param j JSON object to read.
/// @param out Destination, fields updated independently.
/// @note Spec `metrics/snapshot-format`, requirement "MetricRecord
///       deserialization selects the union member by kind".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricRecord& out) noexcept;

/// @brief Parse a flat `JsonFileMetricSink` record without throwing.
///
/// Reads the sink's flat schema (`meter`/`version`/`metric`/`unit`, the four
/// policies, and the kind-specific payload) instead of the canonical nested
/// `identity` + payload layout. A gauge `value` becomes `gauge_int` when the
/// JSON number is an integer and `gauge_double` otherwise, restoring
/// `is_double`.
///
/// @param j JSON object written by `JsonFileMetricSink`.
/// @param out Destination, fields updated independently.
/// @note Spec `metrics/metric-sinks`, requirement "Sink records round-trip
///       through the flat reader".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json_sink_record(const nlohmann::json& j, MetricRecord& out) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricRecord`, rendering its diagnostic text.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricRecord> : std::formatter<std::string_view> {
    /// @brief Format the record through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Record to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::metrics::MetricRecord& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
