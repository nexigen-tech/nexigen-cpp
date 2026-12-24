// nexigen::recorder — bounded live tail configuration (change
// platform-status-snapshots; spec recorder/session-tail).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::recorder {

/// @brief Default maximum complete records emitted by one poll.
inline constexpr std::uint32_t kSessionTailDefaultMaxRecords = 256U;
/// @brief Default maximum bytes read by one poll (1 MiB).
inline constexpr std::uint32_t kSessionTailDefaultMaxBytes = 1048576U;
/// @brief Pinned size of `SessionTailConfig`.
inline constexpr std::size_t kSessionTailConfigSize = 16U;

/// @brief Configuration of one live session tail reader.
///
/// @note Spec `recorder/session-tail`, requirement "Session tail types and
///       bounds".
struct alignas(8) SessionTailConfig {
    std::uint32_t max_records_per_poll{kSessionTailDefaultMaxRecords}; ///< Record budget.
    std::uint32_t max_bytes_per_poll{kSessionTailDefaultMaxBytes};     ///< Byte budget.
    bool decode_payloads{true};  ///< Decode payloads through embedded schemas.
    bool follow_rotations{true}; ///< Discover rotated/added segments.
    std::uint8_t reserved[6]{};  ///< Reserved; zero.

    /// @brief Validate the polling bounds before any file is opened.
    /// @return Success, or `InvalidArgument` for zero or unrepresentable bounds.
    /// @note Spec `recorder/session-tail`, scenario "Invalid tail configuration
    ///       is rejected".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming every configuration field.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SessionTailConfig>,
              "SessionTailConfig must be trivially copyable");
static_assert(sizeof(SessionTailConfig) == kSessionTailConfigSize,
              "SessionTailConfig size is pinned");
static_assert(alignof(SessionTailConfig) == 8U, "SessionTailConfig must be 8-byte aligned");
static_assert(offsetof(SessionTailConfig, max_records_per_poll) == 0U);
static_assert(offsetof(SessionTailConfig, max_bytes_per_poll) == 4U);
static_assert(offsetof(SessionTailConfig, decode_payloads) == 8U);
static_assert(offsetof(SessionTailConfig, follow_rotations) == 9U);
static_assert(offsetof(SessionTailConfig, reserved) == 10U);

/// @brief Free helper mirroring `SessionTailConfig::to_string`.
/// @param config Configuration to render.
/// @return Same text as `config.to_string()`.
[[nodiscard]] inline std::string to_string(const SessionTailConfig& config) {
    return config.to_string();
}

/// @brief Serialize a tail configuration to diagnostic JSON.
/// @param j Destination JSON value.
/// @param config Configuration to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SessionTailConfig& config);

/// @brief Parse a tail configuration from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `config` unchanged.
/// @param config Destination configuration.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SessionTailConfig& config) noexcept;

} // namespace nexigen::recorder

/// @brief `std::formatter` for `SessionTailConfig` (mandate 11).
template <>
struct std::formatter<nexigen::recorder::SessionTailConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::recorder::SessionTailConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
