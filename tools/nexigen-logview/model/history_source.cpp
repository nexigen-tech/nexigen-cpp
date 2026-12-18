#include "history_source.hpp"

#include <algorithm>
#include <utility>

namespace nexigen::logview {

namespace {

constexpr std::size_t kMaxSnapshotRecords = kMaxSnapshotRecordBytes / kSnapshotRecordBytes;

bool in_scope(const RecordView& view, std::string_view source, bool all) noexcept {
    if (!view.is_frame()) {
        return true;
    }
    if (all) {
        return true;
    }
    return view.frame->app_id_text() == source.substr(0, 16);
}

/// @brief Lowest selected sequence and number of matching frames.
struct SnapshotSelection {
    std::uint64_t low{0};
    std::size_t frames{0};
};

/// @brief Buffers filled while collecting one frozen-history snapshot.
struct SnapshotData {
    std::vector<nexigen::logging::LogFrame> frames{};
    std::vector<std::uint8_t> kinds{};
    std::vector<std::int64_t> prev{};
    std::vector<std::uint64_t> seqs{};
};

/// @brief Select the newest matching frames of the requested scope.
/// @param ring Live history to scan.
/// @param source Application id; ignored when `all` is true.
/// @param all Copy every source.
/// @return Lowest selected sequence and selected frame count.
SnapshotSelection select_snapshot_low(const RecordRing& ring, std::string_view source, bool all) {
    // Select the newest records of the requested scope. The resulting range is
    // later materialised together with every gap record that falls inside it,
    // so gaps count toward the same budget as frames.
    SnapshotSelection selection{};
    selection.low = ring.tail();
    for (std::uint64_t seq = ring.tail(); seq > ring.head();) {
        --seq;
        const auto view = ring.find(seq);
        if (!view.has_value() || !view->is_frame() || !in_scope(*view, source, all)) {
            continue;
        }
        selection.low = seq;
        ++selection.frames;
        if (selection.frames >= kMaxSnapshotRecords) {
            break;
        }
    }
    return selection;
}

/// @brief Materialise every in-scope record from `low` up to the ring tail.
/// @param ring Live history to read.
/// @param source Application id; ignored when `all` is true.
/// @param all Copy every source.
/// @param low First absolute sequence to inspect.
/// @param data Destination buffers, reserved to the snapshot budget.
void collect_snapshot_records(const RecordRing& ring, std::string_view source, bool all,
                              std::uint64_t low, SnapshotData& data) {
    data.frames.reserve(kMaxSnapshotRecords);
    data.kinds.reserve(kMaxSnapshotRecords);
    data.prev.reserve(kMaxSnapshotRecords);
    data.seqs.reserve(kMaxSnapshotRecords);

    for (std::uint64_t seq = low; seq < ring.tail(); ++seq) {
        const auto view = ring.find(seq);
        if (!view.has_value() || !in_scope(*view, source, all)) {
            continue;
        }
        data.frames.push_back(*view->frame);
        data.kinds.push_back(static_cast<std::uint8_t>(view->kind));
        data.prev.push_back(view->is_frame() ? view->prev_same_app_ns
                                             : static_cast<std::int64_t>(view->gap_count));
        data.seqs.push_back(seq);
    }
}

/// @brief Drop oldest snapshot records beyond the snapshot budget.
/// @param data Buffers holding the collected records.
void trim_snapshot_data(SnapshotData& data) {
    if (data.seqs.size() <= kMaxSnapshotRecords) {
        return;
    }
    const std::size_t excess = data.seqs.size() - kMaxSnapshotRecords;
    const auto count = static_cast<std::ptrdiff_t>(excess);
    data.frames.erase(data.frames.begin(), data.frames.begin() + count);
    data.kinds.erase(data.kinds.begin(), data.kinds.begin() + count);
    data.prev.erase(data.prev.begin(), data.prev.begin() + count);
    data.seqs.erase(data.seqs.begin(), data.seqs.begin() + count);
}

} // namespace

std::shared_ptr<FrozenHistory> FrozenHistory::capture(const RecordRing& ring,
                                                      std::string_view source, bool all) {
    auto frozen = std::shared_ptr<FrozenHistory>(new FrozenHistory());
    if (ring.size() == 0U) {
        return frozen;
    }

    SnapshotSelection selection = select_snapshot_low(ring, source, all);
    if (selection.frames == 0U) {
        if (!all || ring.size() == 0U) {
            return frozen;
        }
        selection.low = ring.head();
    }

    SnapshotData data{};
    collect_snapshot_records(ring, source, all, selection.low, data);
    trim_snapshot_data(data);
    frozen->frames_ = std::move(data.frames);
    frozen->kinds_ = std::move(data.kinds);
    frozen->prev_ = std::move(data.prev);
    frozen->seqs_ = std::move(data.seqs);
    return frozen;
}

std::optional<RecordView> FrozenHistory::find(std::uint64_t seq) const noexcept {
    const auto slot = slot_for(seq);
    if (!slot.has_value()) {
        return std::nullopt;
    }
    RecordView out{};
    out.seq = seq;
    out.kind = static_cast<RecordKind>(kinds_[*slot]);
    out.frame = &frames_[*slot];
    if (out.kind == RecordKind::Frame) {
        out.prev_same_app_ns = prev_[*slot];
    } else {
        out.gap_count = static_cast<std::uint64_t>(prev_[*slot]);
    }
    return out;
}

std::optional<std::size_t> FrozenHistory::slot_for(std::uint64_t seq) const noexcept {
    const auto it = std::lower_bound(seqs_.begin(), seqs_.end(), seq);
    if (it == seqs_.end() || *it != seq) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(seqs_.begin(), it));
}

HistorySource HistorySource::live(const RecordRing& ring) noexcept {
    HistorySource out{};
    out.live_ = &ring;
    return out;
}

HistorySource HistorySource::frozen(const FrozenHistory& history) noexcept {
    HistorySource out{};
    out.frozen_ = &history;
    return out;
}

std::uint64_t HistorySource::head() const noexcept {
    return live_ != nullptr ? live_->head() : (frozen_ != nullptr ? frozen_->head() : 0U);
}

std::uint64_t HistorySource::tail() const noexcept {
    return live_ != nullptr ? live_->tail() : (frozen_ != nullptr ? frozen_->tail() : 0U);
}

std::size_t HistorySource::size() const noexcept {
    if (live_ != nullptr) {
        return live_->tail() - live_->head();
    }
    return frozen_ != nullptr ? frozen_->size() : 0U;
}

std::size_t HistorySource::slot_count() const noexcept {
    if (live_ != nullptr) {
        return live_->capacity();
    }
    return frozen_ != nullptr ? frozen_->size() : 0U;
}

std::uint64_t HistorySource::seq_at(std::size_t index) const noexcept {
    if (live_ != nullptr) {
        return live_->head() + index;
    }
    return frozen_ != nullptr ? frozen_->seq_at(index) : 0U;
}

std::optional<RecordView> HistorySource::find(std::uint64_t seq) const noexcept {
    if (live_ != nullptr) {
        return live_->find(seq);
    }
    return frozen_ != nullptr ? frozen_->find(seq) : std::nullopt;
}

std::optional<std::size_t> HistorySource::slot_for(std::uint64_t seq) const noexcept {
    if (live_ != nullptr) {
        if (seq < live_->head() || seq >= live_->tail()) {
            return std::nullopt;
        }
        return seq & (live_->capacity() - 1U);
    }
    return frozen_ != nullptr ? frozen_->slot_for(seq) : std::nullopt;
}

bool HistorySource::resident(std::uint64_t seq) const noexcept {
    return find(seq).has_value();
}

} // namespace nexigen::logview
