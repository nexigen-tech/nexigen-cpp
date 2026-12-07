// nexigen-videoview — latest-frame-wins hand-off implementation.
#include "frame_handoff.hpp"

#include <utility>

namespace nexigen::videoview {

namespace {

constexpr std::uint8_t kEmpty = 0U;
constexpr std::uint8_t kWriting = 1U;
constexpr std::uint8_t kReady = 2U;
constexpr std::uint8_t kReading = 3U;

/// @brief Claim an empty or ready fallback slot for writing.
[[nodiscard]] bool claim(std::atomic<std::uint8_t>& state) noexcept {
    std::uint8_t expected = kEmpty;
    if (state.compare_exchange_strong(expected, kWriting, std::memory_order_acq_rel)) {
        return true;
    }
    expected = kReady;
    return state.compare_exchange_strong(expected, kWriting, std::memory_order_acq_rel);
}

} // namespace

FrameHandoff::FrameHandoff(std::uint32_t max_width, std::uint32_t max_height)
    : capacity_bytes_(static_cast<std::size_t>(max_width) * max_height * 3U) {
    for (auto& slot : slots_) {
        slot.rgb.reserve(capacity_bytes_);
    }
    for (auto& slot : overflow_slots_) {
        slot.rgb.reserve(capacity_bytes_);
    }
    for (auto& state : overflow_state_) {
        state.store(kEmpty, std::memory_order_relaxed);
    }
}

void FrameHandoff::publish(const DecodedFrame& frame) noexcept {
    if (!frame.valid() || frame.rgb.size() > capacity_bytes_) {
        overflow_.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    if (ready_.is_full()) {
        // Full ring: keep the newest frame in one of two fallback slots. The
        // producer claims ownership with CAS, so no lock and no concurrent
        // write can corrupt a slot the consumer is reading.
        std::uint8_t index = overflow_write_;
        if (!claim(overflow_state_[index])) {
            index = static_cast<std::uint8_t>(1U - index);
            if (!claim(overflow_state_[index])) {
                overflow_.fetch_add(1U, std::memory_order_relaxed);
                return;
            }
        }
        overflow_slots_[index] = frame;
        overflow_state_[index].store(kReady, std::memory_order_release);
        overflow_latest_.store(index, std::memory_order_release);
        overflow_write_ = static_cast<std::uint8_t>(1U - index);
        published_.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    DecodedFrame& slot = slots_[write_slot_];
    slot.width = frame.width;
    slot.height = frame.height;
    slot.capture_mono_ns = frame.capture_mono_ns;
    slot.source_sequence = frame.source_sequence;
    slot.config_epoch = frame.config_epoch;
    slot.rgb.assign(frame.rgb.begin(), frame.rgb.end());
    if (!ready_.try_push(write_slot_).has_value()) {
        overflow_.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    write_slot_ = (write_slot_ + 1U) % kSlots;
    published_.fetch_add(1U, std::memory_order_relaxed);
}

bool FrameHandoff::acquire(DecodedFrame& out) noexcept {
    std::uint32_t index = 0U;
    bool have = false;
    while (ready_.try_pop(index).has_value()) {
        if (index >= kSlots) {
            continue;
        }
        out = slots_[index];
        have = true;
    }
    for (int round = 0; round < 2; ++round) {
        const std::uint8_t overflow_index = overflow_latest_.load(std::memory_order_acquire);
        std::uint8_t expected = kReady;
        if (!overflow_state_[overflow_index].compare_exchange_strong(expected, kReading,
                                                                     std::memory_order_acq_rel)) {
            break;
        }
        out = overflow_slots_[overflow_index];
        overflow_state_[overflow_index].store(kEmpty, std::memory_order_release);
        have = true;
    }
    if (!have) {
        return false;
    }
    acquired_.fetch_add(1U, std::memory_order_relaxed);
    return true;
}

std::uint64_t FrameHandoff::dropped() const noexcept {
    const std::uint64_t published = published_.load(std::memory_order_relaxed);
    const std::uint64_t acquired = acquired_.load(std::memory_order_relaxed);
    const std::uint64_t superseded = published > acquired + 1U ? published - acquired - 1U : 0U;
    return superseded + overflow_.load(std::memory_order_relaxed);
}

std::uint64_t FrameHandoff::depth() const noexcept {
    const std::uint64_t published = published_.load(std::memory_order_relaxed);
    const std::uint64_t acquired = acquired_.load(std::memory_order_relaxed);
    return published > acquired ? published - acquired : 0U;
}

std::string FrameHandoff::to_string() const {
    return std::format(
        "FrameHandoff(slots={}, published={}, acquired={}, dropped={}, depth={}, "
        "overflow={}, capacity_bytes={}, overflow_latest={}, overflow_states=[{},{}])",
        kSlots, published(), acquired(), dropped(), depth(),
        overflow_.load(std::memory_order_relaxed), capacity_bytes_,
        overflow_latest_.load(std::memory_order_relaxed),
        overflow_state_[0].load(std::memory_order_relaxed),
        overflow_state_[1].load(std::memory_order_relaxed));
}

} // namespace nexigen::videoview
