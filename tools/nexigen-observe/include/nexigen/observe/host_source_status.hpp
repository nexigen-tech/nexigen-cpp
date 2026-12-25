// nexigen::observe — availability/error classification of one host source.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Read-only source status (available or degraded with error class).
struct HostSourceStatus {
    std::string id{};      ///< Source identifier (cpu, interrupts, ...).
    std::string path{};    ///< Read path or logical path.
    bool available{false}; ///< Whether the source was readable and parsed.
    std::string error_class{
        "missing"};       ///< `none`, `missing`, `permission`, `malformed`, `transient`.
    std::string detail{}; ///< Bounded diagnostic detail.
    std::uint64_t last_update_mono_ns{0}; ///< Last successful read timestamp.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const HostSourceStatus& status) {
    return status.to_string();
}

/// @brief Serialize a host source status.
void to_json(nlohmann::json& j, const HostSourceStatus& status);
/// @brief Parse a host source status without throwing.
void from_json(const nlohmann::json& j, HostSourceStatus& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::HostSourceStatus> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::HostSourceStatus& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
