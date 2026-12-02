#include "co_summary_ring.hpp"

namespace nexigen::canview {

void CoSummaryRing::clear() noexcept {
    head_ = 0U;
    count_ = 0U;
}

void CoSummaryRing::append(std::uint64_t seq, const CoSummaryEntry& entry) noexcept {
    CoSummaryEntry stored = entry;
    stored.seq = seq;
    if (count_ == capacity) {
        entries_[head_] = stored;
        head_ = (head_ + 1U) % capacity;
        return;
    }
    entries_[(head_ + count_) % capacity] = stored;
    ++count_;
}

const CoSummaryEntry* CoSummaryRing::find(std::uint64_t seq) const noexcept {
    std::size_t low = 0U;
    std::size_t high = count_;
    while (low < high) {
        const std::size_t middle = low + (high - low) / 2U;
        const CoSummaryEntry& candidate = entries_[(head_ + middle) % capacity];
        if (candidate.seq < seq) {
            low = middle + 1U;
        } else {
            high = middle;
        }
    }
    if (low < count_ && entries_[(head_ + low) % capacity].seq == seq) {
        return &entries_[(head_ + low) % capacity];
    }
    return nullptr;
}

} // namespace nexigen::canview
