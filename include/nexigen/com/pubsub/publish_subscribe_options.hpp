// nexigen::com — optional publish-subscribe service settings.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::com {

/// @brief Optional service-level settings for a publish-subscribe endpoint.
///
/// A zero value means "leave the transport default" for every numeric field.
/// The publisher and subscriber must use compatible settings because iceoryx2
/// verifies service-level options when an existing service is opened.
///
/// @note Spec `com/publish-subscribe`, requirement "Publish-subscribe service
///       options"; the defaults preserve the pre-change behaviour.
struct PublishSubscribeOptions {
    std::uint64_t max_subscribers{0};            ///< Maximum connected subscribers; 0 = default.
    std::uint64_t max_publishers{0};             ///< Maximum connected publishers; 0 = default.
    std::uint64_t max_nodes{0};                  ///< Maximum nodes; 0 = transport default.
    std::uint64_t subscriber_max_buffer_size{0}; ///< Service subscriber depth; 0 = default.
    std::uint64_t subscriber_buffer_size{0};     ///< Per-subscriber depth; 0 = service default.
    std::uint64_t history_size{0};               ///< Samples kept for late subscribers.
    std::uint64_t subscriber_history_request{
        0};                           ///< History requested by a subscriber; 0 = service default.
    bool enable_safe_overflow{false}; ///< Overwrite oldest samples when full.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable option summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `PublishSubscribeOptions::to_string`.
/// @param options Options to render.
/// @return Human-readable summary.
[[nodiscard]] std::string to_string(const PublishSubscribeOptions& options);

/// @brief Serialize publish-subscribe options to JSON.
/// @param j Destination JSON object.
/// @param options Options to serialize.
void to_json(nlohmann::json& j, const PublishSubscribeOptions& options);

/// @brief Parse publish-subscribe options from JSON, strictly non-throwing.
/// @param j Source JSON object; malformed values leave `options` unchanged.
/// @param options Destination options.
void from_json(const nlohmann::json& j, PublishSubscribeOptions& options) noexcept;

} // namespace nexigen::com

/// @brief Formats publish-subscribe options as their diagnostic string.
template <>
struct std::formatter<nexigen::com::PublishSubscribeOptions> : std::formatter<std::string_view> {
    /// @brief Write the option diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param options Options to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::PublishSubscribeOptions& options, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(options.to_string(), ctx);
    }
};

// nexigen::com — bounded variable-size payload endpoint settings (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").

namespace nexigen::com {

/// @brief Settings shared by a variable-size publisher and subscriber.
///
/// The publisher declares the largest sample it may loan; the subscriber must
/// declare the same bound and the same `type_name` so the transport can match
/// the two endpoints exactly. The type name is the producer-announced identity
/// a schema descriptor also uses (spec `com/publish-subscribe`, "Payload type
/// name identity").
struct VariablePayloadOptions {
    /// @brief Largest sample the publisher may loan, in bytes.
    std::uint64_t max_payload_bytes{0};
    /// @brief Runtime payload type name shared by both endpoints.
    std::string_view type_name{"nexigen.com.VariablePayload"};

    /// @brief Render the cold-path diagnostic string.
    /// @return `VariablePayloadOptions(max_payload_bytes=..., type_name=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VariablePayloadOptions(max_payload_bytes={}, type_name={})",
                           max_payload_bytes, type_name);
    }
};

/// @brief Free helper mirroring `VariablePayloadOptions::to_string`.
/// @param options Options to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
[[nodiscard]] inline std::string to_string(const VariablePayloadOptions& options) {
    return options.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable payload option set as its diagnostic string.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <>
struct std::formatter<nexigen::com::VariablePayloadOptions> : std::formatter<std::string_view> {
    /// @brief Write the option diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param options Options to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::VariablePayloadOptions& options, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(options.to_string(), ctx);
    }
};
