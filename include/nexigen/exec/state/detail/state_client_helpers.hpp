// nexigen::exec — pure StateClient helpers (change raise-aggregate-coverage,
// task 3.2).
//
// Extracted from `state_client.cpp` so the comparison and command-selection
// branches can be unit-tested without a COM node or a live manager.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/state/state_dependent_startup_config.hpp>

namespace nexigen::exec::detail {

/// @brief Structural comparison of two startup configurations.
/// @param left First configuration, or `nullptr` when the state is unbound.
/// @param right Second configuration, or `nullptr`.
/// @return `true` when both are absent, or every launch field matches.
[[nodiscard]] inline bool startup_configs_equal(const StateDependentStartupConfig* left,
                                                const StateDependentStartupConfig* right) noexcept {
    if (left == right) {
        return true;
    }
    if (left == nullptr || right == nullptr) {
        return false;
    }
    return left->args == right->args && left->env == right->env &&
           left->startup_timeout_ms == right->startup_timeout_ms &&
           left->termination_timeout_ms == right->termination_timeout_ms &&
           left->restart_attempts == right->restart_attempts &&
           left->restart_delay_s == right->restart_delay_s;
}

/// @brief Command vector for one app in one state.
/// @param registry Function-group registry.
/// @param app Application name.
/// @param state Target state.
/// @return The configured command, or `{app}` when the registry has none.
[[nodiscard]] inline std::vector<std::string>
start_command(const FunctionGroupRegistry& registry, std::string_view app, std::string_view state) {
    std::vector<std::string> command = registry.command_vector(app, state);
    if (command.empty()) {
        command.emplace_back(app);
    }
    return command;
}

} // namespace nexigen::exec::detail
