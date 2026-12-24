// nexigen::contracts — bounded generic metric labels.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::contracts {

/// @brief Maximum number of labels carried by one metric identity.
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::size_t max_metric_labels = 8U;
/// @brief Maximum key length in bytes (the stored buffer adds one NUL).
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::size_t max_metric_label_key_length = 15U;
/// @brief Maximum value length in bytes (the stored buffer adds one NUL).
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::size_t max_metric_label_value_length = 127U;
/// @brief Inline capacity of one key buffer including the terminating NUL.
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::size_t metric_label_key_capacity = max_metric_label_key_length + 1U;
/// @brief Inline capacity of one value buffer including the terminating NUL.
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::size_t metric_label_value_capacity = max_metric_label_value_length + 1U;

/// @brief Canonical identity keys reserved by the wire/schema vocabulary.
///
/// Label sets that use one of these spellings are rejected so a label can
/// never shadow the canonical identity fields (`app`, `meter`, `metric`,
/// `version`, `pid`, `unit`).
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
inline constexpr std::array<std::string_view, 6> reserved_metric_label_keys{{
    "app",
    "meter",
    "metric",
    "version",
    "pid",
    "unit",
}};

/// @brief Whether `key` is one of the reserved canonical identity keys.
///
/// @param key Candidate label key.
/// @return `true` when `key` matches an entry of `reserved_metric_label_keys`.
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary"; allocation-free and constexpr-friendly cold path.
[[nodiscard]] bool is_reserved_metric_label_key(std::string_view key) noexcept;

/// @brief Bounded label set embedded in a `MetricIdentity`.
///
/// Canonical form stores keys in strictly increasing lexicographic order,
/// with unique non-empty keys and non-empty values. The layout is fixed-size
/// and trivially copyable: count plus inline key and value arrays with the
/// named capacities and no padding field.
///
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary".
/// @note Spec `metrics/metric-labels`, scenario "Labels round-trip through the
///       conversion set".
struct MetricLabels {
    /// @brief One key/value pair supplied to `build()`.
    struct Entry {
        std::string_view key{};   ///< Label key.
        std::string_view value{}; ///< Label value.
    };

    std::uint8_t count{0};                                         ///< Stored label count.
    char keys[max_metric_labels][metric_label_key_capacity]{};     ///< Canonical key buffers.
    char values[max_metric_labels][metric_label_value_capacity]{}; ///< Value buffers.

    /// @brief Borrow the key of label `index`.
    ///
    /// @param index Label index below `count`.
    /// @return View trimmed at the first NUL; empty when `index >= count`.
    /// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
    ///       vocabulary"; allocation-free.
    [[nodiscard]] std::string_view key(std::size_t index) const noexcept;

    /// @brief Borrow the value of label `index`.
    ///
    /// @param index Label index below `count`.
    /// @return View trimmed at the first NUL; empty when `index >= count`.
    /// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
    ///       vocabulary"; allocation-free.
    [[nodiscard]] std::string_view value(std::size_t index) const noexcept;

    /// @brief Validate the canonical form without modifying the value.
    ///
    /// Enforces bounded counts, non-empty identifier keys within
    /// `max_metric_label_key_length`, non-empty values within
    /// `max_metric_label_value_length`, reserved-key rejection and strictly
    /// increasing unique keys.
    ///
    /// @return `Ok` when canonical, otherwise `core::ErrorCode::InvalidArgument`.
    /// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
    ///       vocabulary".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Build a canonical label set from arbitrary entry order.
    ///
    /// Sorts entries by key, rejects empty/over-long/malformed/reserved keys,
    /// duplicate keys and empty/over-long values, and writes `out` only when
    /// every entry is valid.
    ///
    /// @param entries Candidate label pairs.
    /// @param out Destination, unchanged on failure.
    /// @return `Ok` on success, otherwise `core::ErrorCode::InvalidArgument`.
    /// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
    ///       vocabulary".
    [[nodiscard]] static core::Status build(std::span<const Entry> entries,
                                            MetricLabels& out) noexcept;

    /// @brief Compare two label sets by their logical contents.
    ///
    /// @param other Label set to compare.
    /// @return `true` when count and every key/value pair are identical.
    /// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
    ///       vocabulary".
    [[nodiscard]] bool operator==(const MetricLabels& other) const noexcept;

    /// @brief Render the labels as a cold-path diagnostic string.
    ///
    /// @return Human-readable text listing count and `key=value` pairs.
    /// @note Project mandate 9; diagnostic only, cold path.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<MetricLabels>);
static_assert(sizeof(MetricLabels) == 1U + max_metric_labels * metric_label_key_capacity +
                                          max_metric_labels * metric_label_value_capacity,
              "MetricLabels carries no padding field or hidden magic layout");
static_assert(offsetof(MetricLabels, keys) == 1U);
static_assert(offsetof(MetricLabels, values) == 1U + max_metric_labels * metric_label_key_capacity,
              "value array follows the key array directly");

/// @brief Free diagnostic helper mirroring `MetricLabels::to_string()`.
///
/// @param labels Labels to render.
/// @return The same text as the member function.
/// @note Project mandate 9; cold path.
[[nodiscard]] std::string to_string(const MetricLabels& labels);

/// @brief Serialize labels as a canonical JSON array of key/value objects.
///
/// @param j Output JSON value, replaced with the array.
/// @param labels Label set to serialize.
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary"; JSON only (project mandate 10).
void to_json(nlohmann::json& j, const MetricLabels& labels);

/// @brief Parse labels from JSON without throwing.
///
/// Expects an array of `{"key": <string>, "value": <string>}` objects whose
/// entries pass `MetricLabels::build`; any malformed shape, wrong-typed entry,
/// over-count, over-long string or invalid key/value leaves `out` unchanged.
///
/// @param j Source JSON value.
/// @param out Destination, replaced only on complete success.
/// @note Spec `metrics/metric-labels`, requirement "Bounded metric label
///       vocabulary"; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricLabels& out) noexcept;

} // namespace nexigen::contracts

/// @brief `std::formatter` for `MetricLabels`, rendering its diagnostics.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::contracts::MetricLabels> : std::formatter<std::string_view> {
    /// @brief Format the label set through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param labels Labels to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::contracts::MetricLabels& labels, Ctx& ctx) const {
        const std::string text = labels.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
