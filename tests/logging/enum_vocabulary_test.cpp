// Split from logging_test.cpp: nexigen::logging enum and config vocabularies.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

namespace {

// --- enum vocabulary suites (change add-serialization-and-wait-free-logging,
// tasks 2.2/2.3): LogLevel + RotationSchedule from_string / to_json /
// from_json / std::formatter. Cold-path JSON allocations live within the arena.

void test_enum_vocab() {
    // to_string <-> from_string round-trips (all enumerators).
    const LogLevel levels[] = {LogLevel::Verbose, LogLevel::Debug, LogLevel::Info,
                               LogLevel::Warning, LogLevel::Error, LogLevel::Fatal,
                               LogLevel::Off};
    for (const LogLevel lv : levels) {
        LogLevel parsed = LogLevel::Off;
        NX_CHECK(from_string(to_string(lv), parsed));
        NX_CHECK(parsed == lv);
        nlohmann::json j;
        to_json(j, lv);
        NX_CHECK(j.is_string());
        NX_CHECK(j == std::string(to_string(lv)));
        LogLevel back = LogLevel::Verbose;
        from_json(j, back);
        NX_CHECK(back == lv);
    }
    static_assert(to_string(LogLevel::Warning) == "warning"); // pinned spellings
    static_assert([] {
        LogLevel l{};
        return from_string("info", l) && l == LogLevel::Info;
    }());

    // Hostile level inputs: non-string JSON types and unknown names leave the
    // fallback (no throw, no terminate under JSON_NOEXCEPTION).
    for (const nlohmann::json& hostile :
         {nlohmann::json(3), nlohmann::json::array(), nlohmann::json(), nlohmann::json("WARN"),
          nlohmann::json("Unknown")}) {
        LogLevel keep = LogLevel::Info;
        from_json(hostile, keep);
        NX_CHECK(keep == LogLevel::Info);
    }
    LogLevel untouched = LogLevel::Error;
    NX_CHECK(!from_string("warning ", untouched)); // exact spelling only
    NX_CHECK(untouched == LogLevel::Error);

    // std::formatter<LogLevel>: name via "{}", fill/align via string_view rules.
    NX_CHECK(std::format("{}", LogLevel::Warning) == "warning");
    NX_CHECK(std::format("[{:*>8}]", LogLevel::Info) == "[****info]");
    static_assert(std::formattable<const LogLevel&, char>);

    // RotationSchedule vocabulary (task 2.3) — RotationSchedule alias.
    const RotationSchedule kinds[] = {RotationSchedule::None, RotationSchedule::Hourly,
                                      RotationSchedule::Daily, RotationSchedule::Custom};
    for (const RotationSchedule k : kinds) {
        RotationSchedule parsed = RotationSchedule::None;
        // @scenario logging/file-logger#Schedule round-trips through JSON
        NX_CHECK(from_string(to_string(k), parsed));
        NX_CHECK(parsed == k);
        nlohmann::json j;
        to_json(j, k);
        NX_CHECK(j.is_string());
        RotationSchedule back = RotationSchedule::Custom;
        from_json(j, back);
        NX_CHECK(back == k);
    }
    // @scenario logging/file-logger#Schedule formats directly
    NX_CHECK(std::format("rotate={}", RotationSchedule::Daily) == "rotate=daily");
    NX_CHECK(std::format("[{:*>8}]", RotationSchedule::Hourly) == "[**hourly]");
    RotationSchedule keep = RotationSchedule::Hourly;
    from_json(nlohmann::json("weekly"), keep);
    // @scenario logging/file-logger#Invalid schedule JSON is rejected silently
    NX_CHECK(keep == RotationSchedule::Hourly);
    from_json(nlohmann::json(7), keep);
    NX_CHECK(keep == RotationSchedule::Hourly);

    // ShardState vocabulary: the diagnostic mirror of runtime::ShardPool's slot
    // state round-trips through JSON like every other logging enum (ADR 0034).
    const ShardState shard_states[] = {ShardState::Active, ShardState::Draining, ShardState::Free};
    for (const ShardState state : shard_states) {
        ShardState parsed = ShardState::Free;
        NX_CHECK(from_string(to_string(state), parsed));
        NX_CHECK(parsed == state);
        nlohmann::json j;
        to_json(j, state);
        NX_CHECK(j.is_string());
        NX_CHECK(j == std::string(to_string(state)));
        ShardState back = ShardState::Free;
        from_json(j, back);
        NX_CHECK(back == state);
    }
    ShardState shard_keep = ShardState::Active;
    from_json(nlohmann::json("bogus"), shard_keep);
    NX_CHECK(shard_keep == ShardState::Active);

    std::printf("enum_vocab: levels x7 + schedules x4 round-tripped, hostile inputs "
                "silent, formatters verified\n");
}

// --- config vocabulary suite (task 3.3): DroppedStats / ThrottleConfig /
// RotationConfig / FileLogDraft / ConsoleLogger::Config to_string.
void test_config_strings() {
    const ThrottleConfig throttle =
        nexigen::test_support::throttle_config(true, 1000, 1'000'000'000ULL);
    std::string s = throttle.to_string();
    NX_CHECK(s.find("enabled=true") != std::string::npos);
    NX_CHECK(s.find("max_records_per_window=1000") != std::string::npos);
    NX_CHECK(s.find("window_ns=1000000000") != std::string::npos);
    NX_CHECK(to_string(throttle) == s);

    const RotationConfig rotation =
        nexigen::test_support::rotation_config(RotationSchedule::Custom, 42ULL);
    s = rotation.to_string();
    NX_CHECK(s.find("custom") != std::string::npos);
    NX_CHECK(s.find("custom_ns=42") != std::string::npos);
    NX_CHECK(to_string(rotation) == s);

    // Populated FileLogDraft renders every field (Cyrillic app included).
    nexigen::runtime::ThreadSpec worker_spec{};
    NX_CHECK(worker_spec.set_name("config-worker").has_value());
    worker_spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL << 6U));
    FileLogDraft cfg{};
    cfg.app_name = "ХилСимулятор";
    cfg.base_dir = "/var/log/nexigen";
    cfg.file_name = "sim.jsonl";
    cfg.policy.initial_level = LogLevel::Debug;
    cfg.policy.worker_poll_interval_us = 1000U;
    cfg.throttle = throttle;
    cfg.file.rotation = rotation;
    cfg.file.max_file_size_bytes = 8192ULL;
    cfg.worker_thread = worker_spec;
    s = cfg.to_string();
    NX_CHECK(s.find("ХилСимулятор") != std::string::npos);
    NX_CHECK(s.find("/var/log/nexigen") != std::string::npos);
    NX_CHECK(s.find("sim.jsonl") != std::string::npos);
    NX_CHECK(s.find("debug") != std::string::npos);
    NX_CHECK(s.find("max_records_per_window=1000") != std::string::npos);
    NX_CHECK(s.find("max_file_size_bytes=8192") != std::string::npos);
    NX_CHECK(s.find("custom_ns=42") != std::string::npos);
    NX_CHECK(s.find("worker_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(to_string(cfg) == s);
    // @scenario logging/file-logger#Config thread spec round-trips
    NX_CHECK(std::format("{}", cfg) == s);
    FileLogDraft cfg_back{};
    from_json(nlohmann::json(cfg), cfg_back);
    NX_CHECK(cfg_back.app_name == cfg.app_name);
    NX_CHECK(cfg_back.base_dir == cfg.base_dir);
    NX_CHECK(cfg_back.file_name == cfg.file_name);
    NX_CHECK(cfg_back.worker_thread == cfg.worker_thread);
    NX_CHECK(cfg_back.file.rotation.custom_ns == cfg.file.rotation.custom_ns);
    NX_CHECK(cfg_back.throttle.max_records_per_window == cfg.throttle.max_records_per_window);

    const DroppedStats stats{.rate_limited = 7, .buffer_full = 9};
    s = stats.to_string();
    NX_CHECK(s.find("rate_limited=7") != std::string::npos);
    NX_CHECK(s.find("buffer_full=9") != std::string::npos);
    NX_CHECK(s.find("total=16") != std::string::npos);
    NX_CHECK(to_string(stats) == s);

    DroppedStats accumulated{};
    accumulated += stats;
    accumulated += DroppedStats{.rate_limited = 1, .slot_exhausted = 2, .throttled = 3};
    NX_CHECK(accumulated.rate_limited == 8U);
    NX_CHECK(accumulated.buffer_full == 9U);
    NX_CHECK(accumulated.slot_exhausted == 2U);
    NX_CHECK(accumulated.throttled == 3U);
    NX_CHECK(accumulated.total() == 22U);

    ConsoleLogDraft console_cfg{};
    console_cfg.policy.initial_level = LogLevel::Warning;
    console_cfg.policy.worker_poll_interval_us = 4321U;
    console_cfg.worker_thread = worker_spec;
    s = console_cfg.to_string();
    NX_CHECK(s.find("warning") != std::string::npos);
    NX_CHECK(s.find("worker_thread=ThreadSpec(") != std::string::npos);
    // @scenario logging/console-logger#Config dump renders the ceiling
    NX_CHECK(s.find("worker_poll_interval_us=4321") != std::string::npos);
    NX_CHECK(to_string(console_cfg) == s); // ADL friend form
    NX_CHECK(std::format("{}", console_cfg) == s);
    ConsoleLogDraft console_back{};
    from_json(nlohmann::json(console_cfg), console_back);
    NX_CHECK(console_back.policy.initial_level == console_cfg.policy.initial_level);
    NX_CHECK(console_back.worker_thread == console_cfg.worker_thread);

    std::printf("config_strings: throttle/rotation/filelogger/dropped/console-config "
                "dumps render every field\n");
}

/// FileLogDraft diagnostics cover every field, the poll ceiling, the
/// example configuration, anti-spam fields, and the DroppedStats snapshot.
void test_file_config_diagnostics_wave3() {
    FileLogDraft cfg{};
    cfg.app_name = "nexigen-example";
    cfg.base_dir = "/tmp/nexigen-examples-logs";
    cfg.file_name = "ex_file_logger.jsonl";
    cfg.policy.initial_level = LogLevel::Debug;
    cfg.throttle = nexigen::test_support::throttle_config(true, 4096, 1'000'000'000ULL);
    cfg.policy.spam_protection.enable_repeat_suppression = true;
    cfg.policy.spam_protection.repeat_suppression_window_ms = 77U;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 13U;
    cfg.policy.spam_protection.bypass_min_level = LogLevel::Error;
    cfg.file.rotation = nexigen::test_support::rotation_config(RotationSchedule::Hourly, 123ULL);
    cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    cfg.file.max_file_size_bytes = 8192ULL;
    cfg.policy.worker_poll_interval_us = 4321U;

    const std::string dump = cfg.to_string();
    // @scenario logging/file-logger#Config dump renders the ceiling
    NX_CHECK(dump.find("worker_poll_interval_us") != std::string::npos);
    NX_CHECK(dump.find("worker_poll_interval_us=4321") != std::string::npos);

    // @scenario logging/file-logger#Config dump is complete
    NX_CHECK(dump.find("app=nexigen-example") != std::string::npos);
    NX_CHECK(dump.find("base_dir=/tmp/nexigen-examples-logs") != std::string::npos);
    NX_CHECK(dump.find("file_name=ex_file_logger.jsonl") != std::string::npos);
    NX_CHECK(dump.find("level=debug") != std::string::npos);
    NX_CHECK(dump.find("max_file_size_bytes=8192") != std::string::npos);
    NX_CHECK(dump.find("window_ns=1000000000") != std::string::npos);
    NX_CHECK(dump.find("rotation=RotationConfig(kind=hourly") != std::string::npos);
    NX_CHECK(dump.find("worker_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(dump.find("worker_poll_interval_us=4321") != std::string::npos);

    const std::string example_text = std::format("config: {}", cfg.to_string());
    // @scenario logging/file-logger#Configuration is inspectable
    NX_CHECK(example_text.find("nexigen-example") != std::string::npos);
    NX_CHECK(example_text.find("/tmp/nexigen-examples-logs") != std::string::npos);
    NX_CHECK(example_text.find("ex_file_logger.jsonl") != std::string::npos);
    NX_CHECK(example_text.find("level=debug") != std::string::npos);
    NX_CHECK(example_text.find("throttle=ThrottleConfig(enabled=true") != std::string::npos);
    NX_CHECK(example_text.find("rotation=RotationConfig(kind=hourly") != std::string::npos);
    NX_CHECK(example_text.find("worker_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(example_text.find("worker_poll_interval_us=4321") != std::string::npos);

    // @scenario logging/file-logger#File config diagnostics include anti-spam fields
    NX_CHECK(dump.find("spam_protection=SpamProtectionConfig(") != std::string::npos);
    NX_CHECK(dump.find("enable_repeat_suppression=true") != std::string::npos);
    NX_CHECK(dump.find("repeat_suppression_window_ms=77") != std::string::npos);
    NX_CHECK(dump.find("max_messages_per_sec_per_shard=13") != std::string::npos);
    NX_CHECK(dump.find("bypass_min_level=error") != std::string::npos);
    NX_CHECK(std::format("{}", cfg) == dump);

    DroppedStats stats{};
    stats.rate_limited = 3;
    stats.buffer_full = 5;
    stats.slot_exhausted = 7;
    stats.throttled = 11;
    const std::string dropped = stats.to_string();
    // @scenario logging/file-logger#Drop snapshot renders
    NX_CHECK(dropped.find("rate_limited=3") != std::string::npos);
    NX_CHECK(dropped.find("buffer_full=5") != std::string::npos);
    NX_CHECK(dropped.find("slot_exhausted=7") != std::string::npos);
    NX_CHECK(dropped.find("throttled=11") != std::string::npos);
    NX_CHECK(dropped.find("total=26") != std::string::npos);
}

} // namespace

void suite_enum_vocab() {
    run_suite("enum_vocab", test_enum_vocab);
}

void suite_config_strings() {
    run_suite("config_strings", test_config_strings);
    run_suite("file_config_diagnostics", test_file_config_diagnostics_wave3);
}
