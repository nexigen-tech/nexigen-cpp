// nexigen::app — supervision channel-name resolution (change
// add-supervised-application-runtime; capability app/supervision).
//
// Cold-path convention overrides: a non-empty `SupervisionSettings` field wins,
// an empty field falls back to the identity-derived name, and a non-empty
// snapshot `function_group` enables supervision over the `NEXIGEN_FUNCTION_GROUP`
// fallback (the snapshot group wins when both are supplied).
#pragma once

#include <chrono>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/app/supervision_settings.hpp>

namespace nexigen::app {

/// @brief Resolved supervision service names of one application.
///
/// Produced once inside `Application::create`; `enabled` is false when
/// neither the loaded snapshot nor the environment signalled supervision, in
/// which case every name stays empty. The claim block is enabled only when
/// both its channel and event are non-empty.
///
/// @note Spec `app/supervision`, requirement "Supervision is enabled by
///       snapshot function group or environment" and "Supervision channel
///       names are derived by convention".
/// @note Mandate 9 (`to_string`), mandate 11 (`std::formatter`); cold path only.
struct SupervisionChannels {
    bool enabled{false}; ///< Whether snapshot group or environment enabled supervision.
    std::string checkpoint_service{};               ///< PHM checkpoint channel.
    std::string health_service{};                   ///< PHM health channel.
    std::string readiness_service{};                ///< EM readiness channel.
    std::string function_group{};                   ///< Function Group used for state and trigger.
    std::string group_state_service{};              ///< SM group-state field service.
    std::string trigger_service{};                  ///< SM trigger request service.
    std::string claim_channel{};                    ///< PHM identity-claim channel.
    std::string claim_event{};                      ///< PHM identity-claim wake event.
    std::chrono::milliseconds claim_interval{1000}; ///< Re-claim period.
    bool claim_enabled{false};                      ///< Whether both claim names are non-empty.

    /// @brief Render the resolved names as a diagnostic string.
    ///
    /// @return Text naming every resolved service and the enabled flags.
    /// @note Project mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring `SupervisionChannels::to_string()`.
///
/// @param channels Resolved names to render.
/// @return The same text the member returns.
/// @note Project mandate 9; cold path only.
[[nodiscard]] inline std::string to_string(const SupervisionChannels& channels) {
    return channels.to_string();
}

/// @brief Resolve the supervision service names for one application.
///
/// Supervision is enabled when either the loaded snapshot `function_group` or
/// the environment Function Group is non-empty; the snapshot value takes
/// precedence and is also used for the state and trigger channels.
///
/// @param settings Explicit overrides from `supervision.json`; a non-empty
///        `function_group` enables supervision and wins over the environment.
/// @param app_id Canonical application identifier.
/// @param app_name Application name used for the EM readiness channel.
/// @param environment_function_group Non-empty `NEXIGEN_FUNCTION_GROUP` value
///        used as a fallback when the snapshot Function Group is empty.
/// @return The resolved names; `enabled` is false (and every name empty) only
///         when both Function Group sources are empty.
/// @note Spec `app/supervision`, requirements "Supervision is enabled by
///       snapshot function group or environment", "Supervision channel names
///       are derived by convention", and "Explicit settings override the
///       convention".
/// @note Cold path only: allocates the resolved strings once in `create`.
[[nodiscard]] SupervisionChannels
resolve_supervision_channels(const SupervisionSettings& settings, std::string_view app_id,
                             std::string_view app_name,
                             std::string_view environment_function_group);

} // namespace nexigen::app

/// @brief `std::formatter` for the resolved supervision channels.
///
/// @note Project mandate 11; cold path only.
template <>
struct std::formatter<nexigen::app::SupervisionChannels> : std::formatter<std::string_view> {
    /// @brief Write the resolved names into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param channels Resolved names to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx>
    auto format(const nexigen::app::SupervisionChannels& channels, Ctx& ctx) const {
        const std::string text = channels.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
