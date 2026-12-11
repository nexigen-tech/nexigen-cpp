// nexigen::exec — reserved RootFG Function Group manifest validation
// (change machinefg-as-em-function-group; spec exec/root-function-group).
//
// The state vocabulary itself is shared with `sm` and lives in
// `nexigen/contracts/root_function_group.hpp`; this header keeps the `exec`
// names as aliases and declares the validation that needs the parsed Function
// Group configuration.
#pragma once

#include <nexigen/contracts/root_function_group.hpp>
#include <nexigen/core/error_code.hpp>

namespace nexigen::exec {

struct FunctionGroupConfig;

using contracts::is_root_function_group;
using contracts::k_root_function_group_name;
using contracts::k_root_state_off;
using contracts::k_root_state_restart;
using contracts::k_root_state_run;
using contracts::k_root_state_shutdown;
using contracts::k_root_state_startup;
using contracts::k_root_state_verify;
using contracts::root_function_group_initial_state;
using contracts::root_function_group_states;

/// @brief Validate a declared `RootFG` group.
///
/// Requires exactly the six canonical states and an `initial_state` of empty,
/// `Off`, or `Startup`.
///
/// @param group Parsed Function Group configuration named `RootFG`.
/// @return Success, or `InvalidArgument` when the vocabulary or initial state
///         violates the reserved contract.
[[nodiscard]] core::Status validate_root_function_group(const FunctionGroupConfig& group) noexcept;

} // namespace nexigen::exec
