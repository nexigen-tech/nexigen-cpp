#include "logview_model_test_support.hpp"

void drain_view_rebuilds(LogViewModel& model) {
    for (;;) {
        model.step_filter_rebuilds(1'000'000U);
        bool rebuilding = false;
        for (std::size_t i = 0; i < model.view_count(); ++i) {
            const LogView* view = model.view_at(i);
            rebuilding = rebuilding || (view != nullptr && view->rebuilding());
        }
        if (!rebuilding) {
            return;
        }
    }
}

struct SourceScenario {
    std::unique_ptr<LogViewModel> model{};
    ViewId engine{0};
    ViewId viz{0};
};

std::optional<SourceScenario> make_source_scenario() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return std::nullopt;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    NX_CHECK(model->view_count() == 1U);
    NX_CHECK(model->focused_view() != nullptr);
    NX_CHECK(model->focused_view()->kind() == ViewKind::All);

    for (std::uint64_t i = 0; i < 20; ++i) {
        model->ingest_frame(make_frame(1'000U + i * 10U, i % 2 == 0U ? "Engine" : "Viz",
                                       i % 5 == 0U ? core::LogLevel::Error : core::LogLevel::Info,
                                       i % 5 == 0U ? "needle" : "haystack"),
                            0U);
    }
    const auto engine = model->create_view(ViewKind::Source, "Engine");
    NX_CHECK(engine.has_value());
    const auto viz = model->create_view(ViewKind::Source, "Viz");
    NX_CHECK(viz.has_value());
    if (!engine.has_value() || !viz.has_value()) {
        return std::nullopt;
    }
    drain_view_rebuilds(*model);
    return SourceScenario{std::move(model), *engine, *viz};
}

void assert_source_scope(LogView* engine_view) {
    NX_CHECK(engine_view->kind() == ViewKind::Source);
    NX_CHECK(engine_view->source() == "Engine");
    NX_CHECK(engine_view->display_count() > 0U);
    bool only_engine = true;
    for (std::size_t i = 0; i < engine_view->display_count(); ++i) {
        const auto record = engine_view->history().find(engine_view->display_at(i));
        if (!record.has_value() || !record->is_frame() ||
            record->frame->app_id_text() != "Engine") {
            only_engine = false;
        }
    }
    NX_CHECK(only_engine);
}

void assert_level_filter(LogViewModel* model, LogView* engine_view, LogView* viz_view) {
    const std::size_t viz_visible = viz_view->display_count();
    engine_view->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Error)] =
        false;
    model->begin_filter_rebuild(*engine_view);
    drain_view_rebuilds(*model);
    NX_CHECK(viz_view->display_count() == viz_visible);
    bool no_errors = true;
    for (std::size_t i = 0; i < engine_view->display_count(); ++i) {
        const auto record = engine_view->history().find(engine_view->display_at(i));
        if (record.has_value() && record->is_frame() &&
            record->frame->log_level == core::LogLevel::Error) {
            no_errors = false;
        }
    }
    NX_CHECK(no_errors);
}

void assert_source_mask(LogViewModel* model, LogView* viz_view) {
    // The All view's source mask is local; source views keep their scope.
    LogView* all_view = model->view_at(0);
    NX_CHECK(all_view != nullptr);
    NX_CHECK(all_view->kind() == ViewKind::All);
    if (all_view != nullptr) {
        const std::size_t engine_slot = model->ring().apps().find("Engine");
        NX_CHECK(engine_slot < AppRegistry::capacity);
        const std::size_t all_before = all_view->display_count();
        const std::size_t viz_before = viz_view->display_count();
        all_view->filter().criteria().apps[engine_slot] = false;
        all_view->filter().criteria().app_filter_active = true;
        model->begin_filter_rebuild(*all_view);
        drain_view_rebuilds(*model);
        NX_CHECK(viz_view->display_count() == viz_before);
        NX_CHECK(all_view->display_count() < all_before);
        bool all_engine_hidden = true;
        for (std::size_t i = 0; i < all_view->display_count(); ++i) {
            const auto record = all_view->history().find(all_view->display_at(i));
            if (record.has_value() && record->is_frame() &&
                record->frame->app_id_text() == "Engine") {
                all_engine_hidden = false;
            }
        }
        NX_CHECK(all_engine_hidden);
        all_view->filter().criteria().apps[engine_slot] = true;
        all_view->filter().criteria().app_filter_active = false;
        model->begin_filter_rebuild(*all_view);
        drain_view_rebuilds(*model);
    }
}

void assert_view_local_state(LogViewModel* model, ViewId engine, ViewId viz, LogView* engine_view,
                             LogView* viz_view) {
    const std::uint64_t engine_seq = engine_view->display_at(0);
    engine_view->select_only(engine_seq);
    NX_CHECK(engine_view->is_selected(engine_seq));
    NX_CHECK(!viz_view->is_selected(engine_seq));
    NX_CHECK(engine_view->toggle_bookmark(engine_seq));
    NX_CHECK(!viz_view->is_bookmarked(engine_seq));
    engine_view->time().set_anchor(123'456);
    NX_CHECK(!viz_view->time().anchor_ns.has_value());

    NX_CHECK(ui::shortcuts_allowed(true, false));
    NX_CHECK(!ui::shortcuts_allowed(false, false));
    NX_CHECK(!ui::shortcuts_allowed(true, true));
    model->focus_view(engine);
    NX_CHECK(ui::copy_selected(*model).find("Engine") != std::string::npos);
    viz_view->select_only(viz_view->display_at(0));
    model->focus_view(viz);
    NX_CHECK(ui::copy_selected(*model).find("Viz") != std::string::npos);
    NX_CHECK(engine_view->find().matches().capacity() == 0U);
    NX_CHECK(engine_view->filter().capacity() == model->ring().capacity());
}

void assert_export_lock(LogViewModel* model, ViewId engine, ViewId viz, LogView* engine_view,
                        LogView* viz_view) {
    // Selection is per view, but only one export writer may run.
    NX_CHECK(engine_view->display_count() > 0U);
    NX_CHECK(viz_view->display_count() > 0U);
    engine_view->select_only(engine_view->display_at(0));
    viz_view->select_only(viz_view->display_at(0));
    const std::string export_a = temp_path("view-a.jsonl");
    const std::string export_b = temp_path("view-b.jsonl");
    NX_CHECK(model->start_export(engine, export_a, ExportFormat::Jsonl).has_value());
    NX_CHECK(!model->start_export(viz, export_b, ExportFormat::Jsonl).has_value());
    while (model->exporting()) {
        model->step_export(16U);
    }
    NX_CHECK(model->export_stats().written == 1U);
    NX_CHECK(model->start_export(viz, export_b, ExportFormat::Jsonl).has_value());
    while (model->exporting()) {
        model->step_export(16U);
    }
    NX_CHECK(model->export_stats().written == 1U);
    static_cast<void>(std::remove(export_a.c_str()));
    static_cast<void>(std::remove(export_b.c_str()));
}

void assert_live_clone(LogViewModel* model, ViewId engine, LogView* engine_view) {
    const auto live_clone = model->clone_view(engine, CloneMode::Live, CloneOptions{});
    NX_CHECK(live_clone.has_value());
    if (live_clone.has_value()) {
        LogView* clone = model->view(*live_clone);
        NX_CHECK(clone != nullptr);
        NX_CHECK(clone->live());
        NX_CHECK(!clone->paused());
        if (clone != nullptr) {
            model->ingest_frame(make_frame(99'000U, "Engine", core::LogLevel::Info, "tail"), 0U);
            bool seen = false;
            for (std::size_t i = 0; i < clone->display_count(); ++i) {
                seen = seen || clone->display_at(i) == model->ring().tail() - 1U;
            }
            NX_CHECK(seen);
            NX_CHECK(clone->id() != engine_view->id());
            NX_CHECK(clone->source() == engine_view->source());
        }
    }
}

void assert_view_limits(LogViewModel* model) {
    // Limits: All, source views, and the live clone fill the LIVE budget.
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(
            model->create_view(ViewKind::Source, std::string("S") + std::to_string(i)).has_value());
    }
    NX_CHECK(model->live_view_count() == 8U);
    NX_CHECK(!model->create_view(ViewKind::Source, "Overflow").has_value());
    const std::uint64_t first_slot = model->view_at(1)->id();
    NX_CHECK(model->close_view(first_slot).has_value());
    const std::size_t views_before_rejection = model->view_count();
    const ViewId focus_before_rejection = model->focused_id();
    model->set_view_index_budget(0U);
    NX_CHECK(!model->create_view(ViewKind::Source, "AllocFail").has_value());
    model->set_view_index_budget(static_cast<std::size_t>(-1));
    NX_CHECK(model->view_count() == views_before_rejection);
    NX_CHECK(model->focused_id() == focus_before_rejection);
    NX_CHECK(model->create_view(ViewKind::Source, "Reuse").has_value());
    NX_CHECK(model->live_view_count() == 8U);
}

void assert_view_persistence(LogViewModel* model) {
    const std::size_t default_capacity =
        RecordRing::capacity_for_budget(256ULL * 1024ULL * 1024ULL);
    const std::size_t index_total = LogViewModel::index_bytes_for(default_capacity) * 8U;
    NX_CHECK(index_total >= 32ULL * 1024ULL * 1024ULL);
    NX_CHECK(index_total <= 34ULL * 1024ULL * 1024ULL);

    // Persisted definitions contain only LIVE views and round-trip their data.
    const std::vector<ViewConfig> definitions = model->view_configs();
    NX_CHECK(definitions.size() == 8U);
    const nlohmann::json json = definitions.front();
    ViewConfig restored{};
    from_json(json, restored);
    NX_CHECK(restored.id == definitions.front().id);
    NX_CHECK(restored.title == definitions.front().title);
    NX_CHECK(std::format("{}", restored) == restored.to_string());
}

void suite_views() {
    auto scenario = make_source_scenario();
    if (!scenario.has_value()) {
        return;
    }
    LogViewModel* model = scenario->model.get();
    const ViewId engine = scenario->engine;
    const ViewId viz = scenario->viz;
    LogView* engine_view = model->view(engine);
    LogView* viz_view = model->view(viz);
    NX_CHECK(engine_view != nullptr);
    NX_CHECK(viz_view != nullptr);
    if (engine_view == nullptr || viz_view == nullptr) {
        return;
    }
    assert_source_scope(engine_view);
    assert_level_filter(model, engine_view, viz_view);
    assert_source_mask(model, viz_view);
    assert_view_local_state(model, engine, viz, engine_view, viz_view);
    assert_export_lock(model, engine, viz, engine_view, viz_view);
    assert_live_clone(model, engine, engine_view);
    assert_view_limits(model);
    assert_view_persistence(model);
}

struct PausedScenario {
    std::unique_ptr<LogViewModel> model{};
    ViewId engine{0};
};

std::optional<PausedScenario> make_paused_scenario() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return std::nullopt;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    const std::size_t history_records = (kMaxSnapshotRecordBytes / kSnapshotRecordBytes + 40U) * 3U;
    for (std::uint64_t i = 0; i < history_records; ++i) {
        model->ingest_frame(make_frame(1'000U + i, i % 3 == 0U ? "Engine" : "Viz",
                                       i % 10 == 0U ? core::LogLevel::Error : core::LogLevel::Info,
                                       i % 5 == 0U ? "needle here" : "haystack"),
                            0U);
    }
    model->ingest_gap(RecordKind::TransportGap, 4U, 9'000U);
    const auto engine = model->create_view(ViewKind::Source, "Engine");
    NX_CHECK(engine.has_value());
    if (!engine.has_value()) {
        return std::nullopt;
    }
    drain_view_rebuilds(*model);
    return PausedScenario{std::move(model), *engine};
}

std::uint64_t prepare_paused_source(LogViewModel* model, LogView* source) {
    const std::uint64_t old_seq = model->ring().head();
    source->select_only(old_seq);
    NX_CHECK(source->toggle_bookmark(old_seq));
    source->time().set_anchor(1'000);
    source->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Error)] = false;
    source->filter().criteria().text = "needle";
    model->begin_filter_rebuild(*source);
    drain_view_rebuilds(*model);
    model->begin_find(*source, "needle");
    while (source->find().active()) {
        static_cast<void>(source->find().step(source->filter(), source->history(), 1'000U));
    }
    NX_CHECK(source->find().count() > 0U);
    return old_seq;
}

std::optional<ViewId> assert_paused_clone(LogViewModel* model, ViewId engine,
                                          std::uint64_t old_seq) {
    const auto paused = model->clone_view(engine, CloneMode::Paused, CloneOptions{});
    NX_CHECK(paused.has_value());
    if (!paused.has_value()) {
        return std::nullopt;
    }
    LogView* snapshot = model->view(*paused);
    NX_CHECK(snapshot != nullptr);
    if (snapshot == nullptr) {
        return std::nullopt;
    }
    NX_CHECK(!snapshot->live());
    NX_CHECK(snapshot->paused());
    NX_CHECK(snapshot->frozen() != nullptr);
    NX_CHECK(snapshot->history().size() <= kMaxSnapshotRecordBytes / kSnapshotRecordBytes);
    bool gap_in_snapshot = false;
    bool only_engine = true;
    bool snapshot_has_error = false;
    for (std::size_t i = 0; i < snapshot->history().size(); ++i) {
        const auto record = snapshot->history().find(snapshot->history().seq_at(i));
        if (record.has_value() && !record->is_frame()) {
            gap_in_snapshot = true;
        } else if (record.has_value() && record->frame->app_id_text() != "Engine") {
            only_engine = false;
        }
        if (record.has_value() && record->is_frame() &&
            record->frame->log_level == core::LogLevel::Error) {
            snapshot_has_error = true;
        }
    }
    NX_CHECK(gap_in_snapshot);
    NX_CHECK(only_engine);
    NX_CHECK(snapshot_has_error);
    NX_CHECK(snapshot->find().count() > 0U);
    NX_CHECK(!snapshot->is_selected(old_seq));
    NX_CHECK(!snapshot->is_bookmarked(old_seq));
    NX_CHECK(!snapshot->time().anchor_ns.has_value() || snapshot->contains_stamp(1'000));
    NX_CHECK(snapshot->filter().criteria().text == "needle");
    NX_CHECK(!model->last_clone_status().empty());
    NX_CHECK(model->last_clone_status().find("selection") != std::string::npos);
    NX_CHECK(model->last_clone_status().find("bookmarks") != std::string::npos);
    NX_CHECK(model->last_clone_status().find("t0 cleared") != std::string::npos);
    return *paused;
}

void assert_all_paused(LogViewModel* model) {
    const auto all_paused =
        model->clone_view(model->view_at(0)->id(), CloneMode::Paused, CloneOptions{});
    NX_CHECK(all_paused.has_value());
    if (all_paused.has_value()) {
        const LogView* all_snapshot = model->view(*all_paused);
        NX_CHECK(all_snapshot != nullptr);
        if (all_snapshot != nullptr) {
            bool has_engine = false;
            bool has_viz = false;
            for (std::size_t i = 0; i < all_snapshot->history().size(); ++i) {
                const auto record = all_snapshot->history().find(all_snapshot->history().seq_at(i));
                if (record.has_value() && record->is_frame()) {
                    has_engine = has_engine || record->frame->app_id_text() == "Engine";
                    has_viz = has_viz || record->frame->app_id_text() == "Viz";
                }
            }
            NX_CHECK(has_engine);
            NX_CHECK(has_viz);
            NX_CHECK(all_snapshot->history().size() <=
                     kMaxSnapshotRecordBytes / kSnapshotRecordBytes);
        }
    }
}

void assert_shared_snapshot(LogViewModel* model, ViewId paused) {
    LogView* snapshot = model->view(paused);
    if (snapshot == nullptr) {
        return;
    }
    // A paused clone of a paused view shares the immutable snapshot.
    const auto paused_of_paused = model->clone_view(paused, CloneMode::Paused, CloneOptions{});
    NX_CHECK(paused_of_paused.has_value());
    if (paused_of_paused.has_value()) {
        LogView* shared = model->view(*paused_of_paused);
        NX_CHECK(shared != nullptr);
        NX_CHECK(shared->frozen() == snapshot->frozen());
        NX_CHECK(model->last_clone_status().empty());
    }
}

void assert_paused_limits(LogViewModel* model, ViewId engine) {
    // PAUSED limit is 16 independent views.
    std::size_t paused_count = model->paused_view_count();
    while (paused_count < kMaxPausedViews) {
        const auto extra = model->clone_view(engine, CloneMode::Paused, CloneOptions{});
        NX_CHECK(extra.has_value());
        ++paused_count;
    }
    NX_CHECK(model->paused_view_count() == kMaxPausedViews);
    NX_CHECK(!model->clone_view(engine, CloneMode::Paused, CloneOptions{}).has_value());
    const std::size_t snapshot_limit = kMaxSnapshotRecordBytes / kSnapshotRecordBytes;
    for (std::size_t i = 0; i < model->view_count(); ++i) {
        const LogView* view = model->view_at(i);
        if (view != nullptr && !view->live()) {
            NX_CHECK(view->history().size() <= snapshot_limit);
        }
    }
}

void assert_paused_export(LogViewModel* model, ViewId paused) {
    // A PAUSED export keeps its snapshot alive after the view closes.
    LogView* export_view = model->view(paused);
    if (export_view != nullptr && export_view->display_count() > 0U) {
        export_view->select_only(export_view->display_at(0));
        const std::string path = temp_path("paused-export.jsonl");
        NX_CHECK(model->start_export(paused, path, ExportFormat::Jsonl).has_value());
        NX_CHECK(model->close_view(paused).has_value());
        while (model->exporting()) {
            model->step_export(16U);
        }
        NX_CHECK(model->export_stats().written == 1U);
        static_cast<void>(std::remove(path.c_str()));
    }
}

void suite_paused_views() {
    auto scenario = make_paused_scenario();
    if (!scenario.has_value()) {
        return;
    }
    LogViewModel* model = scenario->model.get();
    const ViewId engine = scenario->engine;
    LogView* source = model->view(engine);
    NX_CHECK(source != nullptr);
    if (source == nullptr) {
        return;
    }
    const std::uint64_t old_seq = prepare_paused_source(model, source);
    const auto paused = assert_paused_clone(model, engine, old_seq);
    if (!paused.has_value()) {
        return;
    }
    assert_all_paused(model);
    assert_shared_snapshot(model, *paused);
    assert_paused_limits(model, engine);
    assert_paused_export(model, *paused);
}

void suite_view_config_defaults() {
    LogViewConfig config;
    config.views_saved = true;
    config.views.clear();
    auto empty_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(empty_result.has_value());
    if (empty_result.has_value()) {
        NX_CHECK((*empty_result)->view_count() == 0U);
        NX_CHECK((*empty_result)->focused_view() == nullptr);
    }

    ViewConfig definition{};
    definition.id = 41U;
    definition.title = "All logs";
    definition.source = "";
    definition.text = "needle";
    definition.levels[static_cast<std::size_t>(core::LogLevel::Debug)] = false;
    definition.timestamp_mode = TimestampMode::SinceBoot;
    definition.delta_mode = DeltaMode::FromAnchor;
    definition.anomaly_threshold_ns = 12'345'678U;
    config.views.push_back(definition);
    auto restored_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(restored_result.has_value());
    if (restored_result.has_value()) {
        LogViewModel& restored = **restored_result;
        NX_CHECK(restored.view_count() == 1U);
        const LogView* view = restored.view(41U);
        NX_CHECK(view != nullptr);
        if (view != nullptr) {
            NX_CHECK(view->id() == 41U);
            NX_CHECK(view->filter().criteria().text == "needle");
            NX_CHECK(
                !view->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Debug)]);
            NX_CHECK(view->timestamp_mode() == TimestampMode::SinceBoot);
            NX_CHECK(view->delta_mode() == DeltaMode::FromAnchor);
            NX_CHECK(view->time().anomaly_threshold_ns == 12'345'678);
        }
    }
}

void suite_snapshot_budget() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    const std::size_t limit = kMaxSnapshotRecordBytes / kSnapshotRecordBytes;
    for (std::uint64_t i = 0; i < limit + 200U; ++i) {
        model->ingest_frame(make_frame(1'000U + i, "Engine", core::LogLevel::Info, "snapshot"), 0U);
    }
    model->ingest_gap(RecordKind::TransportGap, 2U, 99'000U);
    const auto engine = model->create_view(ViewKind::Source, "Engine");
    NX_CHECK(engine.has_value());
    if (!engine.has_value()) {
        return;
    }
    const auto paused = model->clone_view(*engine, CloneMode::Paused, CloneOptions{});
    NX_CHECK(paused.has_value());
    if (!paused.has_value()) {
        return;
    }
    const LogView* snapshot = model->view(*paused);
    NX_CHECK(snapshot != nullptr);
    if (snapshot == nullptr) {
        return;
    }
    NX_CHECK(snapshot->history().size() <= limit);
    NX_CHECK(snapshot->history().size() > limit - 2U);
    NX_CHECK(snapshot->history().tail() == model->ring().tail());
    NX_CHECK(snapshot->history().head() > model->ring().head());
    NX_CHECK((snapshot->history().size() * kSnapshotRecordBytes) <= kMaxSnapshotRecordBytes);
}

void suite_all_reopen() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    model->ingest_frame(make_frame(1'000, "Engine", core::LogLevel::Info, "first"), 0U);
    NX_CHECK(model->view_count() == 1U);
    LogView* all = model->view_at(0);
    NX_CHECK(all != nullptr);
    if (all == nullptr) {
        return;
    }
    const ViewId old_id = all->id();
    all->filter().criteria().apps.fill(false);
    all->filter().criteria().app_filter_active = true;
    NX_CHECK(model->close_view(old_id).has_value());
    NX_CHECK(model->live_view_count() == 0U);
    const auto reopened = model->create_view(ViewKind::All, {});
    NX_CHECK(reopened.has_value());
    if (reopened.has_value()) {
        LogView* view = model->view(*reopened);
        NX_CHECK(view != nullptr);
        if (view != nullptr) {
            NX_CHECK(view->kind() == ViewKind::All);
            NX_CHECK(!view->filter().criteria().app_filter_active);
            bool all_visible = true;
            for (const bool visible : view->filter().criteria().apps) {
                all_visible = all_visible && visible;
            }
            NX_CHECK(all_visible);
        }
    }
}

void suite_clone_options() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    for (std::uint64_t i = 0; i < 30; ++i) {
        model->ingest_frame(make_frame(1'000U + i, "Engine", core::LogLevel::Info,
                                       i % 2 == 0U ? "needle" : "haystack"),
                            0U);
    }
    const auto source_id = model->create_view(ViewKind::Source, "Engine");
    NX_CHECK(source_id.has_value());
    if (!source_id.has_value()) {
        return;
    }
    LogView* source = model->view(*source_id);
    NX_CHECK(source != nullptr);
    if (source == nullptr) {
        return;
    }
    drain_view_rebuilds(*model);
    source->filter().criteria().text = "needle";
    source->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Error)] = false;
    source->timestamp_mode() = TimestampMode::SinceBoot;
    source->delta_mode() = DeltaMode::FromAnchor;
    source->time().anomaly_threshold_ns = 123'000'000;
    NX_CHECK(source->display_count() > 0U);
    if (source->display_count() > 0U) {
        source->select_only(source->display_at(0));
    }
    NX_CHECK(source->toggle_bookmark(model->ring().head()));
    source->time().set_anchor(1'000);
    model->begin_find(*source, "needle");
    while (source->find().active()) {
        static_cast<void>(source->find().step(source->filter(), source->history(), 1'000U));
    }

    CloneOptions none{};
    none.levels = false;
    none.text = false;
    none.timestamp_mode = false;
    none.delta_mode = false;
    none.anomaly_threshold = false;
    none.selection = false;
    none.bookmarks = false;
    none.t0 = false;
    none.find = false;
    const auto clone_id = model->clone_view(*source_id, CloneMode::Live, none);
    NX_CHECK(clone_id.has_value());
    if (!clone_id.has_value()) {
        return;
    }
    const LogView* clone = model->view(*clone_id);
    NX_CHECK(clone != nullptr);
    if (clone == nullptr) {
        return;
    }
    NX_CHECK(clone->source() == source->source());
    NX_CHECK(clone->filter().criteria().text.empty());
    bool levels_default = true;
    for (const bool visible : clone->filter().criteria().levels) {
        levels_default = levels_default && visible;
    }
    NX_CHECK(levels_default);
    NX_CHECK(clone->timestamp_mode() == TimestampMode::Absolute);
    NX_CHECK(clone->delta_mode() == DeltaMode::PreviousVisible);
    NX_CHECK(clone->time().anomaly_threshold_ns ==
             static_cast<std::int64_t>(config.anomaly_threshold_ns));
    NX_CHECK(clone->selected_count() == 0U);
    NX_CHECK(clone->bookmarked_count() == 0U);
    NX_CHECK(!clone->time().anchor_ns.has_value());
    NX_CHECK(clone->find().query().empty());
    NX_CHECK(model->last_clone_status().empty());
}

void suite_navigation_queries() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    for (std::uint64_t i = 0; i < 12; ++i) {
        model->ingest_frame(make_frame(1'000U + i, i % 2 == 0U ? "Engine" : "Viz",
                                       core::LogLevel::Info, i % 3 == 0U ? "needle" : "haystack"),
                            0U);
    }
    const auto source_id = model->create_view(ViewKind::Source, "Engine");
    NX_CHECK(source_id.has_value());
    if (!source_id.has_value()) {
        return;
    }
    drain_view_rebuilds(*model);
    LogView* source = model->view(*source_id);
    NX_CHECK(source != nullptr);
    if (source == nullptr) {
        return;
    }
    NX_CHECK(ui::first_visible_sequence(*source) == source->display_at(0));
    NX_CHECK(ui::last_visible_sequence(*source) ==
             source->display_at(source->display_count() - 1U));
    NX_CHECK(!ui::first_visible_sequence(*source).has_value() == (source->display_count() == 0U));
    NX_CHECK(ui::auto_scroll_active(true, true, false));
    NX_CHECK(!ui::auto_scroll_active(false, true, false));
    NX_CHECK(!ui::auto_scroll_active(true, true, true));
    NX_CHECK(!ui::auto_scroll_active(true, false, false));
    NX_CHECK(ui::manual_scroll_disables_auto_scroll(true, true));
    NX_CHECK(!ui::manual_scroll_disables_auto_scroll(true, false));
    NX_CHECK(!ui::manual_scroll_disables_auto_scroll(false, true));
    NX_CHECK(ui::shortcuts_allowed(true, false));
    NX_CHECK(!ui::shortcuts_allowed(true, true));
    NX_CHECK(!ui::shortcuts_allowed(false, false));

    source->set_paused(true);
    NX_CHECK(ui::first_visible_sequence(*source) == source->display_at(0));
    NX_CHECK(ui::last_visible_sequence(*source) ==
             source->display_at(source->display_count() - 1U));
    source->set_paused(false);

    source->filter().criteria().text = "needle";
    model->begin_filter_rebuild(*source);
    drain_view_rebuilds(*model);
    if (source->display_count() > 0U) {
        NX_CHECK(ui::first_visible_sequence(*source) == source->display_at(0));
        NX_CHECK(ui::last_visible_sequence(*source) ==
                 source->display_at(source->display_count() - 1U));
    }
    source->filter().criteria().text = "absent";
    model->begin_filter_rebuild(*source);
    drain_view_rebuilds(*model);
    NX_CHECK(!ui::first_visible_sequence(*source).has_value());
    NX_CHECK(!ui::last_visible_sequence(*source).has_value());

    const auto snapshot_id = model->clone_view(*source_id, CloneMode::Paused, CloneOptions{});
    NX_CHECK(snapshot_id.has_value());
    if (snapshot_id.has_value()) {
        LogView* snapshot = model->view(*snapshot_id);
        NX_CHECK(snapshot != nullptr);
        if (snapshot != nullptr) {
            if (snapshot->display_count() == 0U) {
                snapshot->filter().criteria().text.clear();
                snapshot->begin_rebuild();
                drain_view_rebuilds(*model);
            }
            if (snapshot->display_count() > 0U) {
                NX_CHECK(ui::first_visible_sequence(*snapshot) == snapshot->display_at(0));
                NX_CHECK(ui::last_visible_sequence(*snapshot) ==
                         snapshot->display_at(snapshot->display_count() - 1U));
            }
        }
    }
}

void suite_navigation_actions() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    for (std::uint64_t i = 0; i < 12; ++i) {
        model->ingest_frame(make_frame(2'000U + i, i % 2 == 0U ? "Engine" : "Viz",
                                       core::LogLevel::Info, i % 3 == 0U ? "needle" : "haystack"),
                            0U);
    }
    NX_CHECK(model->view_count() > 0U);
    if (model->view_count() == 0U) {
        return;
    }
    drain_view_rebuilds(*model);
    LogView* view = model->view_at(0);
    NX_CHECK(view != nullptr);
    if (view == nullptr) {
        return;
    }
    NX_CHECK(view->display_count() > 1U);

    ui::ViewScrollState nav{};
    NX_CHECK(nav.auto_scroll);
    NX_CHECK(!nav.scroll_to.has_value());

    const std::uint64_t selected = view->display_at(1);
    view->select_only(selected);
    NX_CHECK(view->toggle_bookmark(selected));
    const auto record = view->history().find(selected);
    NX_CHECK(record.has_value());
    if (record.has_value()) {
        view->time().set_anchor(static_cast<std::int64_t>(record->frame->timestamp_ns));
    }
    const std::uint64_t bookmarks_before = view->bookmarked_count();
    const auto selected_before = view->last_selected();
    const auto anchor_before = view->time().anchor_ns;
    const auto levels_before = view->filter().criteria().levels;
    view->set_paused(true);

    ui::navigate_first(*view, nav);
    NX_CHECK(nav.scroll_to == ui::first_visible_sequence(*view));
    NX_CHECK(!nav.auto_scroll);
    NX_CHECK(view->last_selected() == selected_before);
    NX_CHECK(view->bookmarked_count() == bookmarks_before);
    NX_CHECK(view->time().anchor_ns == anchor_before);
    NX_CHECK(view->paused());
    NX_CHECK(view->filter().criteria().levels == levels_before);

    nav.scroll_to.reset();
    ui::navigate_last(*view, nav);
    NX_CHECK(nav.scroll_to == ui::last_visible_sequence(*view));
    NX_CHECK(!nav.auto_scroll);

    nav.auto_scroll = true;
    nav.scroll_to.reset();
    ui::navigate_last(*view, nav);
    NX_CHECK(nav.scroll_to == ui::last_visible_sequence(*view));
    NX_CHECK(nav.auto_scroll);

    view->set_paused(false);

    ui::toggle_auto_scroll(*view, nav);
    NX_CHECK(!nav.auto_scroll);
    ui::toggle_auto_scroll(*view, nav);
    NX_CHECK(nav.auto_scroll);
    NX_CHECK(nav.scroll_to == ui::last_visible_sequence(*view));

    view->filter().criteria().text = "needle";
    model->begin_filter_rebuild(*view);
    drain_view_rebuilds(*model);
    NX_CHECK(view->display_count() > 0U);
    NX_CHECK(view->display_count() < 12U);
    nav.scroll_to.reset();
    ui::navigate_first(*view, nav);
    NX_CHECK(nav.scroll_to == ui::first_visible_sequence(*view));
    NX_CHECK(nav.scroll_to == view->display_at(0));

    view->filter().criteria().text = "absent";
    model->begin_filter_rebuild(*view);
    drain_view_rebuilds(*model);
    NX_CHECK(view->display_count() == 0U);
    ui::ViewScrollState empty{};
    empty.auto_scroll = false;
    ui::navigate_first(*view, empty);
    NX_CHECK(!empty.scroll_to.has_value());
    NX_CHECK(!empty.auto_scroll);
    ui::navigate_last(*view, empty);
    NX_CHECK(!empty.scroll_to.has_value());
    NX_CHECK(!empty.auto_scroll);
}

bool parse_cli_ok(std::initializer_list<const char*> tokens, CliOptions* out = nullptr) {
    std::vector<char*> argv;
    argv.reserve(tokens.size() + 1U);
    argv.push_back(const_cast<char*>("nexigen-logview"));
    for (const char* token : tokens) {
        argv.push_back(const_cast<char*>(token));
    }
    const auto parsed = parse_cli(static_cast<int>(argv.size()), argv.data());
    if (!parsed) {
        return false;
    }
    if (out != nullptr) {
        *out = *parsed;
    }
    return true;
}

void suite_cli_parser() {
    CliOptions options;
    NX_CHECK(parse_cli_ok({}, &options));
    NX_CHECK(!options.help);
    NX_CHECK(!options.headless);
    NX_CHECK(!options.offline);
    NX_CHECK(parse_cli_ok({"--help"}, &options));
    NX_CHECK(options.help);
    NX_CHECK(parse_cli_ok({"-h"}, &options));
    NX_CHECK(options.help);
    NX_CHECK(parse_cli_ok({"--headless", "--ui-smoke", "--ui-actions-test", "--ui-input-test",
                           "--ui-view-test", "--ui-focus-test", "--ui-splash-test"},
                          &options));
    NX_CHECK(options.headless);
    NX_CHECK(options.ui_smoke);
    NX_CHECK(options.ui_actions_test);
    NX_CHECK(options.ui_input_test);
    NX_CHECK(options.ui_view_test);
    NX_CHECK(options.ui_focus_test);
    NX_CHECK(options.ui_splash_test);
    NX_CHECK(parse_cli_ok({"--config", "cfg.json", "--service", "Svc", "--offline", "file.jsonl"},
                          &options));
    NX_CHECK(options.config_given);
    NX_CHECK(options.config_path == "cfg.json");
    NX_CHECK(options.service_given);
    NX_CHECK(options.service_name == "Svc");
    NX_CHECK(options.offline);
    NX_CHECK(options.offline_file == "file.jsonl");
    NX_CHECK(parse_cli_ok({"--memory-mb", "64", "--mock", "10", "--soak", "3", "--ui-scale", "2.5",
                           "--max-records", "7"},
                          &options));
    NX_CHECK(options.memory_given);
    NX_CHECK(options.memory_mb == 64U);
    NX_CHECK(options.mock_records == 10U);
    NX_CHECK(options.soak_seconds == 3U);
    NX_CHECK(options.ui_scale == 2.5F);
    NX_CHECK(options.max_records == 7U);
    NX_CHECK(parse_cli_ok({"--memory-mb", "16384"}, &options));
    NX_CHECK(options.memory_mb == 16384U);
    const std::initializer_list<std::initializer_list<const char*>> bad = {
        {"--config"},           {"--service"},
        {"--offline"},          {"--memory-mb"},
        {"--memory-mb", "0"},   {"--memory-mb", "16385"},
        {"--memory-mb", "abc"}, {"--mock"},
        {"--mock", "abc"},      {"--soak"},
        {"--soak", "0"},        {"--ui-scale"},
        {"--ui-scale", "0.4"},  {"--max-records"},
        {"--max-records", "x"}, {"--bogus"},
        {"--offline", ""},      {"--help", "--bogus"},
    };
    for (const auto& tokens : bad) {
        NX_CHECK(!parse_cli_ok(tokens));
    }
}

void suite_creation_and_views() {
    LogViewConfig bad;
    bad.max_memory_mb = 8;
    NX_CHECK(!LogViewModel::create(64ULL * 1024ULL * 1024ULL, bad).has_value());
    LogViewConfig config;
    config.max_memory_mb = 16;
    const auto tiny = LogViewModel::create(1U, config);
    NX_CHECK(tiny.has_value());
    LogViewConfig no_views;
    no_views.max_memory_mb = 16;
    no_views.views_saved = true;
    NX_CHECK(LogViewModel::create(16ULL * 1024ULL * 1024ULL, no_views).has_value());

    LogViewConfig many;
    many.max_memory_mb = 16;
    many.views_saved = true;
    for (int i = 0; i < 9; ++i) {
        ViewConfig definition;
        definition.id = static_cast<std::uint64_t>(static_cast<unsigned>(i) + 1U);
        definition.source = "S" + std::to_string(i);
        many.views.push_back(definition);
    }
    NX_CHECK(LogViewModel::create(16ULL * 1024ULL * 1024ULL, many).has_value());

    LogViewConfig hidden;
    hidden.max_memory_mb = 16;
    hidden.views_saved = true;
    ViewConfig all;
    all.id = 1;
    all.title = "All logs";
    all.hidden_apps.push_back("Hidden");
    hidden.views.push_back(all);
    auto hidden_model = LogViewModel::create(16ULL * 1024ULL * 1024ULL, hidden);
    NX_CHECK(hidden_model.has_value());
    if (hidden_model.has_value()) {
        (*hidden_model)->ingest_frame(make_frame(10, "Hidden", core::LogLevel::Info, "x"), 0);
        const std::size_t slot = (*hidden_model)->ring().apps().find("Hidden");
        NX_CHECK(slot < AppRegistry::capacity);
        if (slot < AppRegistry::capacity) {
            NX_CHECK(!(*hidden_model)->filter().criteria().apps[slot]);
            NX_CHECK((*hidden_model)->filter().criteria().app_filter_active);
        }
    }

    LogViewConfig live_config;
    live_config.max_memory_mb = 32;
    auto created = LogViewModel::create(32ULL * 1024ULL * 1024ULL, live_config);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*created);
    model->ingest_frame(make_frame(100, "Engine", core::LogLevel::Info, "needle"), 0);
    model->ingest_frame(make_frame(200, "Hidden", core::LogLevel::Warning, "needle"), 0);
    drain_view_rebuilds(*model);
    const LogViewModel& const_model = *model;
    NX_CHECK(const_model.view(9999U) == nullptr);
    NX_CHECK(const_model.view_at(9999U) == nullptr);
    NX_CHECK(const_model.view(const_model.focused_id()) != nullptr);
    NX_CHECK(const_model.view_at(0U) != nullptr);
    const ViewId all_id = model->focused_id();
    const auto again = model->create_view(ViewKind::All, {});
    NX_CHECK(again.has_value());
    if (again.has_value()) {
        NX_CHECK(*again == all_id);
    }
    NX_CHECK(!model->create_view(ViewKind::Source, {}).has_value());
    const auto long_view = model->create_view(ViewKind::Source, "LongApplicationName");
    NX_CHECK(long_view.has_value());
    if (long_view.has_value()) {
        const LogView* view = model->view(*long_view);
        NX_CHECK(view != nullptr);
        if (view != nullptr) {
            NX_CHECK(view->source().size() == 16U);
        }
    }
    model->set_view_index_budget(0U);
    NX_CHECK(!model->create_view(ViewKind::Source, "Blocked").has_value());
    NX_CHECK(!model->clone_view(all_id, CloneMode::Live).has_value());
    NX_CHECK(!model->clone_view(all_id, CloneMode::Paused).has_value());
    model->set_view_index_budget(static_cast<std::size_t>(-1));
    while (model->live_view_count() < kMaxLiveViews) {
        static_cast<void>(model->create_view(ViewKind::Source, "Filler"));
    }
    NX_CHECK(!model->clone_view(all_id, CloneMode::Live).has_value());
    const auto paused = model->clone_view(all_id, CloneMode::Paused);
    NX_CHECK(paused.has_value());
    const auto configs = model->view_configs();
    NX_CHECK(!configs.empty());
    NX_CHECK(configs.size() < model->view_count());
    const std::size_t hidden_slot = model->ring().apps().find("Hidden");
    if (hidden_slot < AppRegistry::capacity && model->view(all_id) != nullptr) {
        model->view(all_id)->filter().criteria().apps[hidden_slot] = false;
        const auto saved = model->view_configs();
        bool has_hidden = false;
        for (const auto& definition : saved) {
            has_hidden = has_hidden || !definition.hidden_apps.empty();
        }
        NX_CHECK(has_hidden);
    }
    NX_CHECK(!model->close_view(9999U).has_value());
}

void suite_no_focus_and_tick() {
    LogViewConfig config;
    config.max_memory_mb = 32;
    auto created = LogViewModel::create(32ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*created);
    model->ingest_frame(make_frame(1'000, "Engine", core::LogLevel::Info, "first"), 0);
    static_cast<void>(model->tick(1'000'000'000ULL, 100U));
    model->ingest_frame(make_frame(2'000, "Engine", core::LogLevel::Info, "second"), 0);
    static_cast<void>(model->tick(3'000'000'000ULL, 500U));
    NX_CHECK(model->rate() > 0.0);
    model->ingest_transport_gap(2, 2'500);
    NX_CHECK(model->counters().synthetic >= 1U);
    auto queue = std::make_unique<nexigen::runtime::SpscRingBuffer<IngressRecord, 65536>>();
    IngressRecord gap{};
    gap.kind = RecordKind::TransportGap;
    gap.lost_before = 3;
    gap.frame.timestamp_ns = 2'600;
    NX_CHECK(queue->try_push(gap).has_value());
    NX_CHECK(model->drain(*queue, 0U) == 1U);
    NX_CHECK(model->counters().synthetic >= 2U);
    model->ingest_gap(RecordKind::Frame, 4, 2'700);
    model->ingest_gap(RecordKind::TransportGap, 0, 2'700);

    const ViewId only = model->focused_id();
    NX_CHECK(model->close_view(only).has_value());
    NX_CHECK(model->focused_view() == nullptr);
    NX_CHECK(!model->toggle_bookmark(1U));
    NX_CHECK(!model->next_bookmark(std::nullopt).has_value());
    NX_CHECK(!model->previous_bookmark(std::nullopt).has_value());
    NX_CHECK(!model->next_attention(std::nullopt).has_value());
    NX_CHECK(!model->previous_attention(std::nullopt).has_value());
    model->begin_filter_rebuild();
    model->step_filter_rebuild(10U);
    model->begin_find("x");
    model->step_find(10U);
    NX_CHECK(!model->find_next().has_value());
    NX_CHECK(!model->find_previous().has_value());
    model->set_paused(true);
    model->select_only(1U);
    model->toggle_selection(1U);
    model->select_to(1U);
    model->select_all_visible();
    model->clear_selection();
    NX_CHECK(!model->start_export("unused.jsonl", ExportFormat::Jsonl).has_value());
    model->step_export(10U);
    NX_CHECK(model->export_stats().written == 0U);
}

void suite_filter_find_export_gaps() {
    LogViewConfig config;
    config.max_memory_mb = 32;
    auto created = LogViewModel::create(32ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*created);
    NX_CHECK(!model->next_bookmark(std::nullopt).has_value());
    NX_CHECK(!model->previous_bookmark(std::nullopt).has_value());
    NX_CHECK(!model->next_attention(std::nullopt).has_value());
    NX_CHECK(!model->previous_attention(std::nullopt).has_value());
    model->ingest_frame(make_frame(1'000, "Engine", core::LogLevel::Info, "needle one"), 0);
    model->ingest_frame(make_frame(1'100, "Viz", core::LogLevel::Warning, "needle two"), 0);
    model->ingest_frame(make_frame(1'200, "Engine", core::LogLevel::Error, "haystack"), 0);
    drain_view_rebuilds(*model);
    LogView* view = model->focused_view();
    NX_CHECK(view != nullptr);
    if (view == nullptr) {
        return;
    }
    NX_CHECK(!model->toggle_bookmark(9999U));
    NX_CHECK(!model->next_bookmark(std::nullopt).has_value());
    NX_CHECK(!model->previous_bookmark(std::nullopt).has_value());
    NX_CHECK(model->next_attention(std::nullopt).has_value());
    NX_CHECK(model->previous_attention(std::nullopt).has_value());
    view->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Warning)] = false;
    view->filter().criteria().levels[static_cast<std::size_t>(core::LogLevel::Error)] = false;
    model->begin_filter_rebuild(*view);
    drain_view_rebuilds(*model);
    NX_CHECK(!model->next_attention(std::nullopt).has_value());
    NX_CHECK(!model->previous_attention(std::nullopt).has_value());
    view->filter().criteria().levels.fill(true);
    model->begin_filter_rebuild(*view);
    drain_view_rebuilds(*model);
    model->begin_find("needle");
    NX_CHECK(view->find().active());
    NX_CHECK(!view->find().current().has_value());
    NX_CHECK(!view->find().previous().has_value());
    model->step_finds(100U);
    NX_CHECK(view->find().previous().has_value());
    model->step_find(100U);
    NX_CHECK(model->find_next().has_value());
    NX_CHECK(view->find().current().has_value());
    NX_CHECK(model->find_previous().has_value());
    model->begin_find("absent");
    model->step_finds(100U);
    model->step_finds(100U);
    NX_CHECK(!model->find_next().has_value());
    NX_CHECK(!model->find_previous().has_value());
    NX_CHECK(!to_string(view->find()).empty());
    model->begin_find("needle");
    model->step_find(100U);
    view->find().clear();
    model->step_find(100U);

    const std::uint64_t head = model->ring().head();
    model->select_only(head);
    model->toggle_selection(head + 1U);
    model->select_to(head + 2U);
    model->select_to(9999U);
    model->clear_selection();
    model->select_only(head);
    model->select_to(head + 1U);
    model->select_all_visible();
    model->select_to(head + 2U);
    NX_CHECK(model->selection_anchor().has_value());
    NX_CHECK(view->to_string().find("LogView") != std::string::npos);
    NX_CHECK(to_string(*view) == view->to_string());

    SlotBitset bits;
    bits.init(128);
    NX_CHECK(bits.set(0, true));
    NX_CHECK(bits.set(0, false));
    NX_CHECK(bits.count() == 0U);
    NX_CHECK(!bits.set(200, true));
    NX_CHECK(!bits.test(200));

    FilterCriteria criteria;
    criteria.source = "Engine";
    criteria.text = "needle";
    NX_CHECK(!criteria.to_string().empty());
    FilterIndex::Progress progress{};
    NX_CHECK(progress.ratio() == 1.0);
    progress.active = true;
    NX_CHECK(progress.ratio() == 1.0);
    progress.total = 4;
    progress.scanned = 2;
    NX_CHECK(progress.ratio() == 0.5);
    NX_CHECK(!progress.to_string().empty());
    FilterIndex index;
    index.init(8, model->ring().apps());
    NX_CHECK(!index.to_string().empty());
    NX_CHECK(!to_string(index).empty());
    NX_CHECK(index.visible_at(5) == 0U);
    index.begin_rebuild(view->history());
    while (index.rebuilding()) {
        index.step_rebuild(view->history(), 1U);
    }
    NX_CHECK(index.compact(view->history()) == 0U);
    NX_CHECK(index.stale(view->history()) == 0U);

    const std::string export_path = temp_path("gaps-export.jsonl");
    model->select_only(head);
    model->toggle_selection(head + 1U);
    NX_CHECK(model->start_export(export_path, ExportFormat::Jsonl).has_value());
    NX_CHECK(!model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->step_export(0U);
    while (model->exporting()) {
        model->step_export(1U);
    }
    static_cast<void>(std::remove(export_path.c_str()));

    model->clear_selection();
    NX_CHECK(!model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->select_only(head);
    NX_CHECK(model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->ring().clear();
    model->step_export(10U);
    NX_CHECK(!model->exporting());
    static_cast<void>(std::remove(export_path.c_str()));

    model->ingest_frame(make_frame(1'300, "Engine", core::LogLevel::Info, "after clear"), 0);
    drain_view_rebuilds(*model);
    model->select_only(model->ring().head());
    NX_CHECK(model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->cancel_export();
    NX_CHECK(!model->exporting());
    NX_CHECK(model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->clear_history();
    NX_CHECK(!model->exporting());
    static_cast<void>(std::remove(export_path.c_str()));

    ImportStats stats{};
    NX_CHECK(!model->import_now("/nonexistent/logview.jsonl", stats).has_value());
    NX_CHECK(!model->begin_import("/nonexistent/logview.jsonl", stats).has_value());
    NX_CHECK(model->import_progress() == 1.0);
    const std::string import_path = temp_path("gaps-import.jsonl");
    {
        std::ofstream file(import_path, std::ios::trunc);
        file << "{\"mono_ns\":1000,\"timestamp\":\"2026-01-01T00:00:01.000000000Z\","
                "\"app\":\"Engine\",\"level\":\"info\",\"message\":\"imported\"}\n";
        file << "{\"mono_ns\":2000,\"app\":\"Viz\",\"level\":\"warn\",\"message\":\"second\"}\n";
    }
    ImportStats live_stats{};
    NX_CHECK(model->begin_import(import_path, stats).has_value());
    NX_CHECK(!model->begin_import(import_path, live_stats).has_value());
    NX_CHECK(model->import_progress() >= 0.0);
    model->step_import(1U);
    while (model->importing()) {
        model->step_import(10U);
    }
    NX_CHECK(model->import_progress() == 1.0);
    model->step_import(10U);
    NX_CHECK(model->base_time().utc_offset_ns != 0);
    static_cast<void>(std::remove(import_path.c_str()));

    model->reset_colors();
    NX_CHECK(model->to_string().find("LogViewModel") != std::string::npos);
    NX_CHECK(to_string(*model) == model->to_string());
}
