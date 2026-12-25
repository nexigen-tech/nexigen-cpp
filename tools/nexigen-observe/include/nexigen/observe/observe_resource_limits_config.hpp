// nexigen::observe — lowering-only resource limits and cgroup audit.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/observe_cgroup_audit_config.hpp>

namespace nexigen::observe {

/// @brief Resource limits and read-only inherited cgroup audit settings.
struct ObserveResourceLimitsConfig {
    std::uint64_t memory_limit_bytes{0}; ///< RLIMIT_AS target (0 = inherited).
    std::uint32_t max_open_files{0};     ///< RLIMIT_NOFILE target (0 = inherited).
    bool allow_rt_priority{false};       ///< Explicit opt-in for FIFO/RR roles.
    ObserveCgroupAuditConfig cgroup{};   ///< Read-only inherited cgroup audit.

    /// @brief Validate field bounds.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveResourceLimitsConfig& config) {
    return config.to_string();
}

/// @brief Serialize resource limits configuration.
void to_json(nlohmann::json& j, const ObserveResourceLimitsConfig& config);
/// @brief Parse resource limits configuration without throwing (strict shape).
[[nodiscard]] bool from_json_strict(const nlohmann::json& j,
                                    ObserveResourceLimitsConfig& out) noexcept;
/// @brief Non-throwing JSON reader; leaves `out` unchanged on invalid input.
inline void from_json(const nlohmann::json& j, ObserveResourceLimitsConfig& out) noexcept {
    ObserveResourceLimitsConfig staged = out;
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveResourceLimitsConfig>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveResourceLimitsConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
