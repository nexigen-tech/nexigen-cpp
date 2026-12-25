// nexigen::observe — per-role thread placement configuration.
#pragma once

#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::observe {

/// @brief Thread placement specs for the observer's four roles.
struct ObserveThreadsConfig {
    runtime::ThreadSpec main{};        ///< Main thread (applied before workers).
    runtime::ThreadSpec collector{};   ///< Live collector worker.
    runtime::ThreadSpec http{};        ///< HTTP/SSE epoll worker.
    runtime::ThreadSpec file_logger{}; ///< FileLogger writer worker.

    /// @brief Validate every role spec.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Whether any role requests RT scheduling (FIFO/RR).
    [[nodiscard]] bool requests_rt() const noexcept;
    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveThreadsConfig& config) {
    return config.to_string();
}

/// @brief Serialize thread placement configuration.
void to_json(nlohmann::json& j, const ObserveThreadsConfig& config);
/// @brief Parse thread placement configuration without throwing (strict shape).
[[nodiscard]] bool from_json_strict(const nlohmann::json& j, ObserveThreadsConfig& out) noexcept;
/// @brief Non-throwing JSON reader; leaves `out` unchanged on invalid input.
inline void from_json(const nlohmann::json& j, ObserveThreadsConfig& out) noexcept {
    ObserveThreadsConfig staged = out;
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveThreadsConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveThreadsConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
