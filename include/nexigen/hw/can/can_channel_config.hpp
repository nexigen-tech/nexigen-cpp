#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <span>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::hw::can {

/// @brief Configuration of one CAN channel.
struct CanChannelConfig {
    std::string name{};           ///< Unique logical channel name.
    std::uint16_t channel_id{0};  ///< Numeric binding in `wire::can::CanMessage`.
    std::string driver_channel{}; ///< Opaque driver channel key.
    std::uint32_t bit_rate{0};    ///< Nominal bit rate.
    bool fd_enabled{false};       ///< Whether CAN FD frames are accepted.
    std::size_t rx_ring{4096};    ///< Receive ring capacity.
    std::size_t tx_queue{1024};   ///< Transmit queue capacity.
    bool drop_oldest{false};      ///< Receive ring overflow policy.
    std::uint64_t heartbeat_interval_ns{1'000'000'000ULL}; ///< Bus-idle heartbeat interval.
    std::uint64_t status_interval_ns{1'000'000'000ULL};    ///< Periodic status interval.

    /// @brief Validate names, ids and bounded capacities.
    /// @return OK, or `InvalidArgument` with the first invalid field.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the configuration for cold-path diagnostics.
    /// @return Human-readable summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `CanChannelConfig::to_string`.
/// @param config Configuration to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const CanChannelConfig& config) {
    return config.to_string();
}

/// @brief Serialize a channel configuration.
/// @param j Destination.
/// @param config Configuration to serialize.
void to_json(nlohmann::json& j, const CanChannelConfig& config);

/// @brief Parse a channel configuration without throwing.
/// @param j Source.
/// @param config Destination.
void from_json(const nlohmann::json& j, CanChannelConfig& config) noexcept;

} // namespace nexigen::hw::can

/// @brief `std::formatter` for `CanChannelConfig`.
template <>
struct std::formatter<nexigen::hw::can::CanChannelConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through `to_string`.
    /// @tparam Ctx Format context.
    /// @param config Configuration to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::hw::can::CanChannelConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

namespace nexigen::hw::can {

/// @brief Validate a CAN channel name.
/// @param name Candidate name.
/// @return OK when the name is 1..32 characters from `[a-z0-9_-]`.
[[nodiscard]] core::Status validate_channel_name(std::string_view name) noexcept;

/// @brief Whether a channel name satisfies the service-name rules.
/// @param name Candidate name.
/// @return `true` when `validate_channel_name` returns OK.
[[nodiscard]] bool is_valid_channel_name(std::string_view name) noexcept;

} // namespace nexigen::hw::can

namespace nexigen::hw::can {

/// @brief Validate a process-wide channel list.
/// @param channels Configurations in declaration order.
/// @return OK, or `InvalidArgument` for an invalid, duplicate or seventeenth channel.
[[nodiscard]] core::Status validate_channels(std::span<const CanChannelConfig> channels) noexcept;

} // namespace nexigen::hw::can

namespace nexigen::hw::can {

/// @brief Build `nexigen/hw/can/<channel>/rx`.
/// @param channel Validated channel name.
/// @return Service name, or `InvalidArgument`.
[[nodiscard]] core::Result<std::string> rx_service(std::string_view channel) noexcept;

/// @brief Build `nexigen/hw/can/<channel>/tx`.
/// @param channel Validated channel name.
/// @return Service name, or `InvalidArgument`.
[[nodiscard]] core::Result<std::string> tx_service(std::string_view channel) noexcept;

/// @brief Build `nexigen/hw/can/<channel>/status`.
/// @param channel Validated channel name.
/// @return Service name, or `InvalidArgument`.
[[nodiscard]] core::Result<std::string> status_service(std::string_view channel) noexcept;

/// @brief Build `nexigen/hw/can/<channel>/vbus/rx`.
/// @param channel Validated channel name.
/// @return Service name, or `InvalidArgument`.
[[nodiscard]] core::Result<std::string> vbus_rx_service(std::string_view channel) noexcept;

/// @brief Build `nexigen/hw/can/<channel>/vbus/tx`.
/// @param channel Validated channel name.
/// @return Service name, or `InvalidArgument`.
[[nodiscard]] core::Result<std::string> vbus_tx_service(std::string_view channel) noexcept;

} // namespace nexigen::hw::can
