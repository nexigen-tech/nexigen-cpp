#include "logview_model_test_support.hpp"

void suite_export_import() {
    NX_CHECK(json_escape(std::string_view("a\"b\\c\nd")) == "a\\\"b\\\\c\\u000a d" ||
             json_escape(std::string_view("a\"b\\c\nd")).find("\\u000a") != std::string::npos);
    const std::string path = temp_path("export.jsonl");
    auto ring_result = RecordRing::create(64);
    NX_CHECK(ring_result.has_value());
    if (!ring_result.has_value()) {
        return;
    }
    RecordRing ring = std::move(*ring_result);
    logging::LogFrame frame =
        make_frame(1'000, "App", core::LogLevel::Error, "quote=\" backslash=\\ newline=\n end");
    const std::uint64_t seq = ring.push_frame(frame);
    ExportWriter writer;
    NX_CHECK(writer.start(path, ExportFormat::Jsonl, 1, TimeContext{}).has_value());
    ExportRecord record{};
    record.frame = frame;
    record.seq = seq;
    record.kind = RecordKind::Frame;
    NX_CHECK(writer.try_enqueue(record));
    const ExportStats stats = writer.finish();
    NX_CHECK(stats.written == 1U);
    NX_CHECK(!stats.failed);

    auto imported_ring_result = RecordRing::create(64);
    NX_CHECK(imported_ring_result.has_value());
    if (imported_ring_result.has_value()) {
        RecordRing imported_ring = std::move(*imported_ring_result);
        ImportStats import_stats{};
        NX_CHECK(import_file(path, imported_ring, import_stats).has_value());
        NX_CHECK(import_stats.imported == 1U);
        NX_CHECK(import_stats.malformed == 0U);
        NX_CHECK(imported_ring.size() == 1U);
        if (const auto view = imported_ring.find(imported_ring.head()); view.has_value()) {
            NX_CHECK(view->frame->payload_text() == frame.payload_text());
            NX_CHECK(view->frame->app_id_text() == "App");
            NX_CHECK(view->frame->log_level == core::LogLevel::Error);
        }
    }

    ImportStats plain_stats{};
    NX_CHECK(import_line("2026-01-01 ERROR plain line", ring, plain_stats));
    NX_CHECK(plain_stats.plain == 1U);
    ImportStats malformed_stats{};
    NX_CHECK(!import_line("{not json and no fields}", ring, malformed_stats));
    NX_CHECK(malformed_stats.malformed == 1U);
    ImportStats loose_stats{};
    NX_CHECK(import_line("{\"mono_ns\":10,\"app\":\"A\",\"level\":\"warn\","
                         "\"message\":\"unescaped \"quote\"",
                         ring, loose_stats));
    NX_CHECK(loose_stats.imported == 1U);
    // CSV quoting and TXT output.
    const std::string csv_path = temp_path("export.csv");
    ExportWriter csv_writer;
    NX_CHECK(csv_writer.start(csv_path, ExportFormat::Csv, 1, TimeContext{}).has_value());
    ExportRecord csv_record{};
    csv_record.frame =
        make_frame(2'000, "App", core::LogLevel::Warning, "comma, quote=\" and newline=\n");
    csv_record.seq = 77;
    NX_CHECK(csv_writer.try_enqueue(csv_record));
    static_cast<void>(csv_writer.finish());
    {
        std::ifstream csv_file(csv_path);
        std::string line;
        bool found = false;
        while (std::getline(csv_file, line)) {
            if (line.find("comma") != std::string::npos) {
                found = true;
                NX_CHECK(line.find("\"\"") != std::string::npos);
            }
        }
        NX_CHECK(found);
    }
    const std::string txt_path = temp_path("export.txt");
    ExportWriter txt_writer;
    NX_CHECK(txt_writer.start(txt_path, ExportFormat::Txt, 1, TimeContext{}).has_value());
    NX_CHECK(txt_writer.try_enqueue(csv_record));
    static_cast<void>(txt_writer.finish());
    {
        std::ifstream txt_file(txt_path);
        std::string line;
        std::getline(txt_file, line);
        NX_CHECK(line.find("seq") != std::string::npos);
        std::getline(txt_file, line);
        NX_CHECK(line.find("comma") != std::string::npos);
    }
    ExportWriter cancelled;
    NX_CHECK(cancelled.start(temp_path("cancel.jsonl"), ExportFormat::Jsonl, 1, TimeContext{})
                 .has_value());
    cancelled.cancel();
    const ExportStats cancelled_stats = cancelled.stats();
    NX_CHECK(cancelled_stats.cancelled);
    static_cast<void>(std::remove(csv_path.c_str()));
    static_cast<void>(std::remove(txt_path.c_str()));

    // Mixed boot sessions are surfaced, not silently compared.
    const std::string mixed_path = temp_path("mixed.jsonl");
    {
        std::ofstream file(mixed_path, std::ios::trunc);
        file << "{\"mono_ns\":1,\"boot\":\"aaaaaaaaaaaaaaaa\",\"app\":\"A\","
                "\"level\":\"info\",\"message\":\"one\"}\n";
        file << "{\"mono_ns\":2,\"boot\":\"bbbbbbbbbbbbbbbb\",\"app\":\"A\","
                "\"level\":\"info\",\"message\":\"two\"}\n";
    }
    auto mixed_ring_result = RecordRing::create(64);
    NX_CHECK(mixed_ring_result.has_value());
    if (mixed_ring_result.has_value()) {
        ImportStats mixed_stats{};
        NX_CHECK(import_file(mixed_path, *mixed_ring_result, mixed_stats).has_value());
        NX_CHECK(mixed_stats.mixed_boot);
        NX_CHECK(mixed_stats.imported == 2U);
    }
    static_cast<void>(std::remove(path.c_str()));
    static_cast<void>(std::remove(mixed_path.c_str()));
}

void suite_config() {
    LogViewConfig config;
    config.service_name = "Nexigen/Test/Logview";
    config.max_memory_mb = 384;
    config.timestamp_mode = TimestampMode::SinceBoot;
    config.delta_mode = DeltaMode::FromAnchor;
    config.level_visible[2] = false;
    config.hidden_apps.push_back("Engine");
    config.colors.level(core::LogLevel::Warning).text = Rgba{0.4F, 0.5F, 0.6F, 1.0F};
    const nlohmann::json json = config;
    LogViewConfig restored;
    from_json(json, restored);
    NX_CHECK(restored.service_name == config.service_name);
    NX_CHECK(restored.max_memory_mb == 384U);
    NX_CHECK(restored.timestamp_mode == TimestampMode::SinceBoot);
    NX_CHECK(restored.hidden_apps.size() == 1U);
    NX_CHECK(std::format("{}", restored).find("service=Nexigen/Test/Logview") != std::string::npos);

    ViewConfig view{};
    view.id = 7U;
    view.title = "All logs";
    view.source = "";
    view.levels[static_cast<std::size_t>(core::LogLevel::Debug)] = false;
    view.text = "needle";
    view.timestamp_mode = TimestampMode::RelativeT0;
    view.delta_mode = DeltaMode::FromAnchor;
    view.anomaly_threshold_ns = 42'000'000U;
    view.hidden_apps.push_back("Noisy");
    const nlohmann::json view_json = view;
    ViewConfig view_restored{};
    from_json(view_json, view_restored);
    NX_CHECK(view_restored.id == 7U);
    NX_CHECK(view_restored.title == "All logs");
    NX_CHECK(!view_restored.levels[static_cast<std::size_t>(core::LogLevel::Debug)]);
    NX_CHECK(view_restored.text == "needle");
    NX_CHECK(view_restored.timestamp_mode == TimestampMode::RelativeT0);
    NX_CHECK(view_restored.delta_mode == DeltaMode::FromAnchor);
    NX_CHECK(view_restored.anomaly_threshold_ns == 42'000'000U);
    NX_CHECK(view_restored.hidden_apps.size() == 1U);
    NX_CHECK(std::format("{}", view_restored) == view_restored.to_string());

    const std::string path = temp_path("config.json");
    NX_CHECK(save_config(path, config).has_value());
    LogViewConfig loaded;
    bool warning = true;
    NX_CHECK(load_config(path, loaded, warning).has_value());
    NX_CHECK(!warning);
    NX_CHECK(loaded.max_memory_mb == 384U);
    {
        std::ofstream bad(path, std::ios::trunc);
        bad << "{ definitely not json";
    }
    LogViewConfig corrupt;
    warning = false;
    NX_CHECK(!load_config(path, corrupt, warning).has_value());
    NX_CHECK(warning);
    static_cast<void>(std::remove(path.c_str()));

    LogViewConfig invalid;
    invalid.max_memory_mb = 1;
    NX_CHECK(!invalid.validate().has_value());
    invalid.max_memory_mb = 64;
    NX_CHECK(invalid.validate().has_value());
    NX_CHECK(
        !invalid.capture_thread.set_scheduler(runtime::SchedulingPolicy::Other, 3).has_value());
    NX_CHECK(invalid.validate().has_value());
}

void suite_resource_guard() {
    nexigen::viewer::ResourceGuardConfig config{};
    config.cpu_limit_percent = 50;
    config.entry_windows = 3;
    config.exit_windows = 2;
    nexigen::viewer::ResourceGuard guard(config);
    NX_CHECK(guard.observe(0, 0, 0) == nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.observe(1'000'000'000ULL, 800'000'000ULL, 10) ==
             nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.observe(2'000'000'000ULL, 1'600'000'000ULL, 10) ==
             nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.observe(3'000'000'000ULL, 2'400'000'000ULL, 10) ==
             nexigen::viewer::ResourceMode::Eco);
    NX_CHECK(guard.trigger() == nexigen::viewer::EcoTrigger::Cpu);
    NX_CHECK(guard.frame_interval_seconds() > 0.05);
    NX_CHECK(guard.observe(4'000'000'000ULL, 2'600'000'000ULL, 10) ==
             nexigen::viewer::ResourceMode::Eco);
    NX_CHECK(guard.observe(5'000'000'000ULL, 2'800'000'000ULL, 10) ==
             nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.trigger() == nexigen::viewer::EcoTrigger::None);

    nexigen::viewer::ResourceGuard storm;
    NX_CHECK(storm.observe(0, 0, 0) == nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(storm.observe(1'000'000'000ULL, 0, 200'000) == nexigen::viewer::ResourceMode::Eco);
    NX_CHECK(storm.trigger() == nexigen::viewer::EcoTrigger::Storm);
    NX_CHECK(storm.to_string().find("eco") != std::string::npos);
}

void suite_model() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    config.service_name = "Nexigen/Test/Model";
    config.hidden_apps.push_back("Hidden");
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    model->ingest_frame(make_frame(100, "Engine", core::LogLevel::Info, "first", 2), 5);
    NX_CHECK(model->counters().received == 1U);
    NX_CHECK(model->counters().synthetic == 2U);
    model->ingest_frame(make_frame(200, "Hidden", core::LogLevel::Info, "hidden"), 0);
    const std::size_t hidden_slot = model->ring().apps().find("Hidden");
    NX_CHECK(hidden_slot < AppRegistry::capacity);
    if (hidden_slot < AppRegistry::capacity) {
        NX_CHECK(!model->filter().criteria().apps[hidden_slot]);
    }
    model->set_paused(true);
    NX_CHECK(model->paused());
    const std::size_t paused_display = model->display_count();
    for (std::uint64_t i = 0; i < model->ring().capacity() + 10U; ++i) {
        model->ingest_frame(make_frame(1'000 + i, "Viz", core::LogLevel::Info, "stream"), 0);
    }
    NX_CHECK(model->new_since_pause() > 0U);
    NX_CHECK(model->overwritten_while_paused() > 0U);
    NX_CHECK(model->display_count() <= paused_display);
    model->set_paused(false);
    NX_CHECK(!model->paused());

    const std::uint64_t last = model->ring().tail() - 1U;
    LogView* focused = model->focused_view();
    NX_CHECK(focused != nullptr);
    model->select_only(last);
    NX_CHECK(focused->is_selected(last));
    NX_CHECK(model->toggle_bookmark(last));
    NX_CHECK(model->next_bookmark(std::nullopt).has_value());
    model->select_all_visible();
    NX_CHECK(focused->selected_count() == model->display_count());
    model->clear_selection();
    NX_CHECK(focused->selected_count() == 0U);

    const std::string export_path = temp_path("model-export.jsonl");
    model->select_only(last);
    runtime::CpuSet forbidden;
    NX_CHECK(forbidden.add(1023).has_value());
    runtime::ThreadSpec forbidden_spec;
    forbidden_spec.set_cpus(forbidden);
    model->config().export_thread = forbidden_spec;
    NX_CHECK(!model->start_export(export_path, ExportFormat::Jsonl).has_value());
    model->config().export_thread = runtime::ThreadSpec{};
    NX_CHECK(model->start_export(export_path, ExportFormat::Jsonl).has_value());
    while (model->exporting()) {
        model->step_export(64);
    }
    NX_CHECK(model->export_stats().written == 1U);
    static_cast<void>(std::remove(export_path.c_str()));

    model->ingest_frame(make_frame(2'000, "Warn", core::LogLevel::Warning, "warning"), 0);
    model->ingest_frame(make_frame(2'100, "Err", core::LogLevel::Error, "error"), 0);
    const std::uint64_t warning_seq = model->ring().tail() - 2U;
    model->select_only(warning_seq);
    NX_CHECK(model->toggle_bookmark(warning_seq));
    model->filter().criteria().text = "absent";
    model->begin_filter_rebuild();
    while (model->filter().rebuilding()) {
        model->step_filter_rebuild(1'000U);
    }
    NX_CHECK(focused->is_selected(warning_seq));
    NX_CHECK(focused->is_bookmarked(warning_seq));
    model->filter().criteria().text.clear();
    model->begin_filter_rebuild();
    while (model->filter().rebuilding()) {
        model->step_filter_rebuild(1'000U);
    }
    NX_CHECK(model->next_attention(std::nullopt).has_value());
    NX_CHECK(model->next_attention(warning_seq).has_value());
    NX_CHECK(model->previous_attention(model->ring().tail() - 1U).has_value());
    NX_CHECK(!model->restart_required());
    model->config().timestamp_mode = TimestampMode::SinceBoot;
    model->colors().level(core::LogLevel::Error).text = Rgba{0.2F, 0.3F, 0.4F, 1.0F};
    model->reset_configuration();
    NX_CHECK(model->restart_required());
    NX_CHECK(model->config().service_name == LogViewConfig{}.service_name);
    NX_CHECK(model->config().max_memory_mb == LogViewConfig{}.max_memory_mb);
    NX_CHECK(model->config().timestamp_mode == TimestampMode::Absolute);
    NX_CHECK(model->filter().criteria().text.empty());
    NX_CHECK(model->colors().mode() == ColorMode::Combined);
    NX_CHECK(model->colors().level(core::LogLevel::Error).text.r > 0.5F);

    const std::string long_message(211U, 'Z');
    model->ingest_frame(make_frame(3'000, "Trunc", core::LogLevel::Info, long_message), 0);
    model->select_only(model->ring().tail() - 1U);
    NX_CHECK(ui::selected_payload_truncated(*model));
    NX_CHECK(!ui::copy_selected(*model).empty());
    NX_CHECK(ui::open_requires_confirmation(true, model->ring().size()));
    NX_CHECK(!ui::open_requires_confirmation(false, model->ring().size()));

    const std::string open_path = temp_path("ui-open.jsonl");
    {
        std::ofstream file(open_path, std::ios::trunc);
        file << "{\"mono_ns\":1,\"boot\":\"aaaaaaaaaaaaaaaa\",\"app\":\"Open\","
                "\"level\":\"info\",\"message\":\"opened\"}\n";
    }
    NX_CHECK(ui::open_file(*model, open_path).has_value());
    while (model->importing()) {
        model->step_import(100U);
    }
    NX_CHECK(model->ring().size() == 1U);
    NX_CHECK(model->import_stats().imported == 1U);
    static_cast<void>(std::remove(open_path.c_str()));

    auto overflow_queue =
        std::make_unique<nexigen::runtime::SpscRingBuffer<IngressRecord, 65536>>();
    static_cast<void>(model->drain(*overflow_queue, 7U));
    NX_CHECK(model->counters().synthetic == 1U);
    if (const auto gap = model->ring().find(model->ring().tail() - 1U); gap.has_value()) {
        NX_CHECK(gap->kind == RecordKind::IngressOverflow);
        NX_CHECK(gap->gap_count == 7U);
    }

    model->begin_filter_rebuild();
    while (model->filter().rebuilding()) {
        model->step_filter_rebuild(1'000U);
    }
    model->clear_history();
    NX_CHECK(model->ring().size() == 0U);
    NX_CHECK(model->counters().received == 0U);
}

void suite_scale() {
    auto ring_result = RecordRing::create(524288);
    NX_CHECK(ring_result.has_value());
    if (!ring_result.has_value()) {
        return;
    }
    RecordRing ring = std::move(*ring_result);
    FilterIndex filter;
    filter.init(ring.capacity(), ring.apps());
    const HistorySource source = HistorySource::live(ring);
    const auto begin = std::chrono::steady_clock::now();
    constexpr std::uint64_t count = 500'000;
    for (std::uint64_t i = 0; i < count; ++i) {
        const char* app = (i % 4U) == 0U ? "Bench" : ((i % 4U) == 1U ? "Engine" : "Viz");
        const auto seq = ring.push_frame(make_frame(
            1'000'000 + i * 1'000U, app,
            (i % 1000U) == 0U ? core::LogLevel::Error : core::LogLevel::Info, "scale record"));
        filter.append_if_visible(source, seq);
    }
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin);
    NX_CHECK(filter.visible_count() == count);
    NX_CHECK(ring.size() == count);
    NX_CHECK(ring.find(count / 2U).has_value());
    NX_CHECK(elapsed.count() < 20.0);
    TimeContext time{};
    const auto render_begin = std::chrono::steady_clock::now();
    constexpr std::size_t render_iterations = 200;
    for (std::size_t iteration = 0; iteration < render_iterations; ++iteration) {
        for (std::size_t row = 0; row < 60U; ++row) {
            const auto view = ring.find(filter.visible_at((row * 7919U) % count));
            NX_CHECK(view.has_value());
            if (view.has_value()) {
                const FormattedTime stamp = TimeFormatter::format_timestamp(
                    view->frame->timestamp_ns, TimestampMode::Absolute, time);
                const FormattedTime delta = TimeFormatter::format_delta(view->prev_same_app_ns);
                NX_CHECK(stamp.text[0] != '\0');
                NX_CHECK(delta.text[0] != '\0');
            }
        }
    }
    const auto render_elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - render_begin);
    const double per_frame_ms =
        render_elapsed.count() * 1000.0 / static_cast<double>(render_iterations);
    std::printf("visible-row render model: 60 rows in %.3f ms/frame\n", per_frame_ms);
    NX_CHECK(per_frame_ms < 3.0);
    std::printf("scale: %llu records in %.3f s (%.0f ns/record)\n",
                static_cast<unsigned long long>(count), elapsed.count(),
                elapsed.count() * 1'000'000'000.0 / static_cast<double>(count));
    filter.criteria().text = "scale";
    filter.begin_rebuild(source);
    while (filter.rebuilding()) {
        filter.step_rebuild(source, 20'000U);
    }
    NX_CHECK(filter.visible_count() == count);
}

void suite_allocation() {
    LogViewConfig config;
    config.max_memory_mb = 64;
    auto model_result = LogViewModel::create(64ULL * 1024ULL * 1024ULL, config);
    NX_CHECK(model_result.has_value());
    if (!model_result.has_value()) {
        return;
    }
    std::unique_ptr<LogViewModel> model = std::move(*model_result);
    const logging::LogFrame frame =
        make_frame(1'000, "Alloc", core::LogLevel::Info, "no allocation on ingest");
    const std::size_t ingest_before = mallinfo2().uordblks;
    for (std::uint64_t i = 0; i < 1'000U; ++i) {
        model->ingest_frame(frame, 0);
    }
    const std::size_t ingest_after = mallinfo2().uordblks;
    NX_CHECK(ingest_after <= ingest_before + 4'096U);

    TimeContext time{};
    const std::size_t render_before = mallinfo2().uordblks;
    for (std::size_t iteration = 0; iteration < 200U; ++iteration) {
        for (std::size_t row = 0; row < 60U; ++row) {
            const auto view = model->ring().find(model->ring().head() + row);
            if (!view.has_value()) {
                continue;
            }
            const FormattedTime stamp = TimeFormatter::format_timestamp(
                view->frame->timestamp_ns, TimestampMode::Absolute, time);
            const FormattedTime delta = TimeFormatter::format_delta(view->prev_same_app_ns);
            NX_CHECK(stamp.text[0] != '\0');
            NX_CHECK(delta.text[0] != '\0');
        }
    }
    const std::size_t render_after = mallinfo2().uordblks;
    NX_CHECK(render_after <= render_before + 4'096U);
}

void suite_memory_budget() {
    auto small = RecordRing::create_for_budget(256ULL * 1024ULL * 1024ULL);
    NX_CHECK(small.has_value());
    if (small.has_value()) {
        NX_CHECK(small->capacity() == 524288U);
        NX_CHECK(small->mapped_bytes() + 65536ULL * sizeof(IngressRecord) <=
                 256ULL * 1024ULL * 1024ULL);
    }
    auto large = RecordRing::create_for_budget(384ULL * 1024ULL * 1024ULL);
    NX_CHECK(large.has_value());
    if (large.has_value()) {
        NX_CHECK(large->capacity() == 1048576U);
        NX_CHECK(large->mapped_bytes() + 65536ULL * sizeof(IngressRecord) <=
                 384ULL * 1024ULL * 1024ULL);
    }
}

void suite_import_session() {
    const std::string path = temp_path("session.jsonl");
    {
        std::ofstream file(path, std::ios::trunc);
        for (std::uint64_t i = 0; i < 5000U; ++i) {
            file << "{\"mono_ns\":" << (1000U + i) << ",\"app\":\"Bulk\",\"level\":\"info\","
                 << "\"message\":\"line " << i << "\"}\n";
        }
        file << "{not json without fields}\n";
    }
    auto session = ImportSession::open(path);
    NX_CHECK(session.has_value());
    auto ring = RecordRing::create(8192);
    NX_CHECK(ring.has_value());
    if (session.has_value() && ring.has_value()) {
        ImportStats stats{};
        int steps = 0;
        while (!(*session)->step(*ring, stats, 100U)) {
            ++steps;
            NX_CHECK((*session)->ratio() >= 0.0 && (*session)->ratio() <= 1.0);
            NX_CHECK(steps < 100);
        }
        NX_CHECK(stats.imported == 5000U);
        NX_CHECK(stats.malformed == 1U);
        NX_CHECK((*session)->done());
    }
    static_cast<void>(std::remove(path.c_str()));
}

void suite_thread_spec() {
    cpu_set_t set{};
    if (::sched_getaffinity(0, sizeof(set), &set) == 0) {
        std::vector<std::uint32_t> cpus;
        for (std::uint32_t cpu = 0; cpu < 64U; ++cpu) {
            if (CPU_ISSET(cpu, &set)) {
                cpus.push_back(cpu);
            }
        }
        if (cpus.size() >= 2U) {
            runtime::CpuSet requested;
            NX_CHECK(requested.add(cpus[0]).has_value());
            NX_CHECK(requested.add(cpus[1]).has_value());
            runtime::ThreadSpec spec;
            spec.set_cpus(requested);
            NX_CHECK(spec.set_name("lgview-test").has_value());
            spec.set_apply_mode(runtime::ThreadApplyMode::Required);
            runtime::ThreadApplyReport report{};
            NX_CHECK(runtime::apply_thread_spec_self(spec, report).has_value());
        } else {
            std::printf("thread spec affinity test skipped: fewer than two CPUs\n");
        }
    }
    {
        runtime::CpuSet forbidden;
        NX_CHECK(forbidden.add(1023).has_value());
        runtime::ThreadSpec spec;
        spec.set_cpus(forbidden);
        auto capture = std::make_unique<CaptureThread>("Nexigen/Test/InvalidAffinity", spec);
        NX_CHECK(!capture->start().has_value());
    }
    runtime::ThreadSpec invalid;
    NX_CHECK(!invalid.set_scheduler(runtime::SchedulingPolicy::Other, 4).has_value());
    NX_CHECK(!invalid.set_name("this-name-is-too-long").has_value());
}
