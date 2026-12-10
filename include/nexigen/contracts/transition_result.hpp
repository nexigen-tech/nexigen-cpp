// nexigen::contracts — arbitration outcome vocabulary (change add-sm;
// spec sm/state-machine "Transition result vocabulary").
//
// The result of one state-change request. Own enum with the full project
// conversion set (mandates 9-11).
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::contracts {

/// @brief Outcome of a state-change request processed by the arbitration engine.
///
/// The value distinguishes a graph rejection from a priority rejection and from
/// a watchdog expiry, so the audit record and the trigger response can name the
/// reason. Byte-sized and append-only; the canonical spelling is the enumerator
/// name.
///
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
enum class TransitionResult : std::uint8_t {
    Success,            ///< The transition was accepted and applied.
    RejectedByPriority, ///< A higher-priority requester holds the state.
    RejectedByUpdate,   ///< The group is locked by an active UCM update.
    InvalidGraph,       ///< The graph forbids the requested transition.
    Timeout,            ///< The EM did not confirm the switch in time.
    ActionFailed,       ///< An LSM action failed after error recovery.
};

} // namespace nexigen::contracts

namespace nexigen::core {

/// @brief Vocabulary table mapping `TransitionResult` enumerators to names.
///
/// Backs `core::enum_name`/`enum_value`, hence `to_string`, `from_string`, and
/// the JSON adapters. The table is `constexpr` static storage and lookup is a
/// linear scan over four rows, so no allocation occurs.
///
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
template <> struct EnumTraits<nexigen::contracts::TransitionResult> {
    /// @brief One enumerator/name pair of the vocabulary table.
    struct Entry {
        nexigen::contracts::TransitionResult value; ///< Enumerator being named.
        std::string_view name;                      ///< Canonical PascalCase spelling.
    };
    /// @brief Canonical enumerator table, in declaration order.
    static constexpr std::array<Entry, 6> entries{{
        {nexigen::contracts::TransitionResult::Success, "Success"},
        {nexigen::contracts::TransitionResult::RejectedByPriority, "RejectedByPriority"},
        {nexigen::contracts::TransitionResult::RejectedByUpdate, "RejectedByUpdate"},
        {nexigen::contracts::TransitionResult::InvalidGraph, "InvalidGraph"},
        {nexigen::contracts::TransitionResult::Timeout, "Timeout"},
        {nexigen::contracts::TransitionResult::ActionFailed, "ActionFailed"},
    }};
};

} // namespace nexigen::core

namespace nexigen::contracts {

/// @brief Canonical name of a transition result.
///
/// @param value Enumerator to render.
/// @return Static-storage view of the enumerator spelling; an out-of-table
///         value renders the engine fallback. Never allocates or throws.
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
/// @note Diagnostic string only (project mandate 9).
[[nodiscard]] constexpr std::string_view to_string(TransitionResult value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical transition-result name.
///
/// @param name View to parse; matching is exact and case-sensitive.
/// @param out Destination, assigned only on success.
/// @return `true` on an exact canonical spelling; `false` otherwise, leaving
///         `out` UNCHANGED.
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
[[nodiscard]] constexpr bool from_string(std::string_view name, TransitionResult& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer: the value is exactly `to_string(result)`.
///
/// @param j Output JSON value replaced with the name string.
/// @param value Enumerator to serialize.
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
/// @note Cold-path JSON only (project mandate 10).
inline void to_json(nlohmann::json& j, const TransitionResult value) {
    core::mandate::enum_to_json(j, value);
}

/// @brief ADL JSON reader, strictly non-throwing under `JSON_NOEXCEPTION=1`.
///
/// A non-string or unrecognized value leaves the destination unchanged.
///
/// @param j JSON value to read.
/// @param out Destination, unchanged on any failure.
/// @note Spec `sm/state-machine`, requirement "Transition result vocabulary".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
inline void from_json(const nlohmann::json& j, TransitionResult& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::contracts

// Vocabulary table for core::enum_name/enum_value (change refactor-enum-traits-helper).
namespace nexigen::core {} // namespace nexigen::core
