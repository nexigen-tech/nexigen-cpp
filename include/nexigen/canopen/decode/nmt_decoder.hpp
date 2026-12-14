// nexigen::canopen::decode — NMT command and heartbeat presentation.
#pragma once

#include <cstdint>

#include <nexigen/canopen/heartbeat_event.hpp>
#include <nexigen/canopen/nmt_command_event.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>

namespace nexigen::canopen::decode {

/// @brief Render one NMT command event without touching any registry.
/// @param event Decoded command.
/// @param out Decoded output.
void render_nmt_event(const canopen::NmtCommandEvent& event, CoDecoded& out);

/// @brief Render one heartbeat event without touching any registry.
/// @param event Decoded heartbeat.
/// @param out Decoded output.
void render_heartbeat_event(const canopen::HeartbeatEvent& event, CoDecoded& out);

/// @brief Decode an NMT command (`0x000`) and update the registry.
/// @param message Frame.
/// @param registry Binding registry to update.
/// @param out Decoded output.
/// @return `true` when the frame is an NMT command.
bool decode_nmt(const nexigen::wire::can::CanMessage& message, CanOpenRegistry& registry,
                CoDecoded& out) noexcept;

/// @brief Decode a heartbeat/boot-up (`0x700 + node`).
/// @param message Frame.
/// @param registry Binding registry to update.
/// @param out Decoded output.
/// @param now_ns Host monotonic time.
/// @return `true` when the frame is a heartbeat/boot-up.
bool decode_heartbeat(const nexigen::wire::can::CanMessage& message, CanOpenRegistry& registry,
                      CoDecoded& out, std::uint64_t now_ns) noexcept;

} // namespace nexigen::canopen::decode
