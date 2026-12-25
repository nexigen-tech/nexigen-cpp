// nexigen::observe — bounded per-client SSE SPSC queue (32 × 16 KiB).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace nexigen::observe {

/// @brief Fixed SSE queue geometry.
inline constexpr std::size_t kSseQueueSlots = 32U;
inline constexpr std::size_t kSseQueuePayloadBytes = 16368U;
inline constexpr std::size_t kSseQueueSlotBytes = 16384U;

/// @brief 64-byte aligned atomic word (one cache line).
struct alignas(64) SseAtomicWord {
    std::atomic<std::uint64_t> value{0};
};
static_assert(sizeof(SseAtomicWord) == 64U);

/// @brief One 16 KiB SSE queue slot.
struct alignas(64) SseQueueSlot {
    std::atomic<std::uint64_t> seq{0}; ///< Odd while writing, even stable.
    std::uint32_t len{0};              ///< Valid payload bytes.
    std::uint32_t kind{0};             ///< Event kind/cursor tag.
    std::byte payload[kSseQueuePayloadBytes]{};
};
static_assert(sizeof(SseQueueSlot) == kSseQueueSlotBytes);

/// @brief One dequeued SSE batch.
struct SseQueueBatch {
    std::uint32_t kind{0};             ///< Event kind tag.
    std::uint32_t len{0};              ///< Payload length.
    const std::byte* payload{nullptr}; ///< Owned storage valid until advance.
};

/// @brief Slow-client-isolated SPSC queue with overflow resync flag.
class SseClientQueue {
public:
    SseClientQueue() noexcept = default;
    SseClientQueue(const SseClientQueue&) = delete;
    SseClientQueue& operator=(const SseClientQueue&) = delete;

    /// @brief Enqueue one bounded event; false on full queue with resync flagged.
    bool push(std::uint32_t kind, std::span<const std::byte> payload) noexcept;
    /// @brief Peek the next slot (consumer side); caller advances after copying.
    [[nodiscard]] bool peek(SseQueueBatch& out) const noexcept;
    /// @brief Advance the consumer head after a successful peek.
    void advance() noexcept;
    /// @brief Whether the producer overflowed since last consume.
    [[nodiscard]] bool consume_resync() noexcept;
    /// @brief Cumulative dropped events.
    [[nodiscard]] std::uint64_t dropped() const noexcept;
    /// @brief Pending slots count.
    [[nodiscard]] std::uint64_t pending() const noexcept;
    /// @brief Fixed type size in bytes.
    [[nodiscard]] static constexpr std::size_t layout_bytes() noexcept {
        return sizeof(SseClientQueue);
    }

private:
    SseAtomicWord head_{};                 ///< Consumer read counter (cache line 0).
    SseAtomicWord tail_{};                 ///< Producer write counter (cache line 1).
    SseAtomicWord resync_requested_{};     ///< Overflow/resync latch (cache line 2).
    SseAtomicWord dropped_{};              ///< Cumulative dropped count (cache line 3).
    SseQueueSlot slots_[kSseQueueSlots]{}; ///< Fixed 32-slot ring.
};

} // namespace nexigen::observe
