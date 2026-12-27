// nexigen::canopen — one decoded SDO event.
#pragma once

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/canopen/sdo_event_kind.hpp>
#include <nexigen/wire/can/can_message.hpp>

namespace nexigen::canopen {

/// @brief One structured SDO event produced by the assembler.
struct SdoEvent {
    SdoEventKind kind{SdoEventKind::None}; ///< Event classification.
    bool response{false};                  ///< Frame came from the server direction.
    bool segmented{false};                 ///< Event is part of a segmented transfer.
    bool last{false};                      ///< Last segment of a segmented transfer.
    std::uint16_t index{0};                ///< Object index.
    std::uint8_t subindex{0};              ///< Object subindex.
    std::uint32_t abort_code{0};           ///< Abort code for `Abort`.
    std::uint32_t value{0};                ///< Expedited value.
    std::uint8_t value_bytes{0};           ///< Valid bytes in `value`.
    std::size_t size{0};                   ///< Completed payload size.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line event summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("SdoEvent(kind={}, index=0x{:04x}, sub={}, response={}, size={})",
                           nexigen::canopen::to_string(kind), index, subindex, response, size);
    }
};

/// @brief Free helper mirroring `SdoEvent::to_string`.
[[nodiscard]] inline std::string to_string(const SdoEvent& event) {
    return event.to_string();
}

/// @brief Classify one SDO frame without maintaining transfer state.
///
/// Stateless companion to `SdoAssembler::feed` for presentation of a recorded
/// frame: it derives the event kind, direction, index, subindex, abort code,
/// expedited value, or segmented size directly from the frame bytes.
///
/// @param message Frame to inspect.
/// @param response Whether the frame came from `0x580 + node`.
/// @return Event, or `std::nullopt` when the frame is not SDO.
[[nodiscard]] std::optional<SdoEvent>
decode_sdo_frame(const nexigen::wire::can::CanMessage& message, bool response) noexcept;

/// @brief Serialize one SDO event.
void to_json(nlohmann::json& j, const SdoEvent& event);
/// @brief Parse one SDO event without throwing.
void from_json(const nlohmann::json& j, SdoEvent& event) noexcept;

} // namespace nexigen::canopen

// nexigen::canopen — canonical names for CiA 301 SDO abort codes.

namespace nexigen::canopen {

/// @brief Canonical name of an SDO abort code.
/// @param code 32-bit abort code.
/// @return Static-storage name, or the unknown-abort fallback.
[[nodiscard]] std::string_view sdo_abort_code_name(std::uint32_t code) noexcept;

} // namespace nexigen::canopen
