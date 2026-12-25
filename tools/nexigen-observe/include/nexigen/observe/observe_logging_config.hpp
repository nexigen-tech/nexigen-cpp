// nexigen::observe — own file-logging configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::observe {

/// @brief Default own-log segment size (64 MiB).
inline constexpr std::uint64_t kObserveDefaultMaxFileSizeBytes = 64ULL * 1024ULL * 1024ULL;
/// @brief Default retained own-log file count.
inline constexpr std::uint32_t kObserveDefaultMaxFiles = 8U;
/// @brief Default retained own-log total bytes (512 MiB).
inline constexpr std::uint64_t kObserveDefaultMaxTotalBytes = 512ULL * 1024ULL * 1024ULL;

/// @brief Configuration of the observer's own JSON-lines log and console ring.
struct ObserveLoggingConfig {
    std::string directory{"./logs/observe"};    ///< Log directory (sole write exception).
    std::string file_name{"observe.jsonl"};     ///< Active log file basename.
    core::LogLevel level{core::LogLevel::Info}; ///< Minimum severity written.
    std::uint64_t max_file_size_bytes{kObserveDefaultMaxFileSizeBytes}; ///< Segment size.
    std::uint32_t max_files{kObserveDefaultMaxFiles}; ///< Retained files (0 = unlimited).
    std::uint64_t max_total_bytes{
        kObserveDefaultMaxTotalBytes}; ///< Retained bytes (0 = unlimited).

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
    /// @brief Validate path-independent bounds and names.
    [[nodiscard]] core::Status validate() const noexcept;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveLoggingConfig& config) {
    return config.to_string();
}

/// @brief Serialize own-logging configuration.
void to_json(nlohmann::json& j, const ObserveLoggingConfig& config);
/// @brief Parse own-logging configuration without throwing (strict shape).
[[nodiscard]] bool from_json_strict(const nlohmann::json& j, ObserveLoggingConfig& out) noexcept;
/// @brief Non-throwing JSON reader; leaves `out` unchanged on invalid input.
inline void from_json(const nlohmann::json& j, ObserveLoggingConfig& out) noexcept {
    ObserveLoggingConfig staged = out;
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveLoggingConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveLoggingConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
