// nexigen::tools::bridge — bounded read-only L1 host collector
// (change nexigen-metrics-bridge; design D4).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/tools/host/host_facts_collector.hpp>

namespace nexigen::tools::bridge {

/// @brief Source availability bit positions in `L1SampleBatch`.
enum class L1Source : std::uint8_t {
    Cpu = 0,
    Memory = 1,
    Disk = 2,
    Net = 3,
    Thermal = 4,
    Power = 5,
    Inventory = 6,
};

/// @brief Bit mask for one `L1Source`.
[[nodiscard]] constexpr std::uint8_t l1_source_bit(L1Source source) noexcept {
    return static_cast<std::uint8_t>(1U << static_cast<std::uint8_t>(source));
}

/// @brief One bounded L1 sample (engineered strings, no heap on the read path).
struct L1MetricSample {
    std::array<char, 16> source{}; ///< Source label.
    std::array<char, 64> entity{}; ///< Entity label.
    std::array<char, 64> device{}; ///< Optional device/interface/zone label.
    std::array<char, 64> metric{}; ///< Metric name.
    double value{0.0};             ///< Sample value.
};

/// @brief One bounded collection pass result.
struct L1SampleBatch {
    static constexpr std::size_t kMaxSamples = 768U;
    std::array<L1MetricSample, kMaxSamples> samples{}; ///< Collected samples.
    std::size_t count{0U};                             ///< Valid samples.
    std::uint8_t available_mask{0U};                   ///< Sources with at least one sample.
    std::uint8_t missing_mask{0U};   ///< Sources whose backing file/dir is absent.
    std::uint8_t malformed_mask{0U}; ///< Sources with malformed partial input.
    std::uint32_t errors{0U};        ///< Read/parse error count.
};

/// @brief Fixed per-family caps for opt-in detail series.
///
/// Detail parsing ignores entries beyond these caps so the bounded batch and
/// catalog cannot grow without limit on large hosts.
struct DetailFamilyCaps {
    static constexpr std::size_t cpus = 64U;           ///< Per-CPU `cpuN` entries.
    static constexpr std::size_t disks = 16U;          ///< Per-device disk entries.
    static constexpr std::size_t net_interfaces = 16U; ///< Per-interface net entries.
    static constexpr std::size_t thermal_zones = 16U;  ///< Thermal zones.
    static constexpr std::size_t power_sensors = 16U;  ///< Battery/hwmon sensors.
};

/// @brief Single constexpr detail-family cap table.
inline constexpr DetailFamilyCaps kDetailFamilyCaps{};

/// @brief Read-only L1 collector over injectable `/proc` and `/sys` roots.
class L1Collector {
public:
    /// @brief Construct a collector for one root pair.
    /// @param proc_root Procfs root, default `/proc`.
    /// @param sys_root Sysfs root, default `/sys`.
    /// @param detail Whether opt-in per-CPU/device/interface/sensor series emit.
    L1Collector(std::string proc_root = "/proc", std::string sys_root = "/sys",
                bool detail = false);

    /// @brief Collect one bounded sample batch using only read-only opens.
    /// @return Fixed-size sample batch with availability/error masks.
    [[nodiscard]] L1SampleBatch sample() noexcept;

    /// @brief Current proc root.
    [[nodiscard]] const std::string& proc_root() const noexcept { return proc_root_; }
    /// @brief Current sys root.
    [[nodiscard]] const std::string& sys_root() const noexcept { return sys_root_; }
    /// @brief Whether detail families are enabled.
    [[nodiscard]] bool detail_enabled() const noexcept { return detail_; }

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;

private:
    std::string proc_root_{"/proc"};
    std::string sys_root_{"/sys"};
    bool detail_{false};
    host::HostFactsCollector collector_;
};

} // namespace nexigen::tools::bridge
