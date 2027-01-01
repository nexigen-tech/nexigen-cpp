#include "log_view_model.hpp"

#include <algorithm>

namespace nexigen::logview {

namespace {

/// @brief Copy of a record about to be evicted by the ring.
struct Eviction {
    bool any{false};                    ///< Whether a record is being evicted.
    std::uint64_t seq{0};               ///< Evicted absolute number.
    RecordKind kind{RecordKind::Frame}; ///< Evicted kind.
    nexigen::logging::LogFrame frame{}; ///< Evicted frame copy.
    std::int64_t prev{0};               ///< Delta or gap count.
};

Eviction capture_eviction(const RecordRing& ring) noexcept {
    Eviction out{};
    if (ring.size() < ring.capacity() || ring.size() == 0U) {
        return out;
    }
    out.seq = ring.head();
    const auto view = ring.find(out.seq);
    if (!view.has_value()) {
        return out;
    }
    out.any = true;
    out.kind = view->kind;
    out.frame = *view->frame;
    out.prev =
        view->is_frame() ? view->prev_same_app_ns : static_cast<std::int64_t>(view->gap_count);
    return out;
}

RecordView eviction_view(const Eviction& eviction) noexcept {
    RecordView view{};
    view.seq = eviction.seq;
    view.kind = eviction.kind;
    view.frame = &eviction.frame;
    if (eviction.kind == RecordKind::Frame) {
        view.prev_same_app_ns = eviction.prev;
    } else {
        view.gap_count = static_cast<std::uint64_t>(eviction.prev);
    }
    return view;
}

} // namespace

std::size_t LogViewModel::index_bytes_for(std::size_t slots) noexcept {
    const std::size_t words = (slots + 63U) / 64U;
    return slots * sizeof(std::uint64_t) + 2U * words * sizeof(std::uint64_t);
}

void LogViewModel::push_frame(const nexigen::logging::LogFrame& frame) noexcept {
    const Eviction eviction = capture_eviction(ring_);
    const std::uint64_t seq = ring_.push_frame(frame);
    const std::size_t app_slot = ring_.apps().find(frame.app_id_text());
    apply_pending_hidden(app_slot);
    if (eviction.any) {
        notify_eviction(eviction.seq, eviction_view(eviction));
    }
    for (const auto& view : views_) {
        if (view->live()) {
            view->note_ingest(seq);
            static_cast<void>(view->append_live(seq));
        }
    }
    ++received_;
    ++ingested_since_tick_;
    if ((received_ & 0x3FFULL) == 0ULL) {
        for (const auto& view : views_) {
            if (view->live() &&
                view->filter().stale(view->history()) * 4U > view->filter().visible_count()) {
                static_cast<void>(view->compact());
            }
        }
    }
}

void LogViewModel::push_gap(RecordKind kind, std::uint64_t count,
                            std::uint64_t timestamp_ns) noexcept {
    const Eviction eviction = capture_eviction(ring_);
    const std::uint64_t seq = ring_.push_gap(kind, count, timestamp_ns);
    if (eviction.any) {
        notify_eviction(eviction.seq, eviction_view(eviction));
    }
    for (const auto& view : views_) {
        if (view->live()) {
            view->note_ingest(seq);
            static_cast<void>(view->append_live(seq));
        }
    }
    ++synthetic_;
    ++ingested_since_tick_;
}

void LogViewModel::ingest_frame(const nexigen::logging::LogFrame& frame,
                                std::uint64_t lost_before) noexcept {
    if (lost_before > 0U) {
        push_gap(RecordKind::TransportGap, lost_before, frame.timestamp_ns);
    }
    if (frame.dropped_counter > 0U) {
        push_gap(RecordKind::PublisherDrop, frame.dropped_counter, frame.timestamp_ns);
    }
    push_frame(frame);
}

void LogViewModel::ingest_transport_gap(std::uint64_t count, std::uint64_t timestamp_ns) noexcept {
    if (count > 0U) {
        push_gap(RecordKind::TransportGap, count, timestamp_ns);
    }
}

void LogViewModel::ingest_gap(RecordKind kind, std::uint64_t count,
                              std::uint64_t timestamp_ns) noexcept {
    if (kind != RecordKind::Frame && count > 0U) {
        push_gap(kind, count, timestamp_ns);
    }
}

std::size_t LogViewModel::drain(nexigen::runtime::SpscRingBuffer<IngressRecord, 65536>& queue,
                                std::uint64_t overflow_total) noexcept {
    if (overflow_total > last_overflow_seen_) {
        const std::uint64_t dropped = overflow_total - last_overflow_seen_;
        last_overflow_seen_ = overflow_total;
        std::uint64_t stamp = 0;
        if (ring_.tail() > ring_.head()) {
            if (const auto last = ring_.find(ring_.tail() - 1U); last.has_value()) {
                stamp = last->frame->timestamp_ns;
            }
        }
        push_gap(RecordKind::IngressOverflow, dropped, stamp);
    }
    std::size_t ingested = 0;
    IngressRecord record;
    while (queue.try_pop(record)) {
        if (record.kind == RecordKind::Frame) {
            ingest_frame(record.frame, record.lost_before);
        } else {
            ingest_transport_gap(record.lost_before, record.frame.timestamp_ns);
        }
        ++ingested;
    }
    return ingested;
}
viewer::ResourceMode LogViewModel::tick(std::uint64_t now_ns,
                                        std::uint64_t process_cpu_ns) noexcept {
    if (rate_window_start_ns_ == 0U) {
        rate_window_start_ns_ = now_ns;
    }
    const std::uint64_t elapsed = now_ns - rate_window_start_ns_;
    if (elapsed >= 1'000'000'000ULL) {
        rate_ = static_cast<double>(ingested_since_tick_) * 1'000'000'000.0 /
                static_cast<double>(elapsed);
        rate_window_start_ns_ = now_ns;
        ingested_since_tick_ = 0;
    }
    for (const auto& view : views_) {
        view->sync_time_base(base_time_);
    }
    const viewer::ResourceMode mode =
        guard_.observe(now_ns, process_cpu_ns, static_cast<std::uint64_t>(rate_));
    rate_ = guard_.rate_ewma();
    return mode;
}

} // namespace nexigen::logview
