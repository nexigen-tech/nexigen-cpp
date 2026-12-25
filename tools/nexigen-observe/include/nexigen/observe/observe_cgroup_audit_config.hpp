// nexigen::observe — read-only inherited cgroup v2 audit configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::observe {

/// @brief Expected inherited cgroup v2 attributes (audit only, never written).
struct ObserveCgroupAuditConfig {
    std::string expected_path{};       ///< Expected cgroup v2 path suffix.
    std::uint64_t cpu_quota_us{0};     ///< Expected `cpu.max` quota (0 = unchecked/unbounded).
    std::uint64_t cpu_period_us{0};    ///< Expected `cpu.max` period (0 = unchecked).
    std::uint64_t memory_max_bytes{0}; ///< Expected `memory.max` (0 = unchecked/unlimited).
    std::uint64_t pids_max{0};         ///< Expected `pids.max` (0 = unchecked/unlimited).

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
    /// @brief Validate field bounds.
    [[nodiscard]] core::Status validate() const noexcept;
};

/// @brief Free diagnostic helper mirroring the member.
[[nodiscard]] inline std::string to_string(const ObserveCgroupAuditConfig& config) {
    return config.to_string();
}

/// @brief Serialize cgroup audit configuration.
void to_json(nlohmann::json& j, const ObserveCgroupAuditConfig& config);
/// @brief Parse cgroup audit configuration without throwing (strict shape).
[[nodiscard]] bool from_json_strict(const nlohmann::json& j,
                                    ObserveCgroupAuditConfig& out) noexcept;
/// @brief Non-throwing JSON reader; leaves `out` unchanged on invalid input.
inline void from_json(const nlohmann::json& j, ObserveCgroupAuditConfig& out) noexcept {
    ObserveCgroupAuditConfig staged = out;
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveCgroupAuditConfig>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveCgroupAuditConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
