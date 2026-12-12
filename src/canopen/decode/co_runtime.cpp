#include <nexigen/canopen/decode/co_runtime.hpp>

namespace nexigen::canopen::decode {

void CoNodeRuntime::reset() noexcept {
    snapshots_ = {};
    head_ = 0U;
    count_ = 0U;
}

void CoNodeRuntime::seed(const PdoConfig& config) noexcept {
    reset();
    append(config);
}

void CoNodeRuntime::append(const PdoConfig& config) noexcept {
    if (count_ < snapshot_count) {
        snapshots_[(head_ + count_) % snapshot_count] = config;
        ++count_;
        return;
    }
    snapshots_[head_] = config;
    head_ = (head_ + 1U) % snapshot_count;
}

std::uint8_t CoNodeRuntime::current_epoch() const noexcept {
    return count_ == 0U ? 0U : snapshots_[(head_ + count_ - 1U) % snapshot_count].epoch;
}

const PdoConfig& CoNodeRuntime::current() const noexcept {
    static const PdoConfig empty{};
    return count_ == 0U ? empty : snapshots_[(head_ + count_ - 1U) % snapshot_count];
}

const PdoConfig* CoNodeRuntime::snapshot(std::uint8_t epoch, bool& stale) const noexcept {
    stale = false;
    if (count_ == 0U) {
        return nullptr;
    }
    for (std::size_t index = 0U; index < count_; ++index) {
        const PdoConfig& candidate = snapshots_[(head_ + index) % snapshot_count];
        if (candidate.epoch == epoch) {
            return &candidate;
        }
    }
    stale = true;
    return &current();
}

} // namespace nexigen::canopen::decode
