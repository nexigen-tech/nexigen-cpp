// nexigen::canopen::decode — bounded PDO configuration history.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <nexigen/canopen/pdo_config.hpp>

namespace nexigen::canopen::decode {

using canopen::PdoConfig;
using PdoSnapshot = canopen::PdoConfig;

/// @brief Bounded ring of past PDO configurations for one binding slot.
///
/// The protocol state itself lives in `nexigen::canopen::Monitor`; this ring
/// only keeps the snapshots a recorded frame may reference by epoch.
class CoNodeRuntime {
public:
    /// @brief Number of retained mapping epochs.
    static constexpr std::size_t snapshot_count{16U};

    /// @brief Drop every snapshot.
    void reset() noexcept;

    /// @brief Replace the history with one configuration.
    /// @param config Initial configuration.
    void seed(const PdoConfig& config) noexcept;

    /// @brief Append one configuration snapshot.
    /// @param config Configuration to retain.
    void append(const PdoConfig& config) noexcept;

    /// @brief Latest epoch.
    /// @return Epoch of the newest snapshot, or `0`.
    [[nodiscard]] std::uint8_t current_epoch() const noexcept;
    /// @brief Latest snapshot.
    /// @return Newest configuration, or an empty one.
    [[nodiscard]] const PdoConfig& current() const noexcept;

    /// @brief Find one epoch.
    /// @param epoch Mapping epoch.
    /// @param stale Receives `true` when the epoch was evicted and the current
    ///        snapshot is substituted.
    /// @return Snapshot reference, or `nullptr` before any snapshot.
    [[nodiscard]] const PdoConfig* snapshot(std::uint8_t epoch, bool& stale) const noexcept;

    /// @brief Number of retained snapshots.
    /// @return Count.
    [[nodiscard]] std::size_t retained_epochs() const noexcept { return count_; }

private:
    std::array<PdoConfig, snapshot_count> snapshots_{}; ///< Epoch ring.
    std::size_t head_{0};                               ///< Oldest snapshot.
    std::size_t count_{0};                              ///< Retained snapshots.
};

} // namespace nexigen::canopen::decode
