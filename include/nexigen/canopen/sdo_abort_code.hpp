// nexigen::canopen — canonical names for CiA 301 SDO abort codes.
#pragma once

#include <cstdint>
#include <string_view>

namespace nexigen::canopen {

/// @brief Canonical name of an SDO abort code.
/// @param code 32-bit abort code.
/// @return Static-storage name, or the unknown-abort fallback.
[[nodiscard]] std::string_view sdo_abort_code_name(std::uint32_t code) noexcept;

} // namespace nexigen::canopen
