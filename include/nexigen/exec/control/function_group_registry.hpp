// nexigen::exec — EM Function Group registry (change add-em-orchestration;
// spec exec/app-suite "Function Group configuration"; design D3).
//
// The EM's own view of Function Groups (the execution mapping): which
// applications are bound to which group, and the group's current state. The
// SM owns arbitration; the EM owns execution, so both derive their groups
// from their own manifests.
#pragma once

#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec {

/// @brief The EM's Function Group registry: groups -> bound applications +
///        state.
///
/// Built from `SuiteManifest::function_groups` and each application's
/// `function_groups` list. Owns only the binding table and current group-state
/// indices; it borrows the manifest and must not outlive it. Mutated by the
/// `StateClient` on its control thread and read by status/diagnostics, so it
/// is single-threaded by design. Cold path only.
///
/// @note Spec `exec/app-suite`, requirement "Function Group configuration".
/// @note Spec `exec/app-suite`, requirement "Function Group diagnostics".
/// @warning The manifest passed to the constructor must outlive the registry.
class FunctionGroupRegistry {
public:
    /// @brief Build the registry from the suite manifest.
    ///
    /// Copies group names, their state vocabularies, and the per-application
    /// bindings in manifest order. The initial state of each group is the
    /// first declared state.
    ///
    /// @param manifest Parsed manifest; borrowed, not copied.
    /// @note Spec `exec/app-suite`, requirement "Function Group configuration".
    explicit FunctionGroupRegistry(const SuiteManifest& manifest);

    /// @brief Whether one group is the reserved `RootFG`.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @return `true` when the group name is `RootFG`.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] bool is_machine_group(std::size_t index) const noexcept;

    /// @brief Number of configured groups.
    ///
    /// @return The size of the group table.
    [[nodiscard]] std::size_t group_count() const noexcept;

    /// @brief The name of one group.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @return The group name.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] std::string_view group_name(std::size_t index) const noexcept;

    /// @brief The current state of one group.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @return The current state name, or an empty view when the group declares
    ///         no states.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] std::string_view group_state(std::size_t index) const noexcept;

    /// @brief Whether one group declares a state.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @param state State name.
    /// @return `true` when the state is in the group's vocabulary.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] bool has_state(std::size_t index, std::string_view state) const noexcept;

    /// @brief Mark a group's current state as `Undefined`.
    ///
    /// The group stays in `Undefined` until a subsequent successful transition
    /// selects a declared state.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @note Spec `exec/function-group-state`, requirement "Failed transition
    ///       leaves the group Undefined".
    /// @warning Passing an out-of-range index is undefined behavior.
    void set_undefined(std::size_t index) noexcept;

    /// @brief Reset a group to its first declared state.
    ///
    /// Also clears a sticky `Undefined`. Used before a whole-suite restart so
    /// re-entering the configured initial state starts its processes again.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @warning Passing an out-of-range index is undefined behavior.
    void reset_state(std::size_t index) noexcept;

    /// @brief The applications bound to one group.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @return The bound names in manifest order.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] const std::vector<std::string>& bound_apps(std::size_t index) const noexcept;

    /// @brief The applications whose configuration selects one state.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @param state State name.
    /// @return The applications configured for that state, or an empty vector.
    /// @warning Passing an out-of-range index is undefined behavior.
    [[nodiscard]] const std::vector<std::string>&
    apps_in_state(std::size_t index, std::string_view state) const noexcept;

    /// @brief The startup configuration of one application for one state.
    ///
    /// @param app_name Application name.
    /// @param state State name.
    /// @return The configuration, or `nullptr` when absent.
    [[nodiscard]] const StateDependentStartupConfig*
    config_of(std::string_view app_name, std::string_view state) const noexcept;

    /// @brief Full argv of one application in one state.
    ///
    /// @param app_name Application name.
    /// @param state State name.
    /// @return Executable first, then the configured arguments; empty for an
    ///         unknown application.
    [[nodiscard]] std::vector<std::string> command_vector(std::string_view app_name,
                                                          std::string_view state) const;

    /// @brief Whether an application reports readiness.
    ///
    /// @param app_name Application name.
    /// @return The manifest reporting flag; `true` for an unknown application.
    [[nodiscard]] bool reporting_of(std::string_view app_name) const noexcept;

    /// @brief The launch command of one bound application.
    ///
    /// @param app_name Application name to look up.
    /// @return The manifest command, or an empty view meaning the application
    ///         name itself is the command; empty also for an unknown name.
    [[nodiscard]] std::string_view command_of(std::string_view app_name) const noexcept;

    /// @brief The manifest instance id of one application.
    ///
    /// @param app_name Application name to look up.
    /// @return The instance id, or an empty view for an unknown name.
    [[nodiscard]] std::string_view instance_of(std::string_view app_name) const noexcept;

    /// @brief Whether a requester may switch one Function Group.
    ///
    /// An empty manifest port-mapping list accepts every requester (legacy
    /// behavior); otherwise the exact `(requester, group)` pair must be listed.
    ///
    /// @param requester_id Requester identity from the command.
    /// @param group_name Target Function Group name.
    /// @return `true` when authorized.
    [[nodiscard]] bool is_authorized(std::string_view requester_id,
                                     std::string_view group_name) const noexcept;

    /// @brief The manifest time-base daemon process name.
    ///
    /// @return Process name whose readiness is gated by the published time
    ///         base, or an empty view when no gate is configured.
    /// @note Spec `exec/state-client`, requirement "Control-host dependencies
    ///       honour the time-base gate".
    [[nodiscard]] std::string_view time_base_process() const noexcept {
        return manifest_->time_base_process;
    }

    /// @brief The published time-base shared-memory segment name.
    ///
    /// @return Segment name checked for `Ready`, or an empty view when none is
    ///         configured.
    /// @note Spec `exec/state-client`, requirement "Control-host dependencies
    ///       honour the time-base gate".
    [[nodiscard]] std::string_view time_base_segment() const noexcept {
        return manifest_->time_base_segment;
    }

    /// @brief Configured recorder process from the suite manifest.
    [[nodiscard]] std::string_view recorder_process() const noexcept {
        return manifest_->recorder.process;
    }

    /// @brief Configured metrics-bridge process from the suite manifest.
    ///
    /// @return RootFG bridge process name, or an empty view when the optional
    ///         `metrics_bridge` section is absent.
    /// @note Spec `exec/app-suite`, requirement "Metrics bridge manifest
    ///       section and generated config".
    [[nodiscard]] std::string_view metrics_bridge_process() const noexcept {
        return manifest_->metrics_bridge.has_value()
                   ? std::string_view(manifest_->metrics_bridge->process)
                   : std::string_view{};
    }

    /// @brief The declared termination behavior of one application.
    ///
    /// @param app_name Application name to look up.
    /// @return The manifest `type`; `Daemon` (the manifest default) for an
    ///         unknown name.
    [[nodiscard]] ProcessType type_of(std::string_view app_name) const noexcept;

    /// @brief Index of the group with `name`.
    ///
    /// @param name Group name to find.
    /// @return The group index, or `std::string::npos` when unknown.
    [[nodiscard]] std::size_t find_group(std::string_view name) const noexcept;

    /// @brief Update one group's current state.
    ///
    /// Driven by the `StateClient` after it executes a switch. The registry is
    /// the EM's execution-side state; the SM owns the authoritative
    /// arbitration.
    ///
    /// @param index Group index; must be below `group_count()`.
    /// @param state New state name; an unknown name leaves the state unchanged.
    /// @note Spec `exec/state-client`, requirement "Function Group execution".
    /// @warning Passing an out-of-range index is undefined behavior.
    void set_state(std::size_t index, std::string_view state) noexcept;

    /// @brief Whether a target state means "stop the group's processes".
    ///
    /// `Off`, `Stopped`, `Shutdown`, and `Update` are Off-like; any other
    /// target starts the bound applications.
    ///
    /// @param target Target state from a `SetState` command.
    /// @return `true` when the target is Off-like.
    /// @note Spec `exec/state-client`, requirement "Function Group execution".
    /// @note Spec `exec/update-state`, requirement "Update is an off-like EM state".
    [[nodiscard]] static bool is_off_target(std::string_view target) noexcept;

    /// @brief Cold-path diagnostic (mandate 9): groups and their states.
    ///
    /// @return Text naming every group and its current state.
    /// @note Spec `exec/app-suite`, requirement "Function Group diagnostics".
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Per-group runtime record: bound applications and current state.
    struct GroupRuntime {
        std::vector<std::string> app_names{}; ///< Applications bound to the group (union).
        std::vector<std::vector<std::string>> apps_by_state{}; ///< State -> applications.
        std::size_t state_index{0}; ///< Index into the group's state list.
        bool undefined{false};      ///< Current state is Undefined.
    };

    const SuiteManifest* manifest_{nullptr}; ///< Borrowed source manifest.
    std::vector<GroupRuntime> groups_{};     ///< Group table in manifest order.
};

/// @brief Free helper (mandate 9): mirrors the member.
///
/// @param registry Registry to render.
/// @return The same text as `registry.to_string()`.
[[nodiscard]] inline std::string to_string(const FunctionGroupRegistry& registry) {
    return registry.to_string();
}

} // namespace nexigen::exec

/// @brief The registry formats as its diagnostic string (mandate 11).
template <>
struct std::formatter<nexigen::exec::FunctionGroupRegistry> : std::formatter<std::string_view> {
    /// @brief Format the registry through its `to_string()` member.
    ///
    /// @tparam Ctx `std::formatter` context type.
    /// @param registry Registry to format.
    /// @param ctx Format context receiving the text.
    /// @return The context's output iterator.
    template <class Ctx>
    auto format(const nexigen::exec::FunctionGroupRegistry& registry, Ctx& ctx) const {
        const std::string text = registry.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
