// nexigen::canopen::decode — EMCY presentation over the shared core.
#pragma once

#include <cstdint>

#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/co_decoded.hpp>

namespace nexigen::canopen::decode {

/// @brief Decode an EMCY frame (`0x080 + node`, node > 0).
/// @param message Frame.
/// @param out Decoded output.
/// @return `true` when the frame is an EMCY frame.
bool decode_emcy(const nexigen::wire::can::CanMessage& message, CoDecoded& out) noexcept;

} // namespace nexigen::canopen::decode
