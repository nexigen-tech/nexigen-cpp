// nexigen::observe — one host/hardware warning.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/observe/host_warning_kind.hpp>

namespace nexigen::observe {

/// @brief Hardware warning entry emitted by the L1 collector.
struct HostWarning {
    HostWarningKind kind{HostWarningKind::IrqRate}; ///< Warning classification.
    std::string subject{};                          ///< IRQ, sensor, or device name.
    std::string detail{};                           ///< Bounded explanation.
    std::int32_t cpu{-1};                           ///< CPU id or -1 when not CPU-specific.
    double value{0.0};                              ///< Observed rate/value.
    double threshold{0.0};                          ///< Threshold exceeded.
    std::uint64_t mono_ns{0};                       ///< Observation timestamp.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const HostWarning& warning) {
    return warning.to_string();
}

/// @brief Serialize a host warning.
void to_json(nlohmann::json& j, const HostWarning& warning);
/// @brief Parse a host warning without throwing.
void from_json(const nlohmann::json& j, HostWarning& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::HostWarning> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::HostWarning& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
