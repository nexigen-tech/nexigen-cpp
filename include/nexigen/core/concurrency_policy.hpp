// nexigen::core — instrument concurrency policy vocabulary.
//
// The enum lives in core because both metrics and logging need the policy
// without making logging depend on the metrics headers. `nexigen::metrics`
// re-exports it, so `metrics::ConcurrencyPolicy` remains the public spelling
// for existing callers and templates.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::core {

/// @brief How an instrument is written: by one thread, or sharded across threads.
///
/// The policy is a compile-time template argument: `SingleThreaded` selects
/// plain (non-atomic) storage and requires the caller to be the only writer,
/// while `MultiThreaded` selects atomic or sharded storage. Byte-sized and
/// append-only for wire compatibility.
///
/// @note Spec `metrics/policy-enums`, requirement "Policy enum catalogue".
/// @note Spec `metrics/counter-gauge`, requirement "Counter multi-threaded
///       sharding".
enum class ConcurrencyPolicy : std::uint8_t {
    SingleThreaded, ///< Plain storage; the caller is the only writer.
    MultiThreaded,  ///< Atomic/sharded storage for concurrent writers.
};

/// @brief Vocabulary table mapping `ConcurrencyPolicy` enumerators to names.
template <> struct EnumTraits<ConcurrencyPolicy> {
    /// @brief One enumerator/name pair of the vocabulary table.
    struct Entry {
        ConcurrencyPolicy value; ///< Enumerator being named.
        std::string_view name;   ///< Canonical PascalCase spelling.
    };
    /// @brief Canonical enumerator table, in declaration order.
    static constexpr std::array<Entry, 2> entries{{
        {ConcurrencyPolicy::SingleThreaded, "SingleThreaded"},
        {ConcurrencyPolicy::MultiThreaded, "MultiThreaded"},
    }};
};

/// @brief Render the canonical PascalCase name of a concurrency policy.
///
/// @param policy Enumerator to render.
/// @return Static-storage view of the canonical spelling; an out-of-table value
///         renders `"Unknown"`. Never allocates or throws.
/// @note Spec `metrics/policy-enums`, requirement "Constexpr policy names".
[[nodiscard]] constexpr std::string_view to_string(ConcurrencyPolicy policy) noexcept {
    return enum_name(policy);
}

/// @brief Parse a canonical concurrency-policy spelling.
///
/// @param name View to parse; matching is exact and case-sensitive.
/// @param out Destination, assigned only on success.
/// @return `true` when `name` is a canonical spelling, `false` otherwise.
/// @note Spec `metrics/policy-enums`, requirement "Constexpr policy names".
[[nodiscard]] constexpr bool from_string(std::string_view name, ConcurrencyPolicy& out) noexcept {
    return enum_value(name, out);
}

/// @brief Parse a concurrency policy from a JSON string without throwing.
///
/// @param j JSON value to read; a non-string or unrecognized value is ignored.
/// @param out Destination, left at its prior value on any failure.
/// @note Spec `metrics/policy-enums`, requirement "Non-throwing policy JSON
///       serialization"; cold path only. Defined in
///       `src/core/vocabulary_json.cpp`.
void from_json(const nlohmann::json& j, ConcurrencyPolicy& out) noexcept;

/// @brief Write a concurrency policy as its canonical JSON string.
///
/// @param j Output JSON value, replaced with the name string.
/// @param policy Enumerator to serialize.
/// @note Spec `metrics/policy-enums`, requirement "Non-throwing policy JSON
///       serialization"; cold path only. Defined in
///       `src/core/vocabulary_json.cpp`.
void to_json(nlohmann::json& j, const ConcurrencyPolicy policy);

} // namespace nexigen::core
