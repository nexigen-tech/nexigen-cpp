// Split from logging_test.cpp: nexigen::logging JSON formatting and config deserialization.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/logging/com_logger.hpp>

#include <initializer_list>
#include <utility>

#include <nexigen/logging/detail/config_json.hpp>

namespace {

void test_json() {
    alignas(64) static char scratch[nexigen::logging::detail::json_scratch_capacity];

    // Byte-exact golden line (schema AND field order pinned, basename only).
    const std::size_t len = nexigen::logging::detail::format_json_line(
        1'784'850'120'321'841'133LL, true, 9'876'543'210ULL, "0123456789abcdef", LogLevel::Warning,
        "hil", 1'772'393U, "/home/dev/src/app.cpp", 42U, "void drive()", "ok", scratch);
    const std::string_view golden =
        "{\"timestamp\":\"2026-07-23T23:42:00.321841133Z\",\"mono_ns\":9876543210,"
        "\"boot\":\"0123456789abcdef\",\"level\":\"warning\","
        "\"app\":\"hil\",\"thread_id\":1772393,"
        "\"message\":\"[app.cpp:42] (void drive()) ok\"}\n";
    NX_CHECK(len == golden.size());
    NX_CHECK(std::memcmp(scratch, golden.data(), golden.size()) == 0);

    // Escapes: quote, backslash, short control forms, \u00XX for the rest.
    const char evil[] = "q\"bs\\ tab\tnl\nct\x01\x1fx";
    const std::size_t elen = nexigen::logging::detail::format_json_line(
        0LL, true, 1ULL, "0000000000000000", LogLevel::Error, "app", 7U, "f.cpp", 1U, "main", evil,
        scratch);
    NX_CHECK(elen > 0);
    scratch[elen] = '\0';
    const std::string_view line(scratch, elen);
    NX_CHECK(line.find("q\\\"bs\\\\") != std::string_view::npos);
    NX_CHECK(line.find("tab\\t") != std::string_view::npos);
    NX_CHECK(line.find("nl\\n") != std::string_view::npos);
    NX_CHECK(line.find("ct\\u0001\\u001f") != std::string_view::npos);
    NX_CHECK(line.find('x') != std::string_view::npos);

    // Cyrillic UTF-8 passes through as raw bytes (no \u rewriting).
    const std::string_view ru = "Привет, мир";
    const std::size_t rlen = nexigen::logging::detail::format_json_line(
        0LL, true, 2ULL, "0000000000000000", LogLevel::Info, "app", 1U, "t.cpp", 2U, "main", ru,
        scratch);
    NX_CHECK(rlen > 0);
    scratch[rlen] = '\0';
    NX_CHECK(std::strstr(scratch, "Привет, мир") != nullptr);

    // An uncalibrated instant keeps mono_ns/boot and emits no fabricated UTC.
    const std::size_t ulen = nexigen::logging::detail::format_json_line(
        0LL, false, 42ULL, "0123456789abcdef", LogLevel::Info, "app", 1U, "t.cpp", 2U, "main", "m",
        scratch);
    NX_CHECK(ulen > 0);
    scratch[ulen] = '\0';
    const std::string_view uline(scratch, ulen);
    NX_CHECK(uline.find("\"timestamp\":null") != std::string_view::npos);
    NX_CHECK(uline.find("\"mono_ns\":42") != std::string_view::npos);
    NX_CHECK(uline.find("\"boot\":\"0123456789abcdef\"") != std::string_view::npos);

    // Overflow guard: a monstrous function name cannot half-write a line.
    alignas(64) static char huge_fn[6000];
    static_assert(sizeof huge_fn > 0);
    std::memset(huge_fn, 'x', sizeof huge_fn - 1);
    huge_fn[sizeof huge_fn - 1] = '\0';
    const std::size_t over = nexigen::logging::detail::format_json_line(
        0LL, true, 1ULL, "0000000000000000", LogLevel::Info, "app", 1U, "t.cpp", 2U,
        std::string_view(huge_fn, sizeof huge_fn - 1), "m", scratch);
    NX_CHECK(over == 0);

    // The JSON line renderer is allocation-free on the steady-state path.
    const std::size_t before = ::mallinfo2().uordblks;
    for (int i = 0; i < 2'000; ++i) {
        const std::size_t n = nexigen::logging::detail::format_json_line(
            1'784'850'120'321'841'133LL, true, static_cast<std::uint64_t>(i), "0123456789abcdef",
            LogLevel::Info, "app", 1U, "t.cpp", 2U, "main", "message", scratch);
        NX_CHECK(n > 0U);
    }
    NX_CHECK(::mallinfo2().uordblks == before);

    // FixedWriter unit: rejects writes that would exceed the small buffer.
    char small_[64];
    nexigen::logging::detail::FixedWriter w(small_, sizeof small_);
    NX_CHECK(w.append_sv(std::string_view(small_, 0))); // empty ok
    NX_CHECK(!w.append_sv(std::string_view(huge_fn, 100)));
    NX_CHECK(!w.ok());
    NX_CHECK(w.size() == 0); // nothing partial-written
}

// --- legacy file-line reader (spec logging/file-logger "Legacy lines remain
// readable"): a line without mono_ns/boot is still accepted on timestamp alone.
struct ParsedLogLine {
    std::string timestamp; ///< Timestamp text the reader relies on.
    bool has_mono = false; ///< Current-schema marker.
    bool has_boot = false; ///< Current-schema marker.
};

[[nodiscard]] bool read_log_line(std::string_view line, ParsedLogLine& out) {
    const nlohmann::json doc = nlohmann::json::parse(line, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return false;
    }
    const auto timestamp = doc.find("timestamp");
    if (timestamp == doc.end() || !timestamp->is_string()) {
        return false;
    }
    out.timestamp = timestamp->get<std::string>();
    out.has_mono = doc.contains("mono_ns");
    out.has_boot = doc.contains("boot");
    return true;
}

void test_legacy_log_line_reader() {
    constexpr std::string_view legacy =
        R"({"timestamp":"2026-07-23T23:42:00.321841133Z","level":"warning","app":"hil","thread_id":1,"message":"[app.cpp:42] (void drive()) bus 3"})";
    ParsedLogLine parsed{};
    // @scenario logging/file-logger#Legacy lines remain readable
    NX_CHECK(read_log_line(legacy, parsed));
    NX_CHECK(!parsed.has_mono);
    NX_CHECK(!parsed.has_boot);
    NX_CHECK(parsed.timestamp == "2026-07-23T23:42:00.321841133Z");

    // A current-schema line still parses through the same reader.
    constexpr std::string_view current =
        R"({"timestamp":"2026-07-23T23:42:00.321841133Z","mono_ns":9876543210,"boot":"0123456789abcdef","level":"info","app":"app","thread_id":2,"message":"m"})";
    ParsedLogLine current_parsed{};
    NX_CHECK(read_log_line(current, current_parsed));
    NX_CHECK(current_parsed.has_mono);
    NX_CHECK(current_parsed.has_boot);
    NX_CHECK(current_parsed.timestamp == parsed.timestamp);
}

// --- affinity suite (task 5.3 / spec logging/file-logger core affinity).

// --- JSON field-reader rejections (change refactor-logging-json-deserialization):
// malformed per-field inputs are silently ignored or abort the whole object
// without touching the caller's configuration, matching the JSON_NOEXCEPTION
// contract.
void test_logging_json_rejections() {
    // SpamProtectionConfig: wrong-shape / non-object rejects atomically.
    {
        const SpamProtectionConfig cfg = SpamProtectionConfig{}
                                             .with_enable_repeat_suppression(false)
                                             .with_repeat_suppression_window_ms(7U)
                                             .with_max_messages_per_sec_per_shard(13U)
                                             .with_bypass_min_level(LogLevel::Error);
        NX_CHECK(!SpamProtectionConfig::from_json(nlohmann::json(42)).has_value());
        NX_CHECK(!SpamProtectionConfig::from_json(
                      nlohmann::json{{"enable_repeat_suppression", 1},
                                     {"repeat_suppression_window_ms", "x"},
                                     {"max_messages_per_sec_per_shard", nlohmann::json::array()},
                                     {"bypass_min_level", false}})
                      .has_value());
        // A valid document parses into the mapped values.
        const auto valid = SpamProtectionConfig::from_json(
            nlohmann::json{{"enable_repeat_suppression", true}, {"bypass_min_level", "fatal"}});
        NX_CHECK(valid.has_value());
        if (valid) {
            NX_CHECK(valid->enable_repeat_suppression() == true);
            NX_CHECK(valid->bypass_min_level() == LogLevel::Fatal);
        }
        NX_CHECK(cfg.enable_repeat_suppression() == false);
        NX_CHECK(cfg.repeat_suppression_window_ms() == 7U);
        NX_CHECK(cfg.max_messages_per_sec_per_shard() == 13U);
        NX_CHECK(cfg.bypass_min_level() == LogLevel::Error);
    }

    // LoggerOptions: non-object and wrong-typed keys are ignored field-wise.
    {
        const auto array_parsed = LoggerOptions::from_json(nlohmann::json::array());
        NX_CHECK(array_parsed.has_value());
        if (array_parsed) {
            NX_CHECK(array_parsed->initial_log_level() == LogLevel::Info);
            NX_CHECK(array_parsed->spsc_ring_buffer_capacity() == 128U);
        }
        const auto malformed =
            LoggerOptions::from_json(nlohmann::json{{"log_root_directory", 5},
                                                    {"initial_log_level", true},
                                                    {"max_file_size_bytes", "x"},
                                                    {"spsc_ring_buffer_capacity", "x"},
                                                    {"message_capacity", "x"},
                                                    {"max_producer_threads", "x"},
                                                    {"core_mask", "x"},
                                                    {"flush_cpu_affinity", "x"},
                                                    {"worker_poll_interval_us", "x"},
                                                    {"spam_protection", "no"}});
        NX_CHECK(malformed.has_value());
        if (malformed) {
            NX_CHECK(malformed->initial_log_level() == LogLevel::Info);
            NX_CHECK(malformed->spsc_ring_buffer_capacity() == 128U);
            NX_CHECK(malformed->message_capacity() == 128U);
            NX_CHECK(malformed->max_producer_threads() == 32U);
            NX_CHECK(malformed->worker_poll_interval_us() == 1000U);
        }
        // Valid pieces still apply; file-sink keys are not part of LoggerOptions.
        const auto valid =
            LoggerOptions::from_json(nlohmann::json{{"initial_log_level", "warning"}});
        NX_CHECK(valid.has_value() && valid->initial_log_level() == LogLevel::Warning);
    }

    // FileLogDraft: any malformed known field aborts and leaves `out` unchanged.
    {
        FileLogDraft cfg{};
        cfg.app_name = "sentinel-app";
        cfg.base_dir = "sentinel-base";
        cfg.file_name = "sentinel.jsonl";
        cfg.policy.initial_level = LogLevel::Warning;
        cfg.throttle.enabled = true;
        cfg.throttle.max_records_per_window = 5ULL;
        cfg.throttle.window_ns = 99ULL;
        cfg.file.rotation.kind = RotationSchedule::Daily;
        cfg.file.rotation.custom_ns = 77ULL;
        cfg.file.max_file_size_bytes = 555ULL;
        cfg.policy.worker_poll_interval_us = 88U;
        nexigen::runtime::CpuSet configured_cpus{};
        NX_CHECK(configured_cpus.add(0).has_value());
        cfg.worker_thread.set_cpus(configured_cpus);

        const auto unchanged = cfg;

        // Top-level string fields with wrong types.
        from_json(nlohmann::json{{"app_name", 7}}, cfg);
        NX_CHECK(cfg.app_name == unchanged.app_name);
        from_json(nlohmann::json{{"base_dir", true}}, cfg);
        NX_CHECK(cfg.base_dir == unchanged.base_dir);
        from_json(nlohmann::json{{"file_name", nullptr}}, cfg);
        NX_CHECK(cfg.file_name == unchanged.file_name);

        // Invalid enum name.
        from_json(nlohmann::json{{"initial_level", "chatty"}}, cfg);
        NX_CHECK(cfg.policy.initial_level == unchanged.policy.initial_level);

        // Throttle: non-object or bad inner type.
        from_json(nlohmann::json{{"throttle", "yes"}}, cfg);
        NX_CHECK(cfg.throttle.enabled == unchanged.throttle.enabled);
        from_json(nlohmann::json{{"throttle", {{"enabled", "yes"}}}}, cfg);
        NX_CHECK(cfg.throttle.enabled == unchanged.throttle.enabled);

        // Rotation: non-object or bad kind.
        from_json(nlohmann::json{{"rotation", 1}}, cfg);
        NX_CHECK(cfg.file.rotation.kind == unchanged.file.rotation.kind);
        from_json(nlohmann::json{{"rotation", {{"kind", 7}}}}, cfg);
        NX_CHECK(cfg.file.rotation.kind == unchanged.file.rotation.kind);

        // CPU-set parse failure.
        from_json(nlohmann::json{{"background_cpus", {1, 1}}}, cfg);
        NX_CHECK(cfg.worker_thread == unchanged.worker_thread);

        // Unsigned fields with wrong type or range overflow.
        from_json(nlohmann::json{{"max_file_size_bytes", "x"}}, cfg);
        NX_CHECK(cfg.file.max_file_size_bytes == unchanged.file.max_file_size_bytes);
        from_json(nlohmann::json{{"worker_poll_interval_us", 0x1'0000'0000ULL}}, cfg);
        NX_CHECK(cfg.policy.worker_poll_interval_us == unchanged.policy.worker_poll_interval_us);

        // Non-object document is ignored.
        from_json(nlohmann::json(3), cfg);
        NX_CHECK(cfg.app_name == unchanged.app_name);

        // A fully valid document actually updates.
        from_json(nlohmann::json{{"app_name", "real"},
                                 {"base_dir", "/real"},
                                 {"file_name", "real.jsonl"},
                                 {"initial_level", "debug"},
                                 {"max_file_size_bytes", 1024ULL},
                                 {"worker_poll_interval_us", 2000ULL}},
                  cfg);
        NX_CHECK(cfg.app_name == "real");
        NX_CHECK(cfg.base_dir == "/real");
        NX_CHECK(cfg.file_name == "real.jsonl");
        NX_CHECK(cfg.policy.initial_level == LogLevel::Debug);
        NX_CHECK(cfg.file.max_file_size_bytes == 1024ULL);
        NX_CHECK(cfg.policy.worker_poll_interval_us == 2000U);
    }

    // ConsoleLogDraft: malformed fields abort without touching `out`.
    {
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Warning;
        cfg.policy.worker_poll_interval_us = 55U;
        NX_CHECK(cfg.worker_thread.cpus().empty());

        from_json(nlohmann::json{{"initial_level", 7}}, cfg);
        NX_CHECK(cfg.policy.initial_level == LogLevel::Warning);
        from_json(nlohmann::json{{"background_cpus", {1, 1}}}, cfg);
        NX_CHECK(cfg.worker_thread.cpus().empty());
        from_json(nlohmann::json{{"worker_poll_interval_us", 0x1'0000'0000ULL}}, cfg);
        NX_CHECK(cfg.policy.worker_poll_interval_us == 55U);

        from_json(nlohmann::json{{"initial_level", "error"}, {"worker_poll_interval_us", 123ULL}},
                  cfg);
        NX_CHECK(cfg.policy.initial_level == LogLevel::Error);
        NX_CHECK(cfg.policy.worker_poll_interval_us == 123U);
    }

    std::printf("logging_json_rejections: malformed from_json inputs rejected cleanly\n");
}

// --- Shared sink-config JSON dialect (change harden-logging-config-and-console).

/// Assert that every document in `cases` leaves `cfg` byte-identical.
///
/// The comparison goes through each config's ADL `to_json`, so the check covers
/// every member (including nested policies) without hand-written equality.
template <class Config>
void expect_rejected_documents(
    Config& cfg, std::initializer_list<std::pair<const char*, nlohmann::json>> cases) {
    for (const auto& [label, document] : cases) {
        nlohmann::json before;
        to_json(before, cfg);
        from_json(document, cfg);
        nlohmann::json after;
        to_json(after, cfg);
        if (before != after) {
            std::printf("strict dialect: '%s' partially applied\n", label);
        }
        NX_CHECK(before == after);
    }
}

/// Assert that a valid document round-trips and that unknown keys are ignored.
template <class Config> void expect_valid_round_trip(const Config& cfg) {
    nlohmann::json document;
    to_json(document, cfg);
    Config parsed{};
    from_json(document, parsed);
    nlohmann::json recovered;
    to_json(recovered, parsed);
    NX_CHECK(document == recovered);

    nlohmann::json extended = document;
    extended["unknown_top_level"] = nlohmann::json{{"ignored", true}};
    extended["another_unknown"] = 42;
    Config with_unknown{};
    from_json(extended, with_unknown);
    nlohmann::json recovered_unknown;
    to_json(recovered_unknown, with_unknown);
    NX_CHECK(document == recovered_unknown);
}

void test_dropped_stats_json() {
    DroppedStats stats{};
    stats.rate_limited = 1;
    stats.buffer_full = 2;
    stats.slot_exhausted = 3;
    stats.throttled = 4;

    nlohmann::json document;
    to_json(document, stats);
    // @scenario logging/logger-concept#DroppedStats formats and serializes every cause
    NX_CHECK(document["rate_limited"] == 1U);
    NX_CHECK(document["buffer_full"] == 2U);
    NX_CHECK(document["slot_exhausted"] == 3U);
    NX_CHECK(document["throttled"] == 4U);
    NX_CHECK(document["total"] == 10U);

    DroppedStats restored{};
    from_json(document, restored);
    NX_CHECK(restored.rate_limited == 1U);
    NX_CHECK(restored.buffer_full == 2U);
    NX_CHECK(restored.slot_exhausted == 3U);
    NX_CHECK(restored.throttled == 4U);
    NX_CHECK(restored.total() == 10U);

    NX_CHECK(to_string(stats) == stats.to_string());
    NX_CHECK(std::format("{}", stats) == stats.to_string());

    // Hostile input leaves the target unchanged.
    DroppedStats untouched{};
    untouched.throttled = 7;
    from_json(nlohmann::json{{"rate_limited", "lots"}, {"throttled", "many"}}, untouched);
    NX_CHECK(untouched.rate_limited == 0U);
    NX_CHECK(untouched.throttled == 7U);

    std::printf("dropped_stats_json: four causes, total, formatter and JSON round-trip\n");
}

// @scenario logging/config-api#JSON roundtrip and validation stay stable
// @scenario logging/config-api#Logger-config JSON keys stay compatible

void test_config_json_strict_dialect() {
    // --- FileLogDraft: every nested policy rejects the whole document.
    {
        FileLogDraft file{};
        file.app_name = "dialect-app";
        file.base_dir = "/tmp/dialect";
        file.file_name = "dialect.jsonl";
        file.policy.initial_level = LogLevel::Debug;
        file.throttle.enabled = true;
        file.throttle.max_records_per_window = 5ULL;
        file.throttle.window_ns = 99ULL;
        file.policy.spam_protection.enable_repeat_suppression = true;
        file.policy.spam_protection.repeat_suppression_window_ms = 7U;
        file.policy.spam_protection.max_messages_per_sec_per_shard = 13U;
        file.policy.spam_protection.bypass_min_level = LogLevel::Error;
        file.file.rotation.kind = RotationSchedule::Custom;
        file.file.rotation.custom_ns = 77ULL;
        file.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b1010ULL));
        file.file.max_file_size_bytes = 555ULL;
        file.file.max_files = 7U;
        file.file.max_total_bytes = 123'456ULL;
        NX_CHECK(file.worker_thread.set_name("file-json").has_value());
        file.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b0011ULL));
        NX_CHECK(file.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 3)
                     .has_value());
        file.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        file.policy.worker_poll_interval_us = 88U;
        const nlohmann::json file_canonical = file;
        NX_CHECK(!file_canonical.contains("background_cpus"));
        NX_CHECK(file_canonical.contains("worker_thread"));

        // @scenario logging/config-json#Malformed scalar rejects the document
        // @scenario logging/config-json#Malformed nested object rejects the document
        // @scenario logging/config-json#Malformed worker spec rejects the config
        // @scenario logging/config-json#Malformed retention fields reject the config
        // @scenario logging/file-logger#Malformed retention values reject the config
        expect_rejected_documents(
            file,
            {
                {"scalar type", nlohmann::json{{"max_file_size_bytes", "x"}}},
                {"scalar overflow", nlohmann::json{{"worker_poll_interval_us", 4'294'967'296ULL}}},
                {"scalar enum", nlohmann::json{{"initial_level", "chatty"}}},
                {"scalar string", nlohmann::json{{"app_name", 7}}},
                {"nested throttle type",
                 nlohmann::json{{"throttle", "yes"}, {"app_name", "should-not-apply"}}},
                {"nested throttle field", nlohmann::json{{"throttle", {{"enabled", "yes"}}},
                                                         {"base_dir", "/should-not-apply"}}},
                {"nested rotation type",
                 nlohmann::json{{"rotation", 1}, {"file_name", "should-not-apply.jsonl"}}},
                {"nested rotation field",
                 nlohmann::json{{"rotation", {{"custom_ns", "x"}}}, {"initial_level", "fatal"}}},
                {"nested rotation enum", nlohmann::json{{"rotation", {{"kind", "weekly"}}},
                                                        {"max_file_size_bytes", 123'456ULL}}},
                {"nested spam type",
                 nlohmann::json{{"spam_protection", "no"}, {"worker_poll_interval_us", 1'234ULL}}},
                {"nested spam field",
                 nlohmann::json{{"spam_protection", {{"max_messages_per_sec_per_shard", -1}}},
                                {"app_name", "should-not-apply"}}},
                {"nested spam enum",
                 nlohmann::json{{"spam_protection", {{"bypass_min_level", "chatty"}}},
                                {"base_dir", "/should-not-apply"}}},
                {"nested cpus type",
                 nlohmann::json{{"background_cpus", 5}, {"file_name", "should-not-apply.jsonl"}}},
                {"nested cpus field",
                 nlohmann::json{{"background_cpus", {1, 1}}, {"initial_level", "fatal"}}},
                {"nested cpus string",
                 nlohmann::json{{"background_cpus", "bad"}, {"max_file_size_bytes", 123'456ULL}}},
                {"retention max_files type",
                 nlohmann::json{{"max_files", "x"}, {"app_name", "should-not-apply"}}},
                {"retention max_files negative",
                 nlohmann::json{{"max_files", -1}, {"base_dir", "/should-not-apply"}}},
                {"retention max_files overflow",
                 nlohmann::json{{"max_files", 4'294'967'296ULL}, {"file_name", "x.jsonl"}}},
                {"retention max_total type",
                 nlohmann::json{{"max_total_bytes", "x"}, {"app_name", "should-not-apply"}}},
                {"retention max_total negative",
                 nlohmann::json{{"max_total_bytes", -1}, {"base_dir", "/should-not-apply"}}},
                {"retention max_total fraction",
                 nlohmann::json{{"max_total_bytes", 1.5}, {"initial_level", "error"}}},
                {"worker type",
                 nlohmann::json{{"worker_thread", "bad"}, {"app_name", "should-not-apply"}}},
                {"worker name type", nlohmann::json{{"worker_thread", {{"name", 7}}},
                                                    {"base_dir", "/should-not-apply"}}},
                {"worker cpu duplicate",
                 nlohmann::json{{"worker_thread", {{"cpus", {1, 1}}}}, {"initial_level", "error"}}},
                {"worker mode invalid", nlohmann::json{{"worker_thread", {{"mode", "sometimes"}}},
                                                       {"app_name", "should-not-apply"}}},
                {"worker policy invalid",
                 nlohmann::json{{"worker_thread", {{"policy", "bogus"}, {"priority", 1}}},
                                {"file_name", "x.jsonl"}}},
                {"worker priority invalid",
                 nlohmann::json{{"worker_thread", {{"policy", "fifo"}, {"priority", 0}}},
                                {"initial_level", "error"}}},
                {"non-object", nlohmann::json(3)},
                {"non-object array", nlohmann::json::array()},
            });
        // @scenario logging/file-logger#File config JSON round-trips the policy
        expect_valid_round_trip(file);
    }

    // --- ConsoleLogDraft: same contract for its smaller surface.
    {
        ConsoleLogDraft console{};
        console.policy.initial_level = LogLevel::Warning;
        console.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
        console.policy.worker_poll_interval_us = 44U;
        console.policy.spam_protection.enable_repeat_suppression = true;
        console.policy.spam_protection.bypass_min_level = LogLevel::Warning;
        NX_CHECK(console.worker_thread.set_name("console-json").has_value());
        console.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
        console.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
        const nlohmann::json console_canonical = console;
        NX_CHECK(!console_canonical.contains("background_cpus"));
        NX_CHECK(console_canonical.contains("worker_thread"));

        expect_rejected_documents(
            console,
            {
                {"level type",
                 nlohmann::json{{"initial_level", 7}, {"worker_poll_interval_us", 999ULL}}},
                {"level name",
                 nlohmann::json{{"initial_level", "chatty"}, {"worker_poll_interval_us", 999ULL}}},
                {"cpus type",
                 nlohmann::json{{"background_cpus", "bad"}, {"initial_level", "error"}}},
                {"cpus field",
                 nlohmann::json{{"background_cpus", {1, 1}}, {"worker_poll_interval_us", 999ULL}}},
                {"poll type",
                 nlohmann::json{{"worker_poll_interval_us", "x"}, {"initial_level", "error"}}},
                {"poll overflow", nlohmann::json{{"worker_poll_interval_us", 4'294'967'296ULL},
                                                 {"initial_level", "error"}}},
                {"spam type", nlohmann::json{{"spam_protection", 5}, {"initial_level", "error"}}},
                {"spam field",
                 nlohmann::json{{"spam_protection", {{"repeat_suppression_window_ms", "x"}}},
                                {"worker_poll_interval_us", 999ULL}}},
                {"worker type", nlohmann::json{{"worker_thread", 5}, {"initial_level", "error"}}},
                {"worker name type", nlohmann::json{{"worker_thread", {{"name", false}}},
                                                    {"worker_poll_interval_us", 999ULL}}},
                {"worker cpu duplicate",
                 nlohmann::json{{"worker_thread", {{"cpus", {1, 1}}}}, {"initial_level", "error"}}},
                {"worker mode invalid", nlohmann::json{{"worker_thread", {{"mode", "always"}}},
                                                       {"worker_poll_interval_us", 999ULL}}},
                {"worker scheduler invalid",
                 nlohmann::json{{"worker_thread", {{"policy", "rr"}, {"priority", 100}}},
                                {"initial_level", "error"}}},
                {"non-object", nlohmann::json(3)},
            });
        expect_valid_round_trip(console);
    }

    // --- ComLogDraft: scalar fields are strict too (no silent default).
    {
        ComLogDraft ice{};
        ice.service_name = "Nexigen/Test/Dialect";
        ice.app_id = *AppId::create("DIAL");
        ice.max_subscribers = 4U;
        ice.history_size = 4U;
        ice.policy.initial_level = LogLevel::Warning;
        ice.throttle.enabled = true;
        ice.throttle.max_records_per_window = 3ULL;
        ice.throttle.window_ns = 11ULL;
        ice.policy.spam_protection.bypass_min_level = LogLevel::Error;
        ice.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
        ice.policy.worker_poll_interval_us = 33U;
        const nlohmann::json ice_canonical = ice;
        NX_CHECK(!ice_canonical.contains("background_cpus"));
        NX_CHECK(ice_canonical.contains("worker_thread"));
        {
            ComLogDraft legacy{};
            from_json(nlohmann::json{{"background_cpus", nlohmann::json::array({2U})}}, legacy);
            NX_CHECK(legacy.worker_thread.cpus() ==
                     nexigen::runtime::CpuSet::from_core_mask(1ULL << 2U));
        }

        expect_rejected_documents(
            ice,
            {
                {"service type", nlohmann::json{{"service_name", 7}, {"max_subscribers", 2U}}},
                {"app type", nlohmann::json{{"app_id", false}, {"history_size", 2U}}},
                {"app invalid", nlohmann::json{{"app_id", "bad code!"}, {"history_size", 2U}}},
                {"max type",
                 nlohmann::json{{"max_subscribers", "4"}, {"service_name", "should-not-apply"}}},
                {"history overflow",
                 nlohmann::json{{"history_size", 4'294'967'296ULL}, {"initial_level", "error"}}},
                {"level name",
                 nlohmann::json{{"initial_level", "chatty"}, {"worker_poll_interval_us", 999ULL}}},
                {"throttle field",
                 nlohmann::json{{"throttle", {{"window_ns", -1}}}, {"initial_level", "error"}}},
                {"spam enum", nlohmann::json{{"spam_protection", {{"bypass_min_level", "chatty"}}},
                                             {"service_name", "should-not-apply"}}},
                {"worker field",
                 nlohmann::json{{"background_cpus", {1, 1}}, {"initial_level", "error"}}},
                {"poll overflow", nlohmann::json{{"worker_poll_interval_us", 4'294'967'296ULL},
                                                 {"initial_level", "error"}}},
                {"non-object", nlohmann::json("nope")},
            });
        expect_valid_round_trip(ice);
    }

    // --- ComLogDraft validation branches and JSON rejection.
    {
        EnvGuard run_env{"NEXIGEN_RUN_ID"};
        run_env.clear();
        ComLogDraft empty{};
        empty.service_name.clear();
        NX_CHECK(!empty.validate().has_value());
        ComLogDraft bad_capacity{};
        bad_capacity.max_subscribers = 5U;
        NX_CHECK(!bad_capacity.validate().has_value());
        run_env.set("run-42");
        ComLogDraft out_of_scope{};
        out_of_scope.service_name = "Nexigen/other/Log";
        NX_CHECK(!out_of_scope.validate().has_value());
        run_env.clear();
        ComLogDraft invalid_json{};
        from_json(nlohmann::json{{"max_subscribers", 5U}}, invalid_json);
        NX_CHECK(invalid_json.max_subscribers == 4U);
    }

    // --- SpamProtectionConfig on its own: strict, and no sibling is applied.
    {
        const SpamProtectionConfig spam = SpamProtectionConfig{}
                                              .with_enable_repeat_suppression(true)
                                              .with_repeat_suppression_window_ms(123U)
                                              .with_max_messages_per_sec_per_shard(9U)
                                              .with_bypass_min_level(LogLevel::Fatal);

        // @scenario logging/config-json#Spam protection is strict
        for (const nlohmann::json& document :
             {nlohmann::json{{"enable_repeat_suppression", false},
                             {"repeat_suppression_window_ms", "x"}},
              nlohmann::json{{"enable_repeat_suppression", false}, {"bypass_min_level", "chatty"}},
              nlohmann::json{{"max_messages_per_sec_per_shard", 4'294'967'296ULL}},
              nlohmann::json::array()}) {
            NX_CHECK(!SpamProtectionConfig::from_json(document).has_value());
        }
        NX_CHECK(spam.enable_repeat_suppression());
        NX_CHECK(spam.repeat_suppression_window_ms() == 123U);
        NX_CHECK(spam.bypass_min_level() == LogLevel::Fatal);

        // A fully valid document parses independently.
        const auto valid = SpamProtectionConfig::from_json(
            nlohmann::json{{"enable_repeat_suppression", false}, {"bypass_min_level", "error"}});
        NX_CHECK(valid.has_value());
        if (valid) {
            NX_CHECK(!valid->enable_repeat_suppression());
            NX_CHECK(valid->bypass_min_level() == LogLevel::Error);
        }
    }

    // --- ADL wrappers for the two simple policy value types (task 1.4).
    {
        const ThrottleConfig throttle =
            ThrottleConfig{}.with_enabled(true).with_max_records_per_window(17ULL).with_window_ns(
                23ULL);
        nlohmann::json throttle_json;
        to_json(throttle_json, throttle);
        const auto throttle_back = ThrottleConfig::from_json(throttle_json);
        NX_CHECK(throttle_back.has_value());
        nlohmann::json throttle_again;
        if (throttle_back) {
            to_json(throttle_again, *throttle_back);
        }
        NX_CHECK(throttle_json == throttle_again);

        // The wrapper is strict: a malformed field rejects atomically.
        NX_CHECK(!ThrottleConfig::from_json(nlohmann::json{{"enabled", "yes"}}).has_value());

        const RotationConfig rotation =
            RotationConfig{}.with_kind(RotationSchedule::Custom).with_custom_ns(99ULL);
        nlohmann::json rotation_json;
        to_json(rotation_json, rotation);
        const auto rotation_back = RotationConfig::from_json(rotation_json);
        NX_CHECK(rotation_back.has_value());
        nlohmann::json rotation_again;
        if (rotation_back) {
            to_json(rotation_again, *rotation_back);
        }
        NX_CHECK(rotation_json == rotation_again);

        NX_CHECK(!RotationConfig::from_json(nlohmann::json{{"kind", "weekly"}}).has_value());
    }

    std::printf("logging_config_json_dialect: three configs share one strict dialect\n");
}

/// Scenario-exact schema: src/app.cpp:42 warning("bus {}", 3) key order/shape.
void test_json_scenario_field_shape() {
    alignas(64) static char scratch[nexigen::logging::detail::json_scratch_capacity];
    const std::size_t len = nexigen::logging::detail::format_json_line(
        1'784'850'120'321'841'133LL, true, 9'876'543'210ULL, "0123456789abcdef", LogLevel::Warning,
        "hil", 1'772'393U, "src/app.cpp", 42U, "void drive()", "bus 3", scratch);
    NX_CHECK(len > 0U);
    if (len == 0U) {
        return;
    }
    scratch[len] = '\0';
    const std::string_view line(scratch, len);
    const nlohmann::ordered_json doc = nlohmann::ordered_json::parse(scratch, nullptr, false);
    // @scenario logging/file-logger#Field order and shape are exact
    NX_CHECK(line.back() == '\n');
    NX_CHECK(!doc.is_discarded() && doc.is_object());
    if (!doc.is_object()) {
        return;
    }
    std::vector<std::string> keys;
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        keys.push_back(it.key());
    }
    const std::vector<std::string> expected_keys = {"timestamp", "mono_ns",   "boot",   "level",
                                                    "app",       "thread_id", "message"};
    NX_CHECK(keys == expected_keys);
    NX_CHECK(doc.at("timestamp").is_string());
    NX_CHECK(doc.at("mono_ns").get<std::uint64_t>() == 9'876'543'210ULL);
    NX_CHECK(doc.at("boot").get<std::string>().size() == 16U);
    NX_CHECK(doc.at("level") == "warning");
    NX_CHECK(doc.at("app") == "hil");
    NX_CHECK(doc.at("thread_id").is_number_unsigned() || doc.at("thread_id").is_number_integer());
    const std::string message = doc.at("message").get<std::string>();
    NX_CHECK(message.rfind("[app.cpp:42] (void drive()) bus 3", 0) == 0);
}

/// Escaped control/quote/backslash payloads stay valid JSON and allocate none.
void test_json_escaping_allocation_free() {
    alignas(64) static char scratch[nexigen::logging::detail::json_scratch_capacity];
    const char evil[] = "q\"bs\\ tab\tnl\nct\x01\x1fx";
    const std::size_t warm = nexigen::logging::detail::format_json_line(
        0LL, true, 1ULL, "0000000000000000", LogLevel::Error, "app", 7U, "f.cpp", 1U, "main", evil,
        scratch);
    NX_CHECK(warm > 0U);
    if (warm == 0U) {
        return;
    }
    scratch[warm] = '\0';
    const std::string_view line(scratch, warm);
    const nlohmann::json parsed = nlohmann::json::parse(scratch, nullptr, false);
    // @scenario logging/file-logger#Escaping is correct and allocation-free
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    NX_CHECK(line.find("q\\\"bs\\\\") != std::string_view::npos);
    NX_CHECK(line.find("tab\\t") != std::string_view::npos);
    NX_CHECK(line.find("nl\\n") != std::string_view::npos);
    NX_CHECK(line.find("ct\\u0001\\u001f") != std::string_view::npos);
    if (parsed.is_object()) {
        NX_CHECK(parsed.at("message").get<std::string>().find(evil) != std::string::npos);
    }
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    for (int i = 0; i < 200; ++i) {
        const std::size_t n = nexigen::logging::detail::format_json_line(
            0LL, true, static_cast<std::uint64_t>(i), "0000000000000000", LogLevel::Error, "app",
            7U, "f.cpp", 1U, "main", evil, scratch);
        NX_CHECK(n > 0U);
    }
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);
}

} // namespace

void suite_json() {
    run_suite("json", test_json);
    run_suite("legacy_log_reader", test_legacy_log_line_reader);
    run_suite("dropped_stats_json", test_dropped_stats_json);
    run_suite("json_scenario_field_shape", test_json_scenario_field_shape);
    run_suite("json_escaping_allocation_free", test_json_escaping_allocation_free);
}

void suite_logging_json_rejections() {
    run_suite("logging_json_rejections", test_logging_json_rejections);
    run_suite("logging_config_json_dialect", test_config_json_strict_dialect);
}
