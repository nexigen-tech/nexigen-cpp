// nexigen::metrics — shared instrument boilerplate (detail).
//
// Every instrument repeats the same classification scaffolding: the
// type-erased destroy hook, the kind/concurrency/access/reset + identity
// prefix of a harvested record, and the kind/concurrency/access/reset
// classification in to_string/to_json. These free helpers centralize that
// boilerplate so it lives in one place.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics::detail {

/// @brief Placement-destruct an instrument through its type-erased destroy hook.
///
/// The instrument's destructor is public, so no friendship is required; the
/// registry stores this instantiation next to the erased object pointer.
///
/// @tparam Instrument Concrete instrument type to destroy.
/// @param object Pointer to the fully constructed instrument; must be non-null
///        and must point to an object of exactly `Instrument`.
template <class Instrument> void destroy_instrument(void* object) noexcept {
    static_cast<Instrument*>(object)->~Instrument();
}

/// @brief Build the classification and identity prefix of a harvested record.
///
/// The kind-specific payload (scalar, statistics, histogram, state) is filled
/// separately by the instrument; this helper only stamps the policy enums and
/// copies the identity.
///
/// @param kind Instrument kind stored in the record.
/// @param concurrency Concurrency policy the instrument was created with.
/// @param access Access policy the instrument was created with.
/// @param reset Reset policy the instrument was created with.
/// @param identity Meter/metric identity to copy, or `nullptr` to leave the
///        record identity zeroed.
/// @return A record with classification and identity set and the payload zeroed.
inline MetricRecord make_record(MetricKind kind, ConcurrencyPolicy concurrency, AccessPolicy access,
                                ResetPolicy reset, const MetricIdentity* identity) {
    MetricRecord record{};
    record.kind = kind;
    record.concurrency = concurrency;
    record.access = access;
    record.reset = reset;
    if (identity != nullptr) {
        record.identity = *identity;
    }
    return record;
}

/// @brief Append the `kind/concurrency/access/reset` classification to a diagnostic.
///
/// @param out Destination string, appended in place.
/// @param kind Instrument kind to render.
/// @param concurrency Concurrency policy to render.
/// @param access Access policy to render.
/// @param reset Reset policy to render.
/// @note Uses the constexpr enum `to_string` helpers (project mandate 9);
///       allocates as part of the diagnostic string, so cold path only.
inline void append_classification(std::string& out, MetricKind kind, ConcurrencyPolicy concurrency,
                                  AccessPolicy access, ResetPolicy reset) {
    out += std::string(metrics::to_string(kind));
    out += ", concurrency=" + std::string(metrics::to_string(concurrency));
    out += ", access=" + std::string(metrics::to_string(access));
    out += ", reset=" + std::string(metrics::to_string(reset));
}

/// @brief Write the `kind/concurrency/access/reset` classification as JSON.
///
/// @param j Destination JSON object; overwritten with the four canonical name
///        strings.
/// @param kind Instrument kind to render.
/// @param concurrency Concurrency policy to render.
/// @param access Access policy to render.
/// @param reset Reset policy to render.
/// @note Project mandate 10 (JSON); allocates, cold path only. The body lives
///       in `src/metrics/snapshot_format.cpp` so inline `to_json` templates stay
///       parser-free.
void write_classification_json(nlohmann::json& j, MetricKind kind, ConcurrencyPolicy concurrency,
                               AccessPolicy access, ResetPolicy reset) noexcept;

/// @brief Write a counter's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current counter value.
void write_counter_value_json(nlohmann::json& j, std::uint64_t value) noexcept;

/// @brief Write an int64 gauge's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current gauge value.
void write_gauge_value_json(nlohmann::json& j, std::int64_t value) noexcept;

/// @brief Write a double gauge's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current gauge value.
void write_gauge_value_json(nlohmann::json& j, double value) noexcept;

/// @brief Write a state gauge's `value` string field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current state text.
void write_state_gauge_value_json(nlohmann::json& j, std::string_view value) noexcept;

/// @brief Write a descriptive-statistics snapshot into `statistics`.
/// @param j Destination JSON object.
/// @param snapshot Current statistics snapshot.
void write_statistics_field_json(nlohmann::json& j, const StatisticsSnapshot& snapshot) noexcept;

/// @brief Write an explicit histogram's `bounds` count (compiled helper).
/// @param j Destination JSON object.
/// @param bounds Configured explicit bound count.
void write_explicit_histogram_bounds_json(nlohmann::json& j, std::uint32_t bounds) noexcept;

/// @brief Write an exponential histogram's `scale` field (compiled helper).
/// @param j Destination JSON object.
/// @param scale Configured scale.
void write_exponential_histogram_scale_json(nlohmann::json& j, std::int32_t scale) noexcept;

} // namespace nexigen::metrics::detail
