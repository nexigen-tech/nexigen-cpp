#include "log_view_model.hpp"

#include <algorithm>

namespace nexigen::logview {

nexigen::core::Result<std::unique_ptr<LogViewModel>>
LogViewModel::create(std::uint64_t budget_bytes, LogViewConfig config) {
    const auto validated = config.validate();
    if (!validated) {
        return std::unexpected(validated.error());
    }
    auto ring = RecordRing::create_for_budget(budget_bytes);
    if (!ring) {
        return std::unexpected(ring.error());
    }
    const bool expect_default_view = !config.views_saved;
    auto model = std::unique_ptr<LogViewModel>(new LogViewModel(std::move(*ring), config));
    if (expect_default_view && model->view_count() == 0U) {
        return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
    }
    return model;
}

LogViewModel::LogViewModel(RecordRing ring, LogViewConfig config)
    : ring_(std::move(ring)), colors_(config.colors), runtime_service_(config.service_name),
      runtime_memory_mb_(config.max_memory_mb), runtime_capture_thread_(config.capture_thread),
      runtime_export_thread_(config.export_thread), config_(std::move(config)) {
    base_time_.anomaly_threshold_ns = static_cast<std::int64_t>(config_.anomaly_threshold_ns);
    guard_ = viewer::ResourceGuard(viewer::ResourceGuardConfig{
        .cpu_limit_percent = config_.cpu_limit_percent,
        .entry_windows = 3,
        .exit_windows = 2,
        .exit_ratio = 0.7,
        .storm_rate = config_.storm_rate,
        .window_ns = 1'000'000'000ULL,
    });
    pending_hidden_ = config_.hidden_apps;
    if (config_.views_saved) {
        for (const ViewConfig& definition : config_.views) {
            if (definition.live) {
                static_cast<void>(restore_view(definition));
            }
        }
    } else {
        static_cast<void>(create_default_all());
    }
    choose_focus();
}

LogView* LogViewModel::focused_view() noexcept {
    for (const auto& view : views_) {
        if (view->id() == focused_id_) {
            return view.get();
        }
    }
    return nullptr;
}

const LogView* LogViewModel::focused_view() const noexcept {
    for (const auto& view : views_) {
        if (view->id() == focused_id_) {
            return view.get();
        }
    }
    return nullptr;
}

void LogViewModel::focus_view(ViewId id) noexcept {
    if (view(id) != nullptr) {
        focused_id_ = id;
    }
}

LogView* LogViewModel::view(ViewId id) noexcept {
    for (const auto& view : views_) {
        if (view->id() == id) {
            return view.get();
        }
    }
    return nullptr;
}

const LogView* LogViewModel::view(ViewId id) const noexcept {
    for (const auto& view : views_) {
        if (view->id() == id) {
            return view.get();
        }
    }
    return nullptr;
}

LogView* LogViewModel::view_at(std::size_t index) noexcept {
    return index < views_.size() ? views_[index].get() : nullptr;
}

const LogView* LogViewModel::view_at(std::size_t index) const noexcept {
    return index < views_.size() ? views_[index].get() : nullptr;
}

std::size_t LogViewModel::live_view_count() const noexcept {
    return static_cast<std::size_t>(
        std::count_if(views_.begin(), views_.end(), [](const auto& view) { return view->live(); }));
}

std::size_t LogViewModel::paused_view_count() const noexcept {
    return views_.size() - live_view_count();
}

ViewDefaults LogViewModel::defaults_for(ViewKind kind, std::string_view source) const noexcept {
    ViewDefaults defaults{};
    defaults.criteria.levels = config_.level_visible;
    defaults.criteria.text = config_.text_filter;
    defaults.criteria.apps.fill(true);
    defaults.criteria.app_filter_active = false;
    if (kind == ViewKind::Source) {
        defaults.criteria.source = std::string(source.substr(0, 16));
    }
    defaults.timestamp_mode = config_.timestamp_mode;
    defaults.delta_mode = config_.delta_mode;
    defaults.anomaly_threshold_ns = config_.anomaly_threshold_ns;
    return defaults;
}

void LogViewModel::choose_focus() noexcept {
    if (view(focused_id_) != nullptr) {
        return;
    }
    focused_id_ = views_.empty() ? 0U : views_.front()->id();
}

nexigen::core::Result<ViewId> LogViewModel::create_default_all() noexcept {
    for (const auto& view : views_) {
        if (view->live() && view->kind() == ViewKind::All) {
            focused_id_ = view->id();
            return view->id();
        }
    }
    return create_view(ViewKind::All, {});
}

nexigen::core::Result<ViewId> LogViewModel::restore_view(const ViewConfig& definition) noexcept {
    if (live_view_count() >= kMaxLiveViews) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    if (!allocation_allowed(ring_.capacity())) {
        return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
    }
    const ViewKind kind = definition.source.empty() ? ViewKind::All : ViewKind::Source;
    ViewDefaults defaults = defaults_for(kind, definition.source);
    defaults.criteria.levels = definition.levels;
    defaults.criteria.text = definition.text;
    defaults.timestamp_mode = definition.timestamp_mode;
    defaults.delta_mode = definition.delta_mode;
    defaults.anomaly_threshold_ns = definition.anomaly_threshold_ns;

    ViewId id = definition.id == 0U ? next_id_ : definition.id;
    if (id >= next_id_) {
        next_id_ = id + 1U;
    }
    const std::string title = definition.title.empty()
                                  ? (definition.source.empty() ? "All logs" : definition.source)
                                  : definition.title;
    auto view = std::make_unique<LogView>();
    view->init_live(id, kind, definition.source.substr(0, 16), title, ring_, ring_.apps(),
                    base_time_, defaults);
    const ViewId created = id;
    views_.push_back(std::move(view));
    focused_id_ = created;
    for (const std::string& hidden : definition.hidden_apps) {
        pending_hidden_.push_back(hidden);
    }
    for (std::size_t slot = 0; slot < AppRegistry::capacity; ++slot) {
        const AppSlot& app = ring_.apps().at(slot);
        if (app.used) {
            apply_pending_hidden(slot);
        }
    }
    return created;
}

nexigen::core::Result<ViewId> LogViewModel::create_view(ViewKind kind, std::string source) {
    if (kind == ViewKind::All) {
        for (const auto& view : views_) {
            if (view->live() && view->kind() == ViewKind::All) {
                focused_id_ = view->id();
                return view->id();
            }
        }
    }
    if (live_view_count() >= kMaxLiveViews) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    if (!allocation_allowed(ring_.capacity())) {
        return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
    }
    if (kind == ViewKind::Source && source.empty()) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    if (source.size() > 16U) {
        source.resize(16);
    }
    const ViewId id = next_id_++;
    const std::string title = kind == ViewKind::All ? "All logs" : source;
    auto view = std::make_unique<LogView>();
    view->init_live(id, kind, source, title, ring_, ring_.apps(), base_time_,
                    defaults_for(kind, source));
    views_.push_back(std::move(view));
    focused_id_ = id;
    return id;
}

nexigen::core::Result<ViewId> LogViewModel::clone_view(ViewId source_id, CloneMode mode,
                                                       const CloneOptions& options) {
    last_clone_status_.clear();
    LogView* source = view(source_id);
    if (source == nullptr) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    if (mode == CloneMode::Live) {
        if (live_view_count() >= kMaxLiveViews) {
            return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
        }
        if (!allocation_allowed(ring_.capacity())) {
            return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
        }
        const ViewId id = next_id_++;
        auto clone = std::make_unique<LogView>();
        clone->init_live(id, source->kind(), source->source(), source->title(), ring_, ring_.apps(),
                         base_time_, defaults_for(source->kind(), source->source()));
        last_clone_status_ = clone->copy_state_from(*source, options).to_string();
        views_.push_back(std::move(clone));
        focused_id_ = id;
        return id;
    }

    if (paused_view_count() >= kMaxPausedViews) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    std::shared_ptr<const FrozenHistory> frozen;
    if (!source->live() && source->frozen() != nullptr) {
        frozen = source->frozen();
    } else {
        frozen = FrozenHistory::capture(ring_, source->source(), source->kind() == ViewKind::All);
    }
    if (frozen == nullptr) {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
    if (!allocation_allowed(frozen->size())) {
        return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
    }
    const ViewId id = next_id_++;
    auto clone = std::make_unique<LogView>();
    clone->init_paused(id, source->kind(), source->source(), source->title(), std::move(frozen),
                       ring_.apps(), base_time_, defaults_for(source->kind(), source->source()));
    last_clone_status_ = clone->copy_state_from(*source, options).to_string();
    views_.push_back(std::move(clone));
    focused_id_ = id;
    return id;
}

nexigen::core::Status LogViewModel::close_view(ViewId id) noexcept {
    const auto it = std::find_if(views_.begin(), views_.end(),
                                 [id](const auto& view) { return view->id() == id; });
    if (it == views_.end()) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    views_.erase(it);
    choose_focus();
    return {};
}
std::vector<ViewConfig> LogViewModel::view_configs() const {
    std::vector<ViewConfig> out;
    for (const auto& view : views_) {
        if (!view->live()) {
            continue;
        }
        ViewConfig definition{};
        definition.id = view->id();
        definition.title = view->title();
        definition.source = view->source();
        definition.live = true;
        definition.levels = view->filter().criteria().levels;
        definition.text = view->filter().criteria().text;
        definition.timestamp_mode = view->timestamp_mode();
        definition.delta_mode = view->delta_mode();
        definition.anomaly_threshold_ns =
            static_cast<std::uint64_t>(view->time().anomaly_threshold_ns);
        if (view->kind() == ViewKind::All) {
            for (std::size_t slot = 0; slot < AppRegistry::capacity; ++slot) {
                const AppSlot& app = ring_.apps().at(slot);
                if (app.used && !view->filter().criteria().apps[slot]) {
                    definition.hidden_apps.emplace_back(app.text());
                }
            }
        }
        out.push_back(std::move(definition));
    }
    return out;
}

void LogViewModel::apply_pending_hidden(std::size_t slot) noexcept {
    if (slot >= AppRegistry::capacity || pending_hidden_.empty()) {
        return;
    }
    const std::string_view name = ring_.apps().at(slot).text();
    for (const std::string& hidden : pending_hidden_) {
        if (name == std::string_view(hidden).substr(0, 16)) {
            for (const auto& view : views_) {
                if (view->live() && view->kind() == ViewKind::All) {
                    view->filter().criteria().apps[slot] = false;
                    view->filter().criteria().app_filter_active = true;
                }
            }
            return;
        }
    }
}

void LogViewModel::notify_eviction(std::uint64_t seq, const RecordView& view) noexcept {
    for (const auto& candidate : views_) {
        if (candidate->live()) {
            candidate->on_evict(seq, view);
        }
    }
}
void LogViewModel::rebuild_live_views() noexcept {
    for (const auto& view : views_) {
        if (view->live()) {
            view->begin_rebuild();
        }
    }
}

void LogViewModel::reset_colors() noexcept {
    colors_.reset();
    ring_.apps().reset_palette();
}

void LogViewModel::reset_configuration() noexcept {
    config_ = LogViewConfig{};
    colors_.reset();
    pending_hidden_.clear();
    base_time_.clear_anchor();
    base_time_.anomaly_threshold_ns = static_cast<std::int64_t>(config_.anomaly_threshold_ns);
    for (const auto& view : views_) {
        view->reset_to_defaults(defaults_for(view->kind(), view->source()));
    }
    rate_ = 0.0;
    ingested_since_tick_ = 0;
    rate_window_start_ns_ = 0;
    guard_ = viewer::ResourceGuard(viewer::ResourceGuardConfig{
        .cpu_limit_percent = config_.cpu_limit_percent,
        .entry_windows = 3,
        .exit_windows = 2,
        .exit_ratio = 0.7,
        .storm_rate = config_.storm_rate,
        .window_ns = 1'000'000'000ULL,
    });
}

bool LogViewModel::restart_required() const noexcept {
    return config_.service_name != runtime_service_ ||
           config_.max_memory_mb != runtime_memory_mb_ ||
           config_.capture_thread != runtime_capture_thread_ ||
           config_.export_thread != runtime_export_thread_;
}

} // namespace nexigen::logview
