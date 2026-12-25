// nexigen::tools::bridge — test allocation-trap controls.
#pragma once

#include <cstddef>

namespace nexigen::tools::bridge::test_support {

/// @brief Enable allocation counting for this thread's process.
void arm_allocation_trap() noexcept;

/// @brief Disable allocation counting and return the observed count.
[[nodiscard]] std::size_t disarm_allocation_trap() noexcept;

/// @brief Read the current count without changing the trap state.
[[nodiscard]] std::size_t allocation_count() noexcept;

} // namespace nexigen::tools::bridge::test_support
