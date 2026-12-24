// nexigen::tools::probe — wait-free SPSC per-source sample ring.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "nexigen/tools/probe/probe_ring_slot.hpp"
#include "nexigen/tools/probe/sample_ring_control.hpp"

namespace nexigen::tools::probe {

/// @brief Bounded single-producer/single-consumer ring of 384-byte slots.
class ProbeSampleRing {
public:
    ProbeSampleRing() = default;
    ProbeSampleRing(const ProbeSampleRing&) = delete;
    ProbeSampleRing& operator=(const ProbeSampleRing&) = delete;

    /// @brief Preallocate `capacity` slots (cold initialization only).
    /// @param capacity Ring capacity in slots.
    /// @return `true` on success; `false` for zero capacity.
    [[nodiscard]] bool initialize(std::size_t capacity) {
        if (capacity == 0U) {
            return false;
        }
        slots_.clear();
        slots_.resize(capacity);
        control_.head.store(0, std::memory_order_relaxed);
        control_.tail.store(0, std::memory_order_relaxed);
        control_.dropped.store(0, std::memory_order_relaxed);
        control_.produced.store(0, std::memory_order_relaxed);
        last_drop_mono_ns_.store(-1, std::memory_order_relaxed);
        return true;
    }

    /// @brief Wait-free producer push; drops the newest sample when full.
    /// @param event Event to enqueue.
    /// @return `true` when stored; `false` when dropped (counted).
    [[nodiscard]] bool try_push(const ProbeSampleEvent& event) noexcept {
        const std::uint64_t tail = control_.tail.load(std::memory_order_relaxed);
        const std::uint64_t head = control_.head.load(std::memory_order_acquire);
        if (tail - head >= slots_.size()) {
            last_drop_mono_ns_.store(event.t_mono_ns, std::memory_order_release);
            control_.dropped.fetch_add(1U, std::memory_order_release);
            return false;
        }
        slots_[tail % slots_.size()].event = event;
        control_.tail.store(tail + 1U, std::memory_order_release);
        control_.produced.fetch_add(1U, std::memory_order_relaxed);
        return true;
    }

    /// @brief Single-consumer pop; `false` when empty.
    /// @param out Destination event.
    /// @return `true` when an event was copied.
    [[nodiscard]] bool try_pop(ProbeSampleEvent& out) noexcept {
        const std::uint64_t head = control_.head.load(std::memory_order_relaxed);
        const std::uint64_t tail = control_.tail.load(std::memory_order_acquire);
        if (head == tail) {
            return false;
        }
        out = slots_[head % slots_.size()].event;
        control_.head.store(head + 1U, std::memory_order_release);
        return true;
    }

    /// @brief Current queued slot count (approximate across threads).
    [[nodiscard]] std::uint64_t depth() const noexcept {
        const std::uint64_t head = control_.head.load(std::memory_order_acquire);
        const std::uint64_t tail = control_.tail.load(std::memory_order_acquire);
        return tail - head;
    }
    /// @brief Dropped sample total.
    [[nodiscard]] std::uint64_t dropped() const noexcept {
        return control_.dropped.load(std::memory_order_acquire);
    }
    /// @brief Monotonic timestamp of the most recent dropped sample.
    [[nodiscard]] std::int64_t last_drop_mono_ns() const noexcept {
        return last_drop_mono_ns_.load(std::memory_order_acquire);
    }
    /// @brief Produced sample total.
    [[nodiscard]] std::uint64_t produced() const noexcept {
        return control_.produced.load(std::memory_order_relaxed);
    }
    /// @brief Configured capacity in slots.
    [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }
    /// @brief Control block accessor for concurrency tests.
    [[nodiscard]] SampleRingControl& control() noexcept { return control_; }

private:
    std::vector<ProbeRingSlot> slots_{};              ///< Preallocated ring slots.
    SampleRingControl control_{};                     ///< Cache-line-separated indices/counters.
    std::atomic<std::int64_t> last_drop_mono_ns_{-1}; ///< Latest dropped sample time.
};

} // namespace nexigen::tools::probe
