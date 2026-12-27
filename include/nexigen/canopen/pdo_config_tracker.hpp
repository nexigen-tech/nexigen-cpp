// nexigen::canopen — per-node PDO configuration tracker.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/pdo_config.hpp>

// nexigen::canopen — outcome of one PDO configuration write.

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

namespace nexigen::canopen {

/// @brief Tracks one node's PDO configuration as OD writes arrive.
///
/// The tracker interprets the CiA 301 PDO mapping and communication objects,
/// keeps a monotonic epoch, and reports COB-ID changes to the caller. It owns
/// no router, transport, thread, or telemetry dependency.
class PdoConfigTracker {
public:
    /// @brief Initialise from a dictionary and node id.
    /// @param dictionary Bound dictionary.
    /// @param node_id Node id (1..127).
    void init(const EdsDictionary& dictionary, std::uint8_t node_id) noexcept;
    /// @brief Drop the configuration.
    void reset() noexcept;

    /// @brief Whether the tracker was initialised.
    /// @return `true` after `init()`.
    [[nodiscard]] bool initialized() const noexcept { return initialized_; }
    /// @brief Dictionary content hash.
    /// @return Hash of the dictionary used to initialise the tracker.
    [[nodiscard]] std::uint64_t dictionary_hash() const noexcept { return dictionary_hash_; }
    /// @brief Current epoch.
    /// @return Configuration epoch.
    [[nodiscard]] std::uint8_t current_epoch() const noexcept { return config_.epoch; }
    /// @brief Current configuration.
    /// @return Configuration reference.
    [[nodiscard]] const PdoConfig& current() const noexcept { return config_; }

    /// @brief Apply one object-dictionary write.
    /// @param index Object index.
    /// @param subindex Object subindex.
    /// @param data Little-endian payload.
    /// @param size Payload bytes.
    /// @return Outcome; `changed` is `false` when the write is ignored.
    [[nodiscard]] PdoConfigWrite apply_write(std::uint16_t index, std::uint8_t subindex,
                                             const std::uint8_t* data, std::size_t size) noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line tracker summary.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Default COB-ID for one PDO.
    [[nodiscard]] static std::uint32_t default_cob(bool transmit, std::uint8_t pdo,
                                                   std::uint8_t node_id) noexcept;
    /// @brief Write one mapping entry into a configuration.
    static void set_mapping(PdoConfig& config, bool transmit, std::uint8_t pdo,
                            std::uint8_t subindex, std::uint32_t value) noexcept;
    /// @brief Build the initial configuration from the dictionary.
    void build_defaults() noexcept;
    /// @brief Apply a mapping-object write.
    [[nodiscard]] PdoConfigWrite apply_mapping_write(std::uint16_t index, std::uint8_t subindex,
                                                     std::uint32_t value) noexcept;
    /// @brief Apply a communication-object write.
    [[nodiscard]] PdoConfigWrite apply_cob_write(std::uint16_t index, std::uint8_t subindex,
                                                 std::uint32_t value) noexcept;
    /// @brief Parse a COB-ID value.
    [[nodiscard]] static bool parse_cob_id(std::uint32_t value, std::uint32_t& resolved,
                                           bool& disabled) noexcept;

    PdoConfig config_{};                       ///< Current configuration.
    const EdsDictionary* dictionary_{nullptr}; ///< Borrowed dictionary.
    std::uint8_t node_id_{0};                  ///< Node id.
    std::uint64_t dictionary_hash_{0};         ///< Dictionary hash.
    bool initialized_{false};                  ///< Whether a configuration exists.
};

} // namespace nexigen::canopen
