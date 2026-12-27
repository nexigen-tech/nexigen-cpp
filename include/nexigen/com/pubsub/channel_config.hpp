// nexigen::com — event channel configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/error.hpp>

// nexigen::com — optional event-service settings.

namespace nexigen::com {

/// @brief Optional service-level settings for an event notifier or listener.
///
/// A zero value means "leave the transport default" for every numeric field.
/// Notifiers and listeners must agree on the service-level settings.
///
/// @note Spec `com/publish-subscribe`, requirement "Event service options".
struct EventOptions {
    std::uint64_t max_listeners{0}; ///< Maximum listeners; 0 = transport default.
    std::uint64_t max_notifiers{0}; ///< Maximum notifiers; 0 = transport default.
    std::uint64_t max_nodes{0};     ///< Maximum nodes; 0 = transport default.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable option summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `EventOptions::to_string`.
/// @param options Options to render.
/// @return Human-readable summary.
[[nodiscard]] std::string to_string(const EventOptions& options);

/// @brief Serialize event options to JSON.
/// @param j Destination JSON object.
/// @param options Options to serialize.
void to_json(nlohmann::json& j, const EventOptions& options);

/// @brief Parse event options from JSON, strictly non-throwing.
/// @param j Source JSON object; malformed values leave `options` unchanged.
/// @param options Destination options.
void from_json(const nlohmann::json& j, EventOptions& options) noexcept;

} // namespace nexigen::com

/// @brief Formats event options as their diagnostic string.
template <> struct std::formatter<nexigen::com::EventOptions> : std::formatter<std::string_view> {
    /// @brief Write the option diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param options Options to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::com::EventOptions& options, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(options.to_string(), ctx);
    }
};

namespace nexigen::com {

enum class TimestampDomain : std::uint16_t;
struct PublishSubscribeOptions;

/// @brief Bounded configuration shared by an event producer and consumer.
///
/// `max_consumers` is the hard v1 limit of 16. `queue_size` and `history_size`
/// map to the publish-subscribe service settings; `default_timestamp_domain`
/// applies to `publish_now()` events.
///
/// @note Spec `com/event-system`, requirement "Channel configuration and
///       limits".
struct ChannelConfig {
    static constexpr std::uint64_t max_supported_consumers = 16U; ///< v1 consumer hard cap.

    std::uint64_t max_consumers{16}; ///< Maximum consumers, 1..16.
    std::uint64_t max_publishers{1}; ///< Maximum publishers, 1..16.
    std::uint64_t queue_size{512};   ///< Per-consumer queue depth.
    std::uint64_t history_size{16};  ///< Late-join history depth.
    TimestampDomain default_timestamp_domain{
        static_cast<TimestampDomain>(1U)}; ///< `publish_now` domain (MonotonicRaw).

    /// @brief Validate the consumer, queue, and history bounds.
    /// @return Empty status, or `InvalidArgument` for an invalid value.
    [[nodiscard]] Status validate() const noexcept;

    /// @brief Build the publish-subscribe service options for this channel.
    /// @return Options with safe overflow, history, and consumer limits.
    [[nodiscard]] PublishSubscribeOptions publish_subscribe_options() const noexcept;

    /// @brief Build the event-service options for this channel.
    /// @return Options with listener and notifier limits.
    [[nodiscard]] EventOptions event_options() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable configuration summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `ChannelConfig::to_string`.
/// @param config Configuration to render.
/// @return Human-readable summary.
[[nodiscard]] std::string to_string(const ChannelConfig& config);

/// @brief Serialize a channel configuration to JSON.
/// @param j Destination JSON object.
/// @param config Configuration to serialize.
void to_json(nlohmann::json& j, const ChannelConfig& config);

/// @brief Parse a channel configuration from JSON, strictly non-throwing.
/// @param j Source JSON object.
/// @param config Destination configuration.
void from_json(const nlohmann::json& j, ChannelConfig& config) noexcept;

} // namespace nexigen::com

/// @brief Formats a channel configuration as its diagnostic string.
template <> struct std::formatter<nexigen::com::ChannelConfig> : std::formatter<std::string_view> {
    /// @brief Write the configuration diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param config Configuration to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::com::ChannelConfig& config, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(config.to_string(), ctx);
    }
};
