// nexigen::com — bounded variable-size payload endpoint settings (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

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
