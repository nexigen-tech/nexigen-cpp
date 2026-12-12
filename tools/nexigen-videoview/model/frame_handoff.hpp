// nexigen-videoview — latest-frame-wins hand-off (change video-streams).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/runtime/spsc_ring_buffer.hpp>

#include "decoded_frame.hpp"

namespace nexigen::videoview {

/// @brief Latest-frame hand-off over the project's wait-free SPSC ring.
///
/// A fixed pool of pre-allocated RGB slots is filled by the capture/decode
/// thread; only slot indices cross the ring. The render thread drains queued
/// indices and keeps the newest frame, so a slow consumer skips intermediate
/// frames instead of blocking the producer. Superseded and overflowed frames
/// are counted as drops.
class FrameHandoff {
public:
    /// @brief Number of frame slots in the pool.
    static constexpr std::size_t kSlots = 4U;

    /// @brief Construct with a pre-allocated maximum frame size.
    /// @param max_width Largest accepted width.
    /// @param max_height Largest accepted height.
    FrameHandoff(std::uint32_t max_width = 1920U, std::uint32_t max_height = 1080U);

    FrameHandoff(const FrameHandoff&) = delete;
    FrameHandoff& operator=(const FrameHandoff&) = delete;

    /// @brief Publish the newest frame (producer thread only).
    /// @param frame Frame to publish; its pixels are copied into a pool slot.
    void publish(const DecodedFrame& frame) noexcept;

    /// @brief Drain queued slots and copy the newest one (consumer thread only).
    /// @param out Destination frame.
    /// @return `true` when a frame was copied.
    [[nodiscard]] bool acquire(DecodedFrame& out) noexcept;

    /// @brief Frames accepted into the ring.
    /// @return Publish counter.
    [[nodiscard]] std::uint64_t published() const noexcept {
        return published_.load(std::memory_order_relaxed);
    }

    /// @brief Frames delivered to the consumer.
    /// @return Acquire counter.
    [[nodiscard]] std::uint64_t acquired() const noexcept {
        return acquired_.load(std::memory_order_relaxed);
    }

    /// @brief Frames superseded before delivery plus ring overflows.
    /// @return Drop counter.
    [[nodiscard]] std::uint64_t dropped() const noexcept;

    /// @brief Frames accepted but not yet delivered.
    /// @return Hand-off depth.
    [[nodiscard]] std::uint64_t depth() const noexcept;

    /// @brief Pre-allocated capacity per slot in bytes.
    /// @return `max_width * max_height * 3`.
    [[nodiscard]] std::size_t capacity_bytes() const noexcept { return capacity_bytes_; }

    /// @brief Total bytes reserved by the frame pool and overflow slots.
    /// @return `(kSlots + 2) * capacity_bytes`.
    [[nodiscard]] std::size_t total_bytes() const noexcept {
        return (kSlots + 2U) * capacity_bytes_;
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable hand-off counters.
    [[nodiscard]] std::string to_string() const;

private:
    std::array<DecodedFrame, kSlots> slots_{};                        ///< Pre-allocated frame pool.
    nexigen::runtime::SpscRingBuffer<std::uint32_t, kSlots> ready_{}; ///< Ready slot indices.
    std::atomic<std::uint64_t> published_{0U};
    std::atomic<std::uint64_t> acquired_{0U};
    std::atomic<std::uint64_t> overflow_{0U};
    std::uint32_t write_slot_{0U}; ///< Producer cursor.
    std::size_t capacity_bytes_{0U};
    /// @brief Two stored-latest fallback slots used only when the ring is full.
    ///
    /// Ownership is handed off with CAS on `overflow_state_`: 0 = empty,
    /// 1 = producer writing, 2 = ready, 3 = consumer reading. The producer
    /// claims an empty or ready slot; the consumer claims the newest ready slot,
    /// so no mutex is needed on this exceptional path.
    std::array<DecodedFrame, 2U> overflow_slots_{};
    std::array<std::atomic<std::uint8_t>, 2U> overflow_state_{};
    std::atomic<std::uint8_t> overflow_latest_{0U};
    std::uint8_t overflow_write_{0U};
};

/// @brief Free diagnostic mirror of `FrameHandoff::to_string`.
/// @param handoff Hand-off to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const FrameHandoff& handoff) {
    return handoff.to_string();
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `FrameHandoff`.
template <>
struct std::formatter<nexigen::videoview::FrameHandoff> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::FrameHandoff& handoff, Ctx& ctx) const {
        const std::string text = handoff.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
