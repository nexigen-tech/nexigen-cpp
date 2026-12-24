// nexigen::tools::probe — lock-free health/status aggregation.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include <nexigen/tools/probe/protocol/probe_health_status.hpp>
#include <nexigen/tools/probe/protocol/probe_source_health.hpp>

namespace nexigen::tools::probe {

/// @brief Counter index for per-source health counters.
enum class ProbeSourceCounter : std::uint8_t {
    Samples = 0,            ///< Samples produced.
    Drops = 1,              ///< Ring drops.
    Gaps = 2,               ///< Gaps emitted.
    CollectionErrors = 3,   ///< Collection errors.
    LatestValuesDropped = 4 ///< Latest-values cache overflow.
};

/// @brief Process-local health/status registry read lock-free by status queries.
class ProbeHealthRegistry {
public:
    ProbeHealthRegistry() noexcept;

    /// @brief Publish lifecycle state with release ordering.
    /// @param state New lifecycle state.
    void set_lifecycle(protocol::ProbeLifecycleState state) noexcept;
    /// @brief Current lifecycle state.
    [[nodiscard]] protocol::ProbeLifecycleState lifecycle() const noexcept;

    /// @brief Record whether privileges were dropped.
    /// @param dropped Whether capabilities were dropped.
    void set_privileges_dropped(bool dropped) noexcept;

    /// @brief Publish placement masks (startup snapshot).
    /// @param status Placement status.
    void set_placement_status(const protocol::ProbePlacementStatus& status) noexcept;

    /// @brief Mark one role applied or failed (atomic, thread-safe).
    /// @param role_bit Role bit mask.
    /// @param applied `true` when the role placement applied.
    void mark_placement_role(std::uint16_t role_bit, bool applied) noexcept;

    /// @brief Publish effective resource limit status (startup snapshot).
    /// @param status Resource limit status.
    void set_resource_status(const protocol::ProbeResourceLimitsStatus& status) noexcept;

    /// @brief Publish per-source state and typed degradation reason.
    /// @param source Source index 0..4.
    /// @param state Source state.
    /// @param reason Degradation reason.
    void set_source_state(protocol::ProbeSourceKind source, protocol::ProbeSourceState state,
                          protocol::ProbeDegradationReason reason) noexcept;

    /// @brief Add one per-source counter delta.
    /// @param source Source index 0..4.
    /// @param counter Counter selector.
    /// @param delta Non-negative delta.
    void add_source_counter(protocol::ProbeSourceKind source, ProbeSourceCounter counter,
                            std::uint64_t delta = 1U) noexcept;

    /// @brief Update connected client aggregate.
    /// @param connected Number of authenticated sessions.
    void set_connected_clients(std::uint32_t connected) noexcept;
    /// @brief Increment client batch/byte aggregate counter by kind.
    void add_client_batches_enqueued(std::uint64_t count) noexcept;
    /// @brief Increment sent batches aggregate.
    void add_client_batches_sent(std::uint64_t count) noexcept;
    /// @brief Increment dropped batches aggregate.
    void add_client_batches_dropped(std::uint64_t count) noexcept;
    /// @brief Increment sent bytes aggregate.
    void add_client_bytes_sent(std::uint64_t bytes) noexcept;
    /// @brief Increment dropped bytes aggregate.
    void add_client_bytes_dropped(std::uint64_t bytes) noexcept;

    /// @brief Build a consistent top-level health snapshot.
    /// @return Current health status.
    [[nodiscard]] protocol::ProbeHealthStatus snapshot() const;

private:
    std::atomic<std::uint8_t> lifecycle_{
        static_cast<std::uint8_t>(protocol::ProbeLifecycleState::Disabled)};
    std::atomic<bool> privileges_dropped_{false};
    std::atomic<std::uint16_t> placement_applied_{0};
    std::atomic<std::uint16_t> placement_failed_{0};
    protocol::ProbeResourceLimitsStatus resources_{};
    std::array<std::atomic<std::uint8_t>, 5> source_states_{};
    std::array<std::atomic<std::uint8_t>, 5> source_reasons_{};
    std::array<std::array<std::atomic<std::uint64_t>, 5>, 5> source_counters_{};
    std::atomic<std::uint32_t> connected_clients_{0};
    std::atomic<std::uint64_t> client_batches_enqueued_{0};
    std::atomic<std::uint64_t> client_batches_sent_{0};
    std::atomic<std::uint64_t> client_batches_dropped_{0};
    std::atomic<std::uint64_t> client_bytes_sent_{0};
    std::atomic<std::uint64_t> client_bytes_dropped_{0};
};

} // namespace nexigen::tools::probe
