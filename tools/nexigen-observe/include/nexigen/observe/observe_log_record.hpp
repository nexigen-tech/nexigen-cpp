// nexigen::observe — one record of the own-log console ring.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/log_level.hpp>

namespace nexigen::observe {

/// @brief Bounded own-log record exposed by `/api/v1/observe/logs` and SSE.
struct ObserveLogRecord {
    std::uint64_t seq{0};                       ///< Per-shard monotonic sequence.
    std::uint8_t shard{0};                      ///< Producer role shard (main/collector/http).
    std::uint16_t slot{0};                      ///< Slot index within the shard.
    std::uint64_t mono_ns{0};                   ///< `CLOCK_MONOTONIC_RAW` timestamp.
    std::int64_t utc_ns{INT64_MIN};             ///< UTC timestamp or INT64_MIN when unresolved.
    core::LogLevel level{core::LogLevel::Info}; ///< Record severity.
    std::uint32_t file_line{0};                 ///< Source line or 0 when unknown.
    std::string message{};                      ///< UTF-8 message (bounded).

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
    /// @brief Whether `utc_ns` is a resolved UTC timestamp.
    [[nodiscard]] bool utc_resolved() const noexcept { return utc_ns != INT64_MIN; }
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveLogRecord& record) {
    return record.to_string();
}

/// @brief Serialize an own-log record (nullable `utc_ns`).
void to_json(nlohmann::json& j, const ObserveLogRecord& record);
/// @brief Parse an own-log record without throwing; wrong-typed input leaves it unchanged.
[[nodiscard]] bool from_json_strict(const nlohmann::json& j, ObserveLogRecord& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveLogRecord> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveLogRecord& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
