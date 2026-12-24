// nexigen::contracts — explicit application lifecycle phase vocabulary (change
// platform-status-snapshots; spec app/application-phase).
//
// The phase reported by an application to the Execution Manager is distinct
// from the EM-owned process lifecycle and from PHM supervision. It is a plain
// byte enum with the project conversion set so it can travel inside fixed-size
// status PODs without allocation.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::contracts {

/// @brief Explicit application lifecycle phase.
///
/// `Created` and `Initializing` are published before telemetry workers start;
/// `Initialized` and `Running` follow explicit runtime transitions; shutdown
/// reports `Terminating` then `Terminated`; a failure reports `Failed` with a
/// bounded reason. The EM remains the authority for process lifecycle, exit
/// classification, attempts, and restart policy.
///
/// @note Spec `app/application-phase`, requirement "Application phase
///       vocabulary".
enum class ApplicationPhase : std::uint8_t {
    Created,      ///< Application object constructed.
    Initializing, ///< Runtime bootstrap in progress.
    Initialized,  ///< Initialization completed.
    Running,      ///< Ready to run; normal steady state.
    Terminating,  ///< Shutdown started.
    Terminated,   ///< Shutdown completed.
    Failed,       ///< Initialization or runtime failed.
};

} // namespace nexigen::contracts

namespace nexigen::core {

/// @brief Canonical `ApplicationPhase` vocabulary table.
/// @note Mandate 9; spec `app/application-phase`, requirement "Application
///       phase vocabulary".
template <> struct EnumTraits<nexigen::contracts::ApplicationPhase> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::contracts::ApplicationPhase value; ///< Enumerator.
        std::string_view name;                      ///< Canonical spelling.
    };
    /// @brief Canonical table in declaration order.
    static constexpr std::array<Entry, 7> entries{{
        {nexigen::contracts::ApplicationPhase::Created, "Created"},
        {nexigen::contracts::ApplicationPhase::Initializing, "Initializing"},
        {nexigen::contracts::ApplicationPhase::Initialized, "Initialized"},
        {nexigen::contracts::ApplicationPhase::Running, "Running"},
        {nexigen::contracts::ApplicationPhase::Terminating, "Terminating"},
        {nexigen::contracts::ApplicationPhase::Terminated, "Terminated"},
        {nexigen::contracts::ApplicationPhase::Failed, "Failed"},
    }};
};

} // namespace nexigen::core

namespace nexigen::contracts {

/// @brief Canonical name of an application phase.
/// @param phase Phase to render.
/// @return Static canonical spelling, or `"Unknown"` for an out-of-table value.
/// @note Mandate 9; `constexpr` and allocation-free.
[[nodiscard]] constexpr std::string_view to_string(ApplicationPhase phase) noexcept {
    return core::enum_name(phase);
}

/// @brief Parse a canonical application-phase name.
/// @param name Candidate spelling.
/// @param out Receives the value on exact match; left unchanged on failure.
/// @return `true` when a row matched.
/// @note Mandate 9; `constexpr`.
[[nodiscard]] constexpr bool from_string(std::string_view name, ApplicationPhase& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Serialize an application phase as its canonical name.
/// @param j Destination JSON value.
/// @param phase Phase to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, ApplicationPhase phase);

/// @brief Parse an application phase from JSON without throwing.
/// @param j Source JSON value; a wrong-typed or unknown value leaves `phase`
///        unchanged.
/// @param phase Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, ApplicationPhase& phase) noexcept;

} // namespace nexigen::contracts

/// @brief `std::formatter` specialization for `ApplicationPhase` (mandate 11).
template <>
struct std::formatter<nexigen::contracts::ApplicationPhase> : std::formatter<std::string_view> {
    /// @brief Format the phase as its canonical name.
    /// @tparam Ctx Format context type.
    /// @param phase Phase to render.
    /// @param ctx Format context.
    /// @return Context output iterator.
    template <class Ctx>
    auto format(const nexigen::contracts::ApplicationPhase phase, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::contracts::to_string(phase), ctx);
    }
};
