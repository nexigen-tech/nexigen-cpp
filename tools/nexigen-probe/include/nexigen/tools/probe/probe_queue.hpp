// nexigen::tools::probe — bounded per-client SPSC outbound frame queue.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>
#include <nexigen/tools/probe/protocol/probe_frame_header.hpp>

namespace nexigen::tools::probe {

/// @brief Exact cache-line-separated outbound queue control block (256 bytes).
struct alignas(64) ProbeQueueControl {
    alignas(64) std::atomic<std::uint64_t> head{0};       ///< Consumer-published read index.
    alignas(64) std::atomic<std::uint64_t> tail{0};       ///< Producer-owned write index.
    alignas(64) std::atomic<std::uint64_t> dropped{0};    ///< Relaxed drop counter.
    alignas(64) std::atomic<bool> close_requested{false}; ///< Persistent overflow/close flag.
};

static_assert(sizeof(ProbeQueueControl) == 256, "queue control must stay 4 x 64 bytes");
static_assert(alignof(ProbeQueueControl) == 64, "queue control must be cache-line aligned");
static_assert(sizeof(std::atomic<std::uint64_t>) == 8, "atomic u64 must remain lock-free word");

/// @brief Bounded SPSC outbound ring holding full frame bytes per slot.
class ProbeClientQueue {
public:
    /// @brief Alignment of one queue slot.
    /// @param max_payload Configured payload bound.
    /// @return `align_up(32 + max_payload, 64)`.
    [[nodiscard]] static constexpr std::size_t stride_for(std::uint32_t max_payload) noexcept {
        const std::size_t raw = 32U + static_cast<std::size_t>(max_payload);
        return (raw + 63U) / 64U * 64U;
    }

    /// @brief Preallocate `capacity` slots of the exact stride.
    /// @param capacity Number of queue slots.
    /// @param max_payload Configured payload bound.
    /// @return `true` on success.
    [[nodiscard]] bool initialize(std::uint32_t capacity, std::uint32_t max_payload) noexcept {
        if (capacity == 0U || max_payload == 0U) return false;
        capacity_ = capacity;
        max_payload_ = max_payload;
        stride_ = stride_for(max_payload);
        storage_.assign(static_cast<std::size_t>(capacity_) * stride_, 0);
        reset();
        return true;
    }

    /// @brief Producer enqueue; drops and counts when full, never blocks.
    /// @param header Frame header (magic/size filled by codec).
    /// @param payload Frame payload bytes.
    /// @return `true` when stored; `false` when dropped/closed.
    [[nodiscard]] bool try_enqueue(const protocol::ProbeFrameHeader& header,
                                   std::span<const std::uint8_t> payload) noexcept {
        if (storage_.empty()) return false;
        const std::uint64_t tail = control_.tail.load(std::memory_order_relaxed);
        const std::uint64_t head = control_.head.load(std::memory_order_acquire);
        if (control_.close_requested.load(std::memory_order_acquire) || tail - head >= capacity_) {
            dropped_.fetch_add(1U, std::memory_order_relaxed);
            dropped_bytes_.fetch_add(32U + payload.size(), std::memory_order_relaxed);
            control_.dropped.fetch_add(1U, std::memory_order_relaxed);
            ++consecutive_overflows_;
            if (consecutive_overflows_ >= overflow_disconnect_threshold) {
                control_.close_requested.store(true, std::memory_order_release);
            }
            return false;
        }
        auto* slot_data = storage_.data() + (tail % capacity_) * stride_;
        const auto encoded = protocol::encode_frame(std::span<std::uint8_t>(slot_data, stride_),
                                                    header, payload, max_payload_);
        if (!encoded) {
            dropped_.fetch_add(1U, std::memory_order_relaxed);
            control_.dropped.fetch_add(1U, std::memory_order_relaxed);
            return false;
        }
        consecutive_overflows_ = 0;
        control_.tail.store(tail + 1U, std::memory_order_release);
        enqueued_.fetch_add(1U, std::memory_order_relaxed);
        enqueued_bytes_.fetch_add(32U + payload.size(), std::memory_order_relaxed);
        return true;
    }

    /// @brief Consumer peek: returns slot bytes without advancing head.
    /// @param slot_size Receives total frame bytes in the slot.
    /// @return Pointer to slot bytes or `nullptr` when empty.
    [[nodiscard]] const std::uint8_t* peek_slot(std::size_t& slot_size) const noexcept {
        if (storage_.empty()) return nullptr;
        const std::uint64_t head = control_.head.load(std::memory_order_relaxed);
        const std::uint64_t tail = control_.tail.load(std::memory_order_acquire);
        if (head == tail) return nullptr;
        const auto* slot_data = storage_.data() + (head % capacity_) * stride_;
        const std::uint32_t payload_size = static_cast<std::uint32_t>(slot_data[12]) |
                                           (static_cast<std::uint32_t>(slot_data[13]) << 8U) |
                                           (static_cast<std::uint32_t>(slot_data[14]) << 16U) |
                                           (static_cast<std::uint32_t>(slot_data[15]) << 24U);
        if (payload_size > max_payload_) return nullptr;
        slot_size = 32U + payload_size;
        return slot_data;
    }

    /// @brief Consumer commit: release the peeked slot after complete send.
    /// @param sent_bytes Frame bytes sent (counted in sent bytes).
    void commit_pop(std::size_t sent_bytes) noexcept {
        const std::uint64_t head = control_.head.load(std::memory_order_relaxed);
        sent_.fetch_add(1U, std::memory_order_relaxed);
        sent_bytes_.fetch_add(sent_bytes, std::memory_order_relaxed);
        control_.head.store(head + 1U, std::memory_order_release);
    }

    /// @brief Convenience pop used by tests: copies and commits one frame.
    [[nodiscard]] bool try_dequeue(std::span<std::uint8_t> out) noexcept {
        const std::uint8_t* slot = nullptr;
        std::size_t size = 0;
        slot = peek_slot(size);
        if (slot == nullptr || out.size() < size) return false;
        for (std::size_t i = 0; i < size; ++i)
            out[i] = slot[i];
        commit_pop(size);
        return true;
    }

    /// @brief Clear indices/statistics for a fresh session (cold path).
    void reset() noexcept {
        control_.head.store(0, std::memory_order_relaxed);
        control_.tail.store(0, std::memory_order_relaxed);
        control_.dropped.store(0, std::memory_order_relaxed);
        control_.close_requested.store(false, std::memory_order_relaxed);
        consecutive_overflows_ = 0;
        enqueued_.store(0, std::memory_order_relaxed);
        sent_.store(0, std::memory_order_relaxed);
        dropped_.store(0, std::memory_order_relaxed);
        enqueued_bytes_.store(0, std::memory_order_relaxed);
        sent_bytes_.store(0, std::memory_order_relaxed);
        dropped_bytes_.store(0, std::memory_order_relaxed);
    }

    /// @brief Request consumer-side close.
    void request_close() noexcept {
        control_.close_requested.store(true, std::memory_order_release);
    }
    /// @brief Whether close was requested.
    [[nodiscard]] bool close_requested() const noexcept {
        return control_.close_requested.load(std::memory_order_acquire);
    }
    /// @brief Slot capacity.
    [[nodiscard]] std::uint32_t capacity() const noexcept { return capacity_; }
    /// @brief Slot stride bytes.
    [[nodiscard]] std::size_t stride() const noexcept { return stride_; }
    /// @brief Current queued frame depth.
    [[nodiscard]] std::uint64_t depth() const noexcept {
        const std::uint64_t head = control_.head.load(std::memory_order_acquire);
        const std::uint64_t tail = control_.tail.load(std::memory_order_acquire);
        return tail - head;
    }
    /// @brief Control block accessor.
    [[nodiscard]] const ProbeQueueControl& control() const noexcept { return control_; }
    /// @brief Enqueued batch count.
    [[nodiscard]] std::uint64_t enqueued() const noexcept {
        return enqueued_.load(std::memory_order_relaxed);
    }
    /// @brief Sent batch count.
    [[nodiscard]] std::uint64_t sent() const noexcept {
        return sent_.load(std::memory_order_relaxed);
    }
    /// @brief Dropped batch count.
    [[nodiscard]] std::uint64_t dropped() const noexcept {
        return dropped_.load(std::memory_order_relaxed);
    }
    /// @brief Enqueued bytes.
    [[nodiscard]] std::uint64_t enqueued_bytes() const noexcept {
        return enqueued_bytes_.load(std::memory_order_relaxed);
    }
    /// @brief Sent bytes.
    [[nodiscard]] std::uint64_t sent_bytes() const noexcept {
        return sent_bytes_.load(std::memory_order_relaxed);
    }
    /// @brief Dropped bytes.
    [[nodiscard]] std::uint64_t dropped_bytes() const noexcept {
        return dropped_bytes_.load(std::memory_order_relaxed);
    }
    /// @brief Consecutive overflow threshold that requests disconnect.
    static constexpr std::uint64_t overflow_disconnect_threshold = 8;

private:
    std::vector<std::uint8_t> storage_{};     ///< Preallocated slot storage.
    ProbeQueueControl control_{};             ///< Cache-line-separated atomics.
    std::uint32_t capacity_ = 0;              ///< Slot count.
    std::uint32_t max_payload_ = 0;           ///< Payload bound.
    std::size_t stride_ = 0;                  ///< Slot stride.
    std::uint64_t consecutive_overflows_ = 0; ///< Producer-owned overflow streak.
    std::atomic<std::uint64_t> enqueued_{0};
    std::atomic<std::uint64_t> sent_{0};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<std::uint64_t> enqueued_bytes_{0};
    std::atomic<std::uint64_t> sent_bytes_{0};
    std::atomic<std::uint64_t> dropped_bytes_{0};
};

} // namespace nexigen::tools::probe
