// nexigen::contracts — length of the NUL-terminated recovery name buffers.
//
// Both the PHM recovery request and the SM recovery notification carry one
// 32-byte name; the shared constant keeps the two layouts tied together.
#pragma once

#include <cstddef>

namespace nexigen::contracts {

/// @brief Capacity of a recovery name/Function Group buffer, including the NUL.
inline constexpr std::size_t k_recovery_name_length = 32;

} // namespace nexigen::contracts
