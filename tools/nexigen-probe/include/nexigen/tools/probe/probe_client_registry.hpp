// nexigen::tools::probe — lock-free client session statistics registry.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include <nexigen/tools/probe/protocol/probe_client_list.hpp>

namespace nexigen::tools::probe {

/// @brief Client status flag bits in `ProbeClientStatus::flags`.
inline constexpr std::uint32_t probe_client_flag_connected = 1U;
inline constexpr std::uint32_t probe_client_flag_subscribed = 2U;
inline constexpr std::uint32_t probe_client_flag_self_query = 4U;
inline constexpr std::uint32_t probe_client_flag_resync_pending = 8U;
inline constexpr std::uint32_t probe_client_flag_closing = 16U;

/// @brief Maximum authenticated sessions (hard cap 16).
inline constexpr std::size_t probe_max_clients_hard = 16;

/// @brief Slot lifecycle states for publication-safe lock-free snapshots.
inline constexpr std::uint8_t probe_client_slot_free = 0U;
inline constexpr std::uint8_t probe_client_slot_initializing = 1U;
inline constexpr std::uint8_t probe_client_slot_active = 2U;

/// @brief One lock-free client session statistics slot.
struct ProbeClientSlot {
    char client_id[64]{};
    std::uint32_t peer_pid = 0;
    std::uint32_t peer_uid = 0;
    std::uint32_t peer_gid = 0;
    std::atomic<std::uint8_t> state{probe_client_slot_free};
    std::atomic<std::uint32_t> flags{0};
    std::atomic<std::uint16_t> source_mask{0};
    std::atomic<std::uint16_t> queue_depth{0};
    std::atomic<std::uint16_t> queue_capacity{0};
    std::atomic<std::uint64_t> connected_since_ns{0};
    std::atomic<std::uint64_t> last_activity_ns{0};
    std::atomic<std::uint64_t> last_send_ns{0};
    std::atomic<std::uint64_t> batches_enqueued{0};
    std::atomic<std::uint64_t> batches_sent{0};
    std::atomic<std::uint64_t> batches_dropped{0};
    std::atomic<std::uint64_t> bytes_enqueued{0};
    std::atomic<std::uint64_t> bytes_sent{0};
    std::atomic<std::uint64_t> bytes_dropped{0};
    std::atomic<std::uint64_t> gaps_sent{0};
    std::atomic<std::uint64_t> resyncs{0};
};

/// @brief Registry of authenticated client sessions and aggregate counters.
class ProbeClientRegistry {
public:
    ProbeClientRegistry() noexcept;

    /// @brief Register a newly authenticated session.
    /// @param client_id Negotiated client id.
    /// @param pid Peer pid.
    /// @param uid Peer uid.
    /// @param gid Peer gid.
    /// @param connected_since_ns Connection timestamp.
    /// @param queue_capacity Queue capacity.
    /// @return Slot index or `-1` when full.
    int register_session(const char* client_id, std::uint32_t pid, std::uint32_t uid,
                         std::uint32_t gid, std::uint64_t connected_since_ns,
                         std::uint16_t queue_capacity) noexcept;

    /// @brief Unregister a closed session.
    /// @param index Slot index.
    void unregister_session(int index) noexcept;

    /// @brief Update session subscription/source mask.
    /// @param index Slot index.
    /// @param mask Source mask.
    void set_source_mask(int index, std::uint16_t mask) noexcept;

    /// @brief Set/clear one status flag bit.
    /// @param index Slot index.
    /// @param flag Flag bit constant.
    /// @param enabled New bit value.
    void set_flag(int index, std::uint32_t flag, bool enabled) noexcept;

    /// @brief Update queue depth for status snapshots.
    void set_queue_depth(int index, std::uint16_t depth) noexcept;
    /// @brief Mark activity timestamp.
    void mark_activity(int index, std::uint64_t t_mono_ns) noexcept;
    /// @brief Record one sent frame/batch, bytes, and send timestamp.
    void record_sent(int index, std::uint64_t bytes, bool batch, std::uint64_t t_mono_ns) noexcept;
    /// @brief Record one enqueued batch/bytes.
    void record_enqueued(int index, std::uint64_t bytes, bool batch) noexcept;
    /// @brief Record one dropped batch/bytes.
    void record_dropped(int index, std::uint64_t bytes, bool batch) noexcept;
    /// @brief Record one gap sent.
    void record_gap(int index) noexcept;
    /// @brief Record one resync served.
    void record_resync(int index) noexcept;

    /// @brief Snapshot bounded client list with self-query marking.
    /// @param self_index Index of querying connection (or `-1` if none).
    /// @param out Client list populated.
    void snapshot(int self_index, protocol::ProbeClientList& out) const noexcept;

    /// @brief Number of active authenticated sessions.
    [[nodiscard]] std::uint32_t connected_total() const noexcept {
        return connected_.load(std::memory_order_relaxed);
    }

    /// @brief Access one slot (for endpoint/dispatcher updates).
    [[nodiscard]] ProbeClientSlot* slot(int index) noexcept;

private:
    std::array<ProbeClientSlot, probe_max_clients_hard> slots_{};
    std::atomic<std::uint32_t> connected_{0};
};

} // namespace nexigen::tools::probe
