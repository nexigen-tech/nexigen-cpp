// nexigen::canopen — outcome of one PDO configuration write.
#pragma once

#include <cstdint>
#include <format>
#include <string>

namespace nexigen::canopen {

/// @brief Outcome of applying one object-dictionary write.
struct PdoConfigWrite {
    bool changed{false};      ///< Whether the configuration changed.
    bool cob_changed{false};  ///< Whether a PDO COB-ID changed.
    bool transmit{false};     ///< TPDO when true, RPDO when false.
    std::uint8_t pdo{0};      ///< PDO number (1..4) for a COB-ID change.
    std::uint32_t old_cob{0}; ///< Previous COB-ID, zero when none.
    std::uint32_t new_cob{0}; ///< New COB-ID, zero when disabled.
    bool disabled{false};     ///< PDO was disabled by bit 31.
    std::uint8_t epoch{0};    ///< Configuration epoch after the write.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line outcome summary.
    [[nodiscard]] std::string to_string() const {
        return std::format(
            "PdoConfigWrite(changed={}, cob_changed={}, transmit={}, pdo={}, old=0x{:03x}, "
            "new=0x{:03x}, disabled={}, epoch={})",
            changed, cob_changed, transmit, pdo, old_cob, new_cob, disabled, epoch);
    }
};

/// @brief Free helper mirroring `PdoConfigWrite::to_string`.
[[nodiscard]] inline std::string to_string(const PdoConfigWrite& write) {
    return write.to_string();
}

} // namespace nexigen::canopen
