// nexigen::canopen — per-channel COB-ID routing.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <format>
#include <nlohmann/json_fwd.hpp>
#include <nexigen/canopen/co_service.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>

// nexigen::canopen — neutral input for COB-ID routing.

namespace nexigen::canopen {

/// @brief One node binding consumed by `CobIdRouter`.
///
/// The `slot` is opaque to the router; consumers use it to map routes back to
/// their own registry entries.
struct CobIdBinding {
    std::uint16_t slot{0};             ///< Opaque owner slot.
    std::uint16_t channel_id{0};       ///< Channel identity.
    std::uint8_t node_id{0};           ///< CANopen node id (1..127).
    const EdsDictionary* dictionary{}; ///< Optional dictionary for custom COB-IDs.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line binding summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("CobIdBinding(slot={}, channel={}, node={}, dictionary={})", slot,
                           channel_id, node_id, dictionary != nullptr);
    }
};

/// @brief Free helper mirroring `CobIdBinding::to_string`.
[[nodiscard]] inline std::string to_string(const CobIdBinding& binding) {
    return binding.to_string();
}

} // namespace nexigen::canopen

// nexigen::canopen — one COB-ID conflict.

namespace nexigen::canopen {

/// @brief One COB-ID conflict between two bindings.
struct CobIdConflict {
    std::uint16_t channel_id{0};           ///< Channel identity.
    std::uint16_t can_id{0};               ///< Contested 11-bit identifier.
    std::uint16_t kept_slot{0};            ///< Binding that owns the route.
    std::uint16_t rejected_slot{0};        ///< Binding whose route was rejected.
    CoService service{CoService::Unknown}; ///< Contested service.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line conflict summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("CobIdConflict(channel={}, can_id=0x{:03x}, kept={}, rejected={})",
                           channel_id, can_id, kept_slot, rejected_slot);
    }
};

/// @brief Free helper mirroring `CobIdConflict::to_string`.
[[nodiscard]] inline std::string to_string(const CobIdConflict& conflict) {
    return conflict.to_string();
}

/// @brief Serialize one COB-ID conflict.
void to_json(nlohmann::json& j, const CobIdConflict& conflict);
/// @brief Parse one COB-ID conflict without throwing.
void from_json(const nlohmann::json& j, CobIdConflict& conflict) noexcept;

} // namespace nexigen::canopen

// nexigen::canopen — one resolved COB-ID route.

namespace nexigen::canopen {

/// @brief Route resolved from one 11-bit COB-ID.
struct CobIdRoute {
    static constexpr std::uint16_t broadcast{0xFFFFU}; ///< Broadcast route slot.

    std::uint16_t slot{broadcast};         ///< Opaque owner slot, or `broadcast`.
    std::uint8_t node_id{0};               ///< Bound node id.
    CoService service{CoService::Unknown}; ///< Decoded service.
    std::uint8_t pdo{0};                   ///< PDO number for TPDO/RPDO.
    bool custom{false};                    ///< Route came from an EDS COB-ID override.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line route summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("CobIdRoute(slot={}, node={}, service={}, pdo={}, custom={})", slot,
                           node_id, nexigen::canopen::to_string(service), pdo, custom);
    }
};

/// @brief Free helper mirroring `CobIdRoute::to_string`.
[[nodiscard]] inline std::string to_string(const CobIdRoute& route) {
    return route.to_string();
}

/// @brief Serialize one COB-ID route.
void to_json(nlohmann::json& j, const CobIdRoute& route);
/// @brief Parse one COB-ID route without throwing.
void from_json(const nlohmann::json& j, CobIdRoute& route) noexcept;

} // namespace nexigen::canopen

namespace nexigen::canopen {

/// @brief Per-channel 2 048-entry COB-ID route table.
class CobIdRouter {
public:
    /// @brief Addressable channels.
    static constexpr std::size_t channels{32U};
    /// @brief Addressable 11-bit identifiers.
    static constexpr std::size_t max_cob_ids{2048U};

    /// @brief Rebuild every route from a neutral binding list.
    /// @param bindings Current node bindings.
    void rebuild(std::span<const CobIdBinding> bindings);

    /// @brief Resolve one frame identifier.
    /// @param channel_id Channel identity.
    /// @param can_id CAN identifier.
    /// @param extended Whether the frame uses a 29-bit identifier.
    /// @return Route, or `std::nullopt` for unbound/extended/unknown IDs.
    [[nodiscard]] std::optional<CobIdRoute> lookup(std::uint16_t channel_id, std::uint32_t can_id,
                                                   bool extended) const noexcept;

    /// @brief Conflicts discovered by the last rebuild.
    /// @return Borrowed vector.
    [[nodiscard]] const std::vector<CobIdConflict>& conflicts() const noexcept {
        return conflicts_;
    }

    /// @brief Install or replace one dynamic route.
    /// @param channel_id Channel identity.
    /// @param can_id 11-bit COB-ID.
    /// @param route Route to install.
    void set_route(std::uint16_t channel_id, std::uint16_t can_id, const CobIdRoute& route);

    /// @brief Remove one dynamic route.
    /// @param channel_id Channel identity.
    /// @param can_id 11-bit COB-ID.
    void erase_route(std::uint16_t channel_id, std::uint16_t can_id) noexcept;

    /// @brief Drop every route.
    void clear() noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Text with route and conflict counts.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief One route slot.
    struct Slot {
        CobIdRoute route{}; ///< Route.
        bool used{false};   ///< Whether the identifier is routed.
    };

    /// @brief Add one route, keeping the first on conflict.
    void add_route(std::uint16_t channel_id, std::uint16_t can_id, const CobIdRoute& route);
    /// @brief Add node defaults not overridden by a custom COB-ID.
    void add_defaults(std::uint16_t channel_id, const CobIdBinding& binding,
                      const std::array<std::array<bool, 5>, 2>& custom_pdo);
    /// @brief Add EDS custom COB-ID overrides.
    /// @param custom_pdo Receives the overridden PDO slots.
    void add_custom(std::uint16_t channel_id, const CobIdBinding& binding,
                    std::array<std::array<bool, 5>, 2>& custom_pdo);

    std::array<std::array<Slot, max_cob_ids>, channels> routes_{}; ///< Route storage.
    std::vector<CobIdConflict> conflicts_{};                       ///< Last conflicts.
};

} // namespace nexigen::canopen
