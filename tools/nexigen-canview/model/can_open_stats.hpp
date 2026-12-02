// nexigen-canview — viewer-owned CANopen ingest counters.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace nexigen::canview {

/// @brief Wait-free counters for the CANopen ingest path.
///
/// The core monitor stays telemetry-free; the viewer owns these Tier-1
/// counters and increments them metric-first on the ingest path (OBS-HOT-MET).
class CanOpenStats {
public:
    /// @brief Record one routed frame.
    void record_frame() noexcept { frames_.fetch_add(1U, std::memory_order_relaxed); }
    /// @brief Record one PDO configuration change.
    void record_config_change() noexcept {
        config_changes_.fetch_add(1U, std::memory_order_relaxed);
    }
    /// @brief Record one applied SDO write.
    void record_completed_write() noexcept {
        completed_writes_.fetch_add(1U, std::memory_order_relaxed);
    }

    /// @brief Routed frames observed.
    /// @return Count.
    [[nodiscard]] std::uint64_t frames() const noexcept {
        return frames_.load(std::memory_order_relaxed);
    }
    /// @brief PDO configuration changes observed.
    /// @return Count.
    [[nodiscard]] std::uint64_t config_changes() const noexcept {
        return config_changes_.load(std::memory_order_relaxed);
    }
    /// @brief Applied SDO writes observed.
    /// @return Count.
    [[nodiscard]] std::uint64_t completed_writes() const noexcept {
        return completed_writes_.load(std::memory_order_relaxed);
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line counter summary.
    [[nodiscard]] std::string to_string() const;

private:
    std::atomic<std::uint64_t> frames_{0};           ///< Routed frames.
    std::atomic<std::uint64_t> config_changes_{0};   ///< Configuration changes.
    std::atomic<std::uint64_t> completed_writes_{0}; ///< Applied SDO writes.
};

} // namespace nexigen::canview
