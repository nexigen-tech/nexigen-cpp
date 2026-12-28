// nexigen::core — JSON-free enum vocabulary engine (change
// slim-result-header; split from enum_traits.hpp).
//
// The engine carries the per-enum name/value table lookup and the compile-time
// name rendering. It deliberately has no JSON dependency: a hot-path or
// vocabulary header can include this file (and error_code.hpp) without parsing
// nlohmann/json. The ADL JSON glue lives in enum_traits.hpp, which includes
// this header and adds `enum_to_json`, `enum_from_json`, `read_enum` and
// `read_optional_enum`.
//
// A type opts out of the engine by simply keeping its hand-written bodies —
// existing per-type definitions outrank any template (non-template beats
// template), the documented escape hatch of the mandate machinery.
#pragma once

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace nexigen::core {

/// @brief Forward declaration of the instrument concurrency policy enum.
///
/// Lightweight declaration-only headers (for example
/// `app/telemetry_identity.hpp`) name metric instrument templates whose policy
/// parameter uses this enum without pulling the full policy vocabulary headers.
enum class ConcurrencyPolicy : std::uint8_t;

/// @brief Vocabulary table for enum `E`: specialize with `Entry` + `entries`.
///
/// A specialization lives in the enum's own header, beside the enumerators, and
/// provides a nested `Entry` type plus a `static constexpr` `entries` range; an
/// optional `fallback` member overrides the `"Unknown"` rendering. The primary
/// template intentionally fails to compile: an enum reaching the engine without
/// a specialization is a programming error.
///
/// @tparam E Enum type described by the specialization.
/// @note Spec `core/serialization`, requirement "Universal enum string and JSON
///       vocabulary"; cold path only.
template <class E> struct EnumTraits {
    static_assert(sizeof(E) == 0,
                  "nexigen::core::EnumTraits<E> requires a specialization with Entry + entries");
};

/// @brief Canonical name of `value`, read from the `EnumTraits<E>` table.
///
/// @tparam E Enum type constrained by `std::is_enum_v<E>`.
/// @param value Enumerator to render.
/// @return Static-storage view of the matching row; an out-of-table value
///         renders the specialization's optional `fallback`, else `"Unknown"`.
/// @note Spec `core/serialization`, requirement "Universal enum string and JSON
///       vocabulary". `constexpr`, allocation-free and cold path only.
template <class E>
    requires std::is_enum_v<E>
[[nodiscard]] constexpr std::string_view enum_name(E value) noexcept {
    using Traits = EnumTraits<E>;
    for (const typename Traits::Entry& row : Traits::entries) {
        if (row.value == value) {
            return row.name;
        }
    }
    if constexpr (requires { Traits::fallback; }) {
        return Traits::fallback;
    } else {
        return "Unknown";
    }
}

/// @brief Parse `name` into `out` on an exact, case-sensitive table match.
///
/// @tparam E Enum type constrained by `std::is_enum_v<E>`.
/// @param name Candidate vocabulary spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` when a row matched exactly and `out` was assigned; `false`
///         otherwise.
/// @note Spec `core/serialization`, requirement "Universal enum string and JSON
///       vocabulary". Misses leave the destination unchanged, matching the
///       legacy `from_string` semantics.
template <class E>
    requires std::is_enum_v<E>
[[nodiscard]] constexpr bool enum_value(std::string_view name, E& out) noexcept {
    using Traits = EnumTraits<E>;
    for (const typename Traits::Entry& row : Traits::entries) {
        if (row.name == name) {
            out = row.value;
            return true;
        }
    }
    return false;
}

} // namespace nexigen::core
