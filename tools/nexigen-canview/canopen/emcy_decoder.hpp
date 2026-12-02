// nexigen-canview — EMCY presentation over the shared core.
#pragma once

#include <cstdint>

#include <nexigen/hw/can/can_message.hpp>

#include "co_decoded.hpp"

namespace nexigen::canview {

/// @brief Decode an EMCY frame (`0x080 + node`, node > 0).
/// @param message Frame.
/// @param out Decoded output.
/// @return `true` when the frame is an EMCY frame.
bool decode_emcy(const nexigen::hw::can::CanMessage& message, CoDecoded& out) noexcept;

} // namespace nexigen::canview
