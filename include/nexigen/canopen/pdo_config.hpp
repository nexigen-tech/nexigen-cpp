// nexigen::canopen — one node's active PDO configuration.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/canopen/eds_pdo_mapping.hpp>

namespace nexigen::canopen {

/// @brief Active PDO mappings and COB-IDs of one node at one epoch.
struct PdoConfig {
    /// @brief PDOs addressable per direction.
    static constexpr std::size_t pdos_per_direction{4U};

    std::uint8_t epoch{0}; ///< 8-bit configuration epoch; wraps after 255 writes.
    bool valid{false};     ///< Whether the configuration was initialised.
    std::array<EdsPdoMapping, pdos_per_direction> tpdo{};     ///< TPDO1..4 mappings.
    std::array<EdsPdoMapping, pdos_per_direction> rpdo{};     ///< RPDO1..4 mappings.
    std::array<std::uint32_t, pdos_per_direction> tpdo_cob{}; ///< TPDO COB-IDs; zero = disabled.
    std::array<std::uint32_t, pdos_per_direction> rpdo_cob{}; ///< RPDO COB-IDs; zero = disabled.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line configuration summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("PdoConfig(epoch={}, valid={}, tpdo1=0x{:03x}, rpdo1=0x{:03x})", epoch,
                           valid, tpdo_cob[0], rpdo_cob[0]);
    }
};

/// @brief Free helper mirroring `PdoConfig::to_string`.
[[nodiscard]] inline std::string to_string(const PdoConfig& config) {
    return config.to_string();
}

/// @brief Serialize one PDO configuration.
void to_json(nlohmann::json& j, const PdoConfig& config);
/// @brief Parse one PDO configuration without throwing.
void from_json(const nlohmann::json& j, PdoConfig& config) noexcept;

} // namespace nexigen::canopen
