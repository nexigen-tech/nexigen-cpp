// nexigen::canopen — result of one monitor frame.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/canopen/co_service.hpp>
#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/heartbeat_event.hpp>
#include <nexigen/canopen/nmt_command_event.hpp>
#include <nexigen/canopen/sdo_event.hpp>

namespace nexigen::canopen {

/// @brief Structured result of feeding one frame to the monitor.
struct MonitorFrameResult {
    /// @brief Route slot used when no binding matched.
    static constexpr std::uint16_t no_route{0xFFFFU};

    /// @brief Compact description of one applied SDO write.
    struct CompletedWrite {
        std::uint16_t index{0};    ///< Object index.
        std::uint8_t subindex{0};  ///< Object subindex.
        std::uint16_t size{0};     ///< Written byte count.

        /// @brief Cold-path diagnostic rendering.
        /// @return One-line write summary.
        [[nodiscard]] std::string to_string() const {
            return std::format("CompletedWrite(index=0x{:04x}, sub={}, size={})", index,
                               subindex, size);
        }
    };

    CoService service{CoService::Unknown}; ///< Resolved service.
    bool routed{false};                    ///< Whether a binding matched.
    std::uint16_t slot{no_route};          ///< Owner binding slot.
    std::uint8_t node_id{0};               ///< Resolved node id.
    std::uint8_t pdo{0};                   ///< PDO number for TPDO/RPDO.
    std::uint8_t epoch{0};                 ///< Configuration epoch after the frame.
    bool config_changed{false};            ///< Whether the frame changed the configuration.
    std::optional<CompletedWrite> completed_write{}; ///< Applied SDO write summary.
    std::optional<NmtCommandEvent> nmt{};  ///< NMT command, when the frame is one.
    std::optional<HeartbeatEvent> heartbeat{}; ///< Heartbeat, when the frame is one.
    std::optional<EmcyEvent> emcy{};       ///< EMCY, when the frame is one.
    std::optional<SdoEvent> sdo{};         ///< SDO event, when the frame is one.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line result summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("MonitorFrameResult(service={}, routed={}, slot={}, node={}, epoch={}, "
                           "config_changed={})",
                           core::enum_name(service), routed, slot, node_id, epoch,
                           config_changed);
    }
};

/// @brief Free helper mirroring `MonitorFrameResult::to_string`.
[[nodiscard]] inline std::string to_string(const MonitorFrameResult& result) {
    return result.to_string();
}

} // namespace nexigen::canopen
