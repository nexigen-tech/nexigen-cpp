#include "logview_model_test_support.hpp"

void suite_cli_options() {
    CliOptions options{};
    options.ui_scale = 2.0F;
    NX_CHECK(options.to_string().find("scale=2.00") != std::string::npos);
    UiOptions ui{};
    ui.ui_scale = 1.5F;
    NX_CHECK(ui.to_string().find("scale=1.50") != std::string::npos);
}

void suite_vocabulary() {
    check_enum(RecordKind::Frame);
    check_enum(RecordKind::TransportGap);
    check_enum(RecordKind::IngressOverflow);
    check_enum(RecordKind::PublisherDrop);
    check_enum(TimestampMode::Absolute);
    check_enum(TimestampMode::RelativeT0);
    check_enum(DeltaMode::PerApplication);
    check_enum(ColorMode::Criticality);
    check_enum(nexigen::viewer::ResourceMode::Eco);
    check_enum(nexigen::viewer::EcoTrigger::Storm);
    check_enum(ExportFormat::Csv);
    NX_CHECK(is_synthetic(RecordKind::TransportGap));
    NX_CHECK(!is_synthetic(RecordKind::Frame));
}

void suite_app_registry() {
    AppRegistry registry;
    const std::size_t first = registry.observe("Engine", 100);
    NX_CHECK(first < AppRegistry::capacity);
    NX_CHECK(registry.at(first).record_count == 1);
    const std::size_t again = registry.observe("Engine", 250);
    NX_CHECK(again == first);
    NX_CHECK(registry.at(first).record_count == 2);
    NX_CHECK(registry.at(first).last_stamp_ns == 250);
    const std::size_t second = registry.observe("Viz", 300);
    NX_CHECK(second < AppRegistry::capacity);
    NX_CHECK(registry.at(second).color_index != registry.at(first).color_index);
    const std::string long_name = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const std::size_t truncated = registry.observe(long_name, 400);
    NX_CHECK(truncated < AppRegistry::capacity);
    NX_CHECK(registry.at(truncated).text() == std::string_view(long_name).substr(0, 16));
    registry.on_evict(first);
    NX_CHECK(registry.at(first).record_count == 1);
    NX_CHECK(registry.to_string().find("size=3") != std::string::npos);
}

void suite_record_ring() {
    NX_CHECK(RecordRing::capacity_for_budget(256ULL * 1024ULL * 1024ULL) == 524288U);
    NX_CHECK(RecordRing::capacity_for_budget(384ULL * 1024ULL * 1024ULL) == 1048576U);
    NX_CHECK(!RecordRing::create(3).has_value());

    auto ring_result = RecordRing::create(8);
    NX_CHECK(ring_result.has_value());
    if (!ring_result.has_value()) {
        return;
    }
    RecordRing ring = std::move(*ring_result);
    for (std::uint64_t i = 0; i < 10; ++i) {
        ring.push_frame(make_frame(1'000U + i * 10U, "A",
                                   i == 9 ? core::LogLevel::Error : core::LogLevel::Info,
                                   "message"));
    }
    NX_CHECK(ring.head() == 2U);
    NX_CHECK(ring.tail() == 10U);
    NX_CHECK(ring.size() == 8U);
    NX_CHECK(ring.evictions() == 2U);
    NX_CHECK(!ring.find(0U).has_value());
    NX_CHECK(ring.find(2U).has_value());
    NX_CHECK(ring.find(9U)->prev_same_app_ns == 10);
    for (std::uint64_t i = 0; i < 8; ++i) {
        ring.push_frame(make_frame(2'000U + i, "A", core::LogLevel::Info, "more"));
    }
    ring.clear();
    NX_CHECK(ring.size() == 0U);
    NX_CHECK(ring.apps().size() == 0U);

    static auto fail_map = [](std::size_t) -> void* { return nullptr; };
    const auto failed = RecordRing::create(8, fail_map);
    NX_CHECK(!failed.has_value());
    if (!failed.has_value()) {
        NX_CHECK(failed.error() == ErrorCode::SystemError);
    }
}

void suite_filter() {
    auto ring_result = RecordRing::create(32);
    NX_CHECK(ring_result.has_value());
    if (!ring_result.has_value()) {
        return;
    }
    RecordRing ring = std::move(*ring_result);
    FilterIndex filter;
    filter.init(ring.capacity(), ring.apps());
    const HistorySource source = HistorySource::live(ring);
    for (std::uint64_t i = 0; i < 10; ++i) {
        const auto seq = ring.push_frame(
            make_frame(i, "App", i % 2 == 0 ? core::LogLevel::Info : core::LogLevel::Error,
                       i % 2 == 0 ? "even" : "odd"));
        filter.append_if_visible(source, seq);
    }
    NX_CHECK(filter.visible_count() == 10U);
    FilterCriteria criteria{};
    criteria.levels[static_cast<std::size_t>(core::LogLevel::Error)] = false;
    NX_CHECK(criteria.matches(make_frame(0, "App", core::LogLevel::Info, "x"), ring.apps()));
    NX_CHECK(!criteria.matches(make_frame(0, "App", core::LogLevel::Error, "x"), ring.apps()));
    const std::size_t app_slot = ring.apps().find("App");
    NX_CHECK(app_slot < AppRegistry::capacity);
    if (app_slot < AppRegistry::capacity) {
        criteria.apps[app_slot] = false;
        criteria.app_filter_active = true;
        NX_CHECK(!criteria.matches(make_frame(0, "App", core::LogLevel::Info, "x"), ring.apps()));
    }
    filter.criteria().text = "even";
    filter.begin_rebuild(source);
    filter.step_rebuild(source, 3);
    NX_CHECK(filter.rebuilding());
    filter.step_rebuild(source, 100);
    NX_CHECK(!filter.rebuilding());
    NX_CHECK(filter.visible_count() == 5U);
    NX_CHECK(filter.visible_at(0) == 0U);
    const auto appended = ring.push_frame(make_frame(10, "App", core::LogLevel::Info, "even"));
    filter.append_if_visible(source, appended);
    NX_CHECK(filter.visible_count() == 6U);
    filter.clear();
    NX_CHECK(filter.visible_count() == 0U);

    filter.criteria().text.clear();
    filter.begin_rebuild(source);
    filter.step_rebuild(source, 100);
    NX_CHECK(filter.visible_count() == ring.size());
    // Evict while a rebuild is in progress: stale numbers must be skipped.
    filter.criteria().text = "even";
    filter.begin_rebuild(source);
    for (std::uint64_t i = 0; i < 40; ++i) {
        static_cast<void>(ring.push_frame(
            make_frame(100 + i, "App", core::LogLevel::Info, i % 2 == 0 ? "even" : "odd")));
    }
    filter.step_rebuild(source, 100);
    NX_CHECK(!filter.rebuilding());
    for (std::size_t i = 0; i < filter.visible_count(); ++i) {
        NX_CHECK(ring.find(filter.visible_at(i)).has_value());
    }

    // Synthetic gap records obey the same text/level criteria as frames.
    const std::uint64_t gap_seq = ring.push_gap(RecordKind::TransportGap, 3U, 9'000U);
    FilterCriteria gap_criteria{};
    gap_criteria.text = "gap";
    filter.criteria() = gap_criteria;
    filter.begin_rebuild(source);
    filter.step_rebuild(source, 10'000U);
    bool gap_visible = false;
    for (std::size_t i = 0; i < filter.visible_count(); ++i) {
        gap_visible = gap_visible || filter.visible_at(i) == gap_seq;
    }
    NX_CHECK(gap_visible);
    gap_criteria.text = "absent";
    filter.criteria() = gap_criteria;
    filter.begin_rebuild(source);
    filter.step_rebuild(source, 10'000U);
    gap_visible = false;
    for (std::size_t i = 0; i < filter.visible_count(); ++i) {
        gap_visible = gap_visible || filter.visible_at(i) == gap_seq;
    }
    NX_CHECK(!gap_visible);
    gap_criteria.text.clear();
    gap_criteria.levels[static_cast<std::size_t>(core::LogLevel::Warning)] = false;
    filter.criteria() = gap_criteria;
    filter.begin_rebuild(source);
    filter.step_rebuild(source, 10'000U);
    gap_visible = false;
    for (std::size_t i = 0; i < filter.visible_count(); ++i) {
        gap_visible = gap_visible || filter.visible_at(i) == gap_seq;
    }
    NX_CHECK(!gap_visible);
}

void suite_find() {
    auto ring_result = RecordRing::create(64);
    NX_CHECK(ring_result.has_value());
    if (!ring_result.has_value()) {
        return;
    }
    RecordRing ring = std::move(*ring_result);
    FilterIndex filter;
    filter.init(ring.capacity(), ring.apps());
    const HistorySource source = HistorySource::live(ring);
    for (std::uint64_t i = 0; i < 20; ++i) {
        const auto seq = ring.push_frame(
            make_frame(i, "App", core::LogLevel::Info, i % 5 == 0 ? "needle here" : "haystack"));
        filter.append_if_visible(source, seq);
    }
    FindState find;
    find.begin("needle", filter);
    NX_CHECK(find.active());
    find.step(filter, source, 3);
    NX_CHECK(find.active());
    find.step(filter, source, 100);
    NX_CHECK(!find.active());
    NX_CHECK(find.count() == 4U);
    NX_CHECK(find.contains(0U));
    NX_CHECK(!find.contains(1U));
    NX_CHECK(find.next() == 0U);
    NX_CHECK(find.next() == 5U);
    NX_CHECK(find.previous() == 0U);
    NX_CHECK(find.previous() == 15U);
    NX_CHECK(find.to_string().find("matches=4") != std::string::npos);
    find.begin("absent", filter);
    find.step(filter, source, 100);
    NX_CHECK(find.count() == 0U);
    NX_CHECK(!find.next().has_value());
    NX_CHECK(!find.previous().has_value());
}

void suite_time() {
    TimeContext context{};
    context.utc_offset_ns = 1'000'000'000LL;
    FormattedTime absolute =
        TimeFormatter::format_timestamp(5'000'000'000ULL, TimestampMode::Absolute, context);
    NX_CHECK(std::string(absolute.text.data()) == "1970-01-01T00:00:06.000000000Z");
    FormattedTime boot =
        TimeFormatter::format_timestamp(5'000'000'000ULL, TimestampMode::SinceBoot, context);
    NX_CHECK(std::string(boot.text.data()) == "00:00:05.000000000");
    context.set_anchor(5'500'000'000LL);
    FormattedTime relative =
        TimeFormatter::format_timestamp(5'000'000'000ULL, TimestampMode::RelativeT0, context);
    NX_CHECK(relative.negative);
    NX_CHECK(std::string(relative.text.data()) == "-500.000 ms");
    const FormattedTime negative = TimeFormatter::format_delta(-1'500);
    NX_CHECK(negative.negative);
    NX_CHECK(std::string(negative.text.data()) == "-1.500 us");
    NX_CHECK(TimeFormatter::is_anomalous(60'000'000, 50'000'000));
    NX_CHECK(!TimeFormatter::is_anomalous(-40'000'000, 50'000'000));
    context.set_anchor(6'000'000'000LL);
    const FormattedTime replaced =
        TimeFormatter::format_timestamp(5'500'000'000ULL, TimestampMode::RelativeT0, context);
    NX_CHECK(std::string(replaced.text.data()) == "-500.000 ms");
    context.clear_anchor();
    const FormattedTime cleared =
        TimeFormatter::format_timestamp(5'500'000'000ULL, TimestampMode::RelativeT0, context);
    NX_CHECK(std::string(cleared.text.data()) == "-");
    NX_CHECK(TimeFormatter::magnitude(std::numeric_limits<std::int64_t>::min()) > 0U);
}

void suite_time_base() {
    using nexigen::chrono::Timestamp;
    const auto now = Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    const std::string calibrated =
        nexigen::tests::publish_test_time_base("logview-calibrated", 1'000'000'000LL, true);
    NX_CHECK(!calibrated.empty());
    if (!calibrated.empty()) {
        TimeContext context{};
        context.time_base_attached = true;
        const FormattedTime formatted =
            TimeFormatter::format_timestamp(now->nanoseconds(), TimestampMode::Absolute, context);
        char expected[31]{};
        nexigen::chrono::format_utc_iso8601_ns(
            static_cast<std::int64_t>(now->nanoseconds()) + 1'000'000'000LL, expected);
        NX_CHECK(formatted.calibrated);
        NX_CHECK(!formatted.unknown);
        NX_CHECK(std::string(formatted.text.data()) == expected);
    }
    nexigen::tests::detach_test_time_base();

    const std::string uncalibrated =
        nexigen::tests::publish_test_time_base("logview-uncalibrated", 0, false);
    NX_CHECK(!uncalibrated.empty());
    if (!uncalibrated.empty()) {
        TimeContext context{};
        context.time_base_attached = true;
        const FormattedTime formatted =
            TimeFormatter::format_timestamp(now->nanoseconds(), TimestampMode::Absolute, context);
        NX_CHECK(!formatted.calibrated);
        NX_CHECK(formatted.unknown);
        NX_CHECK(std::string(formatted.text.data()) == "no time base");
    }
    nexigen::tests::detach_test_time_base();
}

void suite_colors() {
    ColorManager colors;
    const LevelStyle fatal = colors.level(core::LogLevel::Fatal);
    NX_CHECK(fatal.background.a > 0.5F);
    NX_CHECK(colors.app_color(0).r != colors.app_color(1).r ||
             colors.app_color(0).g != colors.app_color(1).g);
    colors.level(core::LogLevel::Error).text = Rgba{0.1F, 0.2F, 0.3F, 1.0F};
    colors.set_mode(ColorMode::Criticality);
    const nlohmann::json json = colors;
    ColorManager restored;
    from_json(json, restored);
    NX_CHECK(restored.mode() == ColorMode::Criticality);
    NX_CHECK(restored.level(core::LogLevel::Error).text.b > 0.29F);
    restored.reset();
    NX_CHECK(restored.mode() == ColorMode::Combined);
    NX_CHECK(std::format("{}", restored).find("ColorManager") != std::string::npos);
    NX_CHECK(std::format("{}", Rgba{0.5F, 0.25F, 0.125F, 1.0F}).find("Rgba") != std::string::npos);
}

void suite_minimap() {
    Minimap minimap;
    minimap.on_ingest(5, core::LogLevel::Error);
    minimap.on_ingest(6, core::LogLevel::Fatal);
    minimap.on_bookmark(5, true);
    NX_CHECK(minimap.at(5).errors == 1U);
    NX_CHECK(minimap.at(6).fatals == 1U);
    NX_CHECK(minimap.at(5).bookmarks == 1U);
    minimap.on_evict(5, core::LogLevel::Error, true);
    NX_CHECK(minimap.at(5).errors == 0U);
    NX_CHECK(minimap.at(5).bookmarks == 0U);
}
