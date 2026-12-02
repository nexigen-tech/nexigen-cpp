// nexigen::canopen — canonical names for CiA 301 emergency error codes.
#pragma once

#include <cstdint>
#include <string_view>

namespace nexigen::canopen {

/// @brief Canonical name of a common emergency error code.
/// @param code 16-bit EMCY code.
/// @return Static-storage name, or an empty view for unknown codes.
[[nodiscard]] std::string_view emcy_code_name(std::uint16_t code) noexcept;

} // namespace nexigen::canopen
