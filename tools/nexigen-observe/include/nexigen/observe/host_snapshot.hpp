// nexigen::observe — L1 host/hardware snapshot value.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/observe/host_source_status.hpp>
#include <nexigen/observe/host_warning.hpp>

namespace nexigen::observe {

/// @brief Host/hardware snapshot with per-source availability and warnings.
struct HostSnapshot {
    std::uint64_t generated_mono_ns{0};                   ///< Snapshot generation timestamp.
    std::vector<HostSourceStatus> sources{};              ///< Availability per collector source.
    std::vector<HostWarning> warnings{};                  ///< Threshold/imbalance/overlap warnings.
    nlohmann::json cpu = nlohmann::json::object();        ///< CPU topology/cache/freq/idle/vulns.
    nlohmann::json interrupts = nlohmann::json::object(); ///< IRQ/softirq/affinity/PCIe.
    nlohmann::json sensors = nlohmann::json::object();    ///< Thermal/hwmon/RAPL/power/EDAC/AER.
    nlohmann::json inventory =
        nlohmann::json::object(); ///< DMI/PCI/USB/block/NIC/NVMe/IOMMU/IIO/PTP.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
    /// @brief Find a source status by id (nullptr when absent).
    [[nodiscard]] const HostSourceStatus* find_source(std::string_view id) const noexcept;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const HostSnapshot& snapshot) {
    return snapshot.to_string();
}

/// @brief Serialize a host snapshot.
void to_json(nlohmann::json& j, const HostSnapshot& snapshot);
/// @brief Parse a host snapshot without throwing; hostile input leaves it unchanged.
void from_json(const nlohmann::json& j, HostSnapshot& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::HostSnapshot> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::HostSnapshot& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
