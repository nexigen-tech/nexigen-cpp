// nexigen::observe — per-client SSE SPSC queue implementation.
#include "nexigen/observe/sse_queue.hpp"

#include <algorithm>
#include <cstring>

namespace nexigen::observe {

bool SseClientQueue::push(std::uint32_t kind, std::span<const std::byte> payload) noexcept {
    const std::uint64_t head = head_.value.load(std::memory_order_acquire);
    const std::uint64_t tail = tail_.value.load(std::memory_order_relaxed);
    if (tail - head >= kSseQueueSlots) {
        dropped_.value.fetch_add(1U, std::memory_order_relaxed);
        resync_requested_.value.store(1U, std::memory_order_release);
        return false;
    }
    SseQueueSlot& slot = slots_[tail % kSseQueueSlots];
    const std::size_t length = std::min(payload.size(), kSseQueuePayloadBytes);
    slot.seq.store((tail << 1U) | 1U, std::memory_order_relaxed);
    slot.kind = kind;
    slot.len = static_cast<std::uint32_t>(length);
    if (length > 0U) {
        std::memcpy(slot.payload, payload.data(), length);
    }
    slot.seq.store(tail << 1U, std::memory_order_release);
    tail_.value.store(tail + 1U, std::memory_order_release);
    return true;
}

bool SseClientQueue::peek(SseQueueBatch& out) const noexcept {
    const std::uint64_t head = head_.value.load(std::memory_order_relaxed);
    const std::uint64_t tail = tail_.value.load(std::memory_order_acquire);
    if (head >= tail) {
        return false;
    }
    const SseQueueSlot& slot = slots_[head % kSseQueueSlots];
    const std::uint64_t seq = slot.seq.load(std::memory_order_acquire);
    if (seq != (head << 1U)) {
        return false;
    }
    out.kind = slot.kind;
    out.len = slot.len <= kSseQueuePayloadBytes ? slot.len : kSseQueuePayloadBytes;
    out.payload = slot.payload;
    return true;
}

void SseClientQueue::advance() noexcept {
    const std::uint64_t head = head_.value.load(std::memory_order_relaxed);
    head_.value.store(head + 1U, std::memory_order_release);
}

bool SseClientQueue::consume_resync() noexcept {
    return resync_requested_.value.exchange(0U, std::memory_order_acq_rel) != 0U;
}

std::uint64_t SseClientQueue::dropped() const noexcept {
    return dropped_.value.load(std::memory_order_relaxed);
}

std::uint64_t SseClientQueue::pending() const noexcept {
    const std::uint64_t head = head_.value.load(std::memory_order_acquire);
    const std::uint64_t tail = tail_.value.load(std::memory_order_acquire);
    return tail > head ? tail - head : 0U;
}

} // namespace nexigen::observe
