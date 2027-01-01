#include "log_view_model.hpp"

#include <algorithm>
#include <format>

#include "time_formatter.hpp"

namespace nexigen::logview {

void LogViewModel::begin_filter_rebuild() noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        begin_filter_rebuild(*view);
    }
}

void LogViewModel::begin_filter_rebuild(LogView& view) noexcept {
    view.begin_rebuild();
}

void LogViewModel::step_filter_rebuild(std::size_t max_records) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->step_rebuild(max_records);
    }
}

void LogViewModel::step_filter_rebuilds(std::size_t max_records) noexcept {
    std::size_t active = 0;
    for (const auto& view : views_) {
        active += view->rebuilding() ? 1U : 0U;
    }
    if (active == 0U) {
        return;
    }
    const std::size_t per_view = std::max<std::size_t>(1U, max_records / active);
    for (const auto& view : views_) {
        if (view->rebuilding()) {
            view->step_rebuild(per_view);
        }
    }
}

void LogViewModel::begin_find(std::string_view query) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        begin_find(*view, query);
    }
}

void LogViewModel::begin_find(LogView& view, std::string_view query) noexcept {
    view.find().begin(query, view.filter());
}

void LogViewModel::step_find(std::size_t max_records) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        static_cast<void>(view->find().step(view->filter(), view->history(), max_records));
    }
}

void LogViewModel::step_finds(std::size_t max_records) noexcept {
    std::size_t active = 0;
    for (const auto& view : views_) {
        active += view->find().active() ? 1U : 0U;
    }
    if (active == 0U) {
        return;
    }
    const std::size_t per_view = std::max<std::size_t>(1U, max_records / active);
    for (const auto& view : views_) {
        if (view->find().active()) {
            static_cast<void>(view->find().step(view->filter(), view->history(), per_view));
        }
    }
}

std::optional<std::uint64_t> LogViewModel::find_next() noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        const auto seq = view->find().next();
        if (seq.has_value()) {
            view->select_only(*seq);
        }
        return seq;
    }
    return std::nullopt;
}

std::optional<std::uint64_t> LogViewModel::find_previous() noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        const auto seq = view->find().previous();
        if (seq.has_value()) {
            view->select_only(*seq);
        }
        return seq;
    }
    return std::nullopt;
}

void LogViewModel::set_paused(bool paused) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->set_paused(paused);
    }
}

void LogViewModel::select_only(std::uint64_t seq) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->select_only(seq);
    }
}

void LogViewModel::toggle_selection(std::uint64_t seq) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->toggle_selection(seq);
    }
}

void LogViewModel::select_to(std::uint64_t seq) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->select_to(seq);
    }
}

void LogViewModel::select_all_visible() noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->select_all_visible();
    }
}

void LogViewModel::clear_selection() noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        view->clear_selection();
    }
}

void LogViewModel::clear_history() noexcept {
    if (exporting_) {
        cancel_export();
    }
    import_session_.reset();
    importing_ = false;
    ring_.clear();
    for (const auto& view : views_) {
        if (view->live()) {
            view->reset_after_clear();
        }
    }
    received_ = 0;
    synthetic_ = 0;
    rejected_ = 0;
    last_overflow_seen_ = 0;
    ingested_since_tick_ = 0;
    rate_ = 0.0;
    import_stats_ = ImportStats{};
    base_time_.mixed_boot = false;
    base_time_.clear_anchor();
    rate_window_start_ns_ = 0;
}

bool LogViewModel::toggle_bookmark(std::uint64_t seq) noexcept {
    if (LogView* view = focused_view(); view != nullptr) {
        return view->toggle_bookmark(seq);
    }
    return false;
}

std::optional<std::uint64_t>
LogViewModel::next_bookmark(std::optional<std::uint64_t> seq) const noexcept {
    const LogView* view = focused_view();
    return view != nullptr ? view->next_bookmark(seq) : std::nullopt;
}

std::optional<std::uint64_t>
LogViewModel::previous_bookmark(std::optional<std::uint64_t> seq) const noexcept {
    const LogView* view = focused_view();
    return view != nullptr ? view->previous_bookmark(seq) : std::nullopt;
}

std::optional<std::uint64_t>
LogViewModel::next_attention(std::optional<std::uint64_t> seq) const noexcept {
    const LogView* view = focused_view();
    return view != nullptr ? view->next_attention(seq) : std::nullopt;
}

std::optional<std::uint64_t>
LogViewModel::previous_attention(std::optional<std::uint64_t> seq) const noexcept {
    const LogView* view = focused_view();
    return view != nullptr ? view->previous_attention(seq) : std::nullopt;
}
LogViewModel::Counters LogViewModel::counters() const noexcept {
    Counters out{};
    out.received = received_;
    out.synthetic = synthetic_;
    out.evicted = ring_.evictions();
    out.visible = display_count();
    out.total = ring_.size();
    out.rejected = rejected_;
    return out;
}
nexigen::core::Status LogViewModel::start_export(const std::string& path,
                                                 ExportFormat format) noexcept {
    return start_export(focused_id_, path, format);
}

nexigen::core::Status LogViewModel::start_export(ViewId view_id, const std::string& path,
                                                 ExportFormat format) noexcept {
    if (exporting_) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    LogView* source = view(view_id);
    if (source == nullptr) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    export_seqs_.clear();
    for (std::size_t i = 0; i < source->history().size(); ++i) {
        const std::uint64_t seq = source->history().seq_at(i);
        if (source->is_selected(seq)) {
            export_seqs_.push_back(seq);
        }
    }
    if (export_seqs_.empty()) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    const auto started =
        export_.start(path, format, export_seqs_.size(), source->time(), config_.export_thread);
    if (!started) {
        return started;
    }
    exporting_ = true;
    export_cursor_ = 0;
    export_previous_stamp_ = 0;
    export_have_previous_ = false;
    export_history_ = source->history();
    export_frozen_ = source->frozen();
    return {};
}

void LogViewModel::step_export(std::size_t max_records) noexcept {
    if (!exporting_) {
        return;
    }
    const std::size_t chunk = max_records == 0U ? 1U : max_records;
    std::size_t visited = 0;
    while (export_cursor_ < export_seqs_.size() && visited < chunk) {
        const std::uint64_t seq = export_seqs_[export_cursor_];
        const auto view = export_history_.find(seq);
        if (!view.has_value()) {
            export_.record_missing();
            ++export_cursor_;
            ++visited;
            continue;
        }
        ExportRecord record{};
        record.frame = *view->frame;
        record.seq = seq;
        record.kind = view->kind;
        record.previous_app_ns = view->prev_same_app_ns;
        if (view->is_frame()) {
            if (export_have_previous_) {
                record.previous_visible_ns = static_cast<std::int64_t>(view->frame->timestamp_ns) -
                                             static_cast<std::int64_t>(export_previous_stamp_);
            }
            export_previous_stamp_ = view->frame->timestamp_ns;
            export_have_previous_ = true;
        }
        if (!export_.try_enqueue(record)) {
            break;
        }
        ++export_cursor_;
        ++visited;
    }
    if (export_cursor_ >= export_seqs_.size()) {
        static_cast<void>(export_.finish());
        exporting_ = false;
        export_seqs_.clear();
        export_history_ = HistorySource{};
        export_frozen_.reset();
    }
}

void LogViewModel::cancel_export() noexcept {
    if (exporting_) {
        export_.cancel();
        static_cast<void>(export_.finish());
        exporting_ = false;
        export_seqs_.clear();
        export_history_ = HistorySource{};
        export_frozen_.reset();
    }
}

ExportStats LogViewModel::export_stats() const noexcept {
    return export_.stats();
}

nexigen::core::Status LogViewModel::import_now(const std::string& path,
                                               ImportStats& stats) noexcept {
    const auto status = import_file(path, ring_, stats);
    if (!status) {
        return status;
    }
    base_time_.mixed_boot = stats.mixed_boot;
    if (stats.utc_offset_ns.has_value()) {
        base_time_.utc_offset_ns = *stats.utc_offset_ns;
    }
    rebuild_live_views();
    return {};
}

nexigen::core::Status LogViewModel::begin_import(const std::string& path,
                                                 ImportStats& stats) noexcept {
    if (importing_) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    auto session = ImportSession::open(path);
    if (!session) {
        return std::unexpected(session.error());
    }
    import_session_ = std::move(*session);
    import_stats_ = ImportStats{};
    stats = ImportStats{};
    importing_ = true;
    return {};
}

void LogViewModel::step_import(std::size_t max_lines) noexcept {
    if (!importing_ || !import_session_) {
        return;
    }
    if (import_session_->step(ring_, import_stats_, max_lines)) {
        base_time_.mixed_boot = import_stats_.mixed_boot;
        if (import_stats_.utc_offset_ns.has_value()) {
            base_time_.utc_offset_ns = *import_stats_.utc_offset_ns;
        }
        import_session_.reset();
        importing_ = false;
        rebuild_live_views();
    }
}

double LogViewModel::import_progress() const noexcept {
    return import_session_ ? import_session_->ratio() : (importing_ ? 0.0 : 1.0);
}
std::string LogViewModel::to_string() const {
    return std::format("LogViewModel({}, views={}, focused={}, received={}, synthetic={}, "
                       "rate={:.0f})",
                       ring_.to_string(), views_.size(), focused_id_, received_, synthetic_, rate_);
}

std::string to_string(const LogViewModel& model) {
    return model.to_string();
}

} // namespace nexigen::logview
