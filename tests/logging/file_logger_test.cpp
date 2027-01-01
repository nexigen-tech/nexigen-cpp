// Split from file_logger_test.cpp: nexigen::logging FileLogger.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"
#include "../support/test_time_base.hpp"
#include <nexigen/chrono/civil_time.hpp>

namespace {

/// Per-run base directory under the shared scratch root; the logger itself
/// creates it (open_period), the parent /tmp/opencode pre-exists.
const char* file_logger_base() {
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-fl-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        return true;
    }();
    (void)initialized;
    return base;
}

template <class Logger> void wait_writer(Logger& lg) {
    for (int i = 0; i < 5000 && !lg.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(lg.writer_started());
}

/// Fill a direct `FileSink` settings snapshot for a test-owned path.
void fill_file_sink_settings(nexigen::logging::detail::FileSink::Settings& settings,
                             const char* base, const char* file_name, RotationSchedule kind) {
    std::snprintf(settings.app, sizeof settings.app, "%s", "sink");
    settings.app_len = std::strlen(settings.app);
    std::snprintf(settings.base_dir, sizeof settings.base_dir, "%s", base);
    settings.base_len = std::strlen(settings.base_dir);
    std::snprintf(settings.file_name, sizeof settings.file_name, "%s", file_name);
    settings.file_name_len = std::strlen(settings.file_name);
    settings.kind = kind;
}

/// A rejected configuration: InvalidArgument and no worker launched.
void expect_invalid(Status status) {
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
    }
}

/// @brief Cold-path read-back: every line is a JSON object and one message
/// contains the expected marker.
bool verify_jsonl_message(const std::string& path, std::string_view expected_message) {
    std::ifstream input{path};
    if (!input.is_open()) {
        return false;
    }
    std::string line;
    bool found = false;
    std::size_t lines = 0;
    while (std::getline(input, line)) {
        if (line.empty()) {
            continue;
        }
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object()) {
            return false;
        }
        const auto message = parsed.find("message");
        if (message == parsed.end() || !message->is_string()) {
            return false;
        }
        if (message->get<std::string>().find(expected_message) != std::string::npos) {
            found = true;
        }
        ++lines;
    }
    return lines != 0U && found;
}

/// @brief Locate one file inside the first period directory under `base`.
std::string find_period_file(const std::string& base, std::string_view file_name) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(base, ec)) {
        if (ec) {
            break;
        }
        if (!entry.is_directory(ec) || ec) {
            continue;
        }
        const auto candidate = entry.path() / std::string(file_name);
        std::error_code exists_ec;
        if (std::filesystem::exists(candidate, exists_ec) && !exists_ec) {
            return candidate.string();
        }
    }
    return {};
}

/// (a) config validation rejects bad setups WITHOUT starting the worker.
// @scenario logging/config-api#Defaults and validation behavior are preserved

void test_file_logger_validation() {
    // @scenario logging/validated-config#Existing logger behavior and errors stay identical
    const char* flbase = file_logger_base();

    static const char long_name[] =
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"; // 70
                                                                                            // a's
    static FileLogger<64, 128> flv{};
    {
        FileLogDraft bad{};
        bad.base_dir = ""; // required
        const auto invalid_empty = bad.build();
        expect_invalid(invalid_empty ? Status{} : Status{std::unexpected(invalid_empty.error())});
        bad.base_dir = flbase;
        bad.file.rotation.kind = RotationSchedule::Custom; // zero period
        bad.file.rotation.custom_ns = 0ULL;
        const auto invalid_rotation = bad.build();
        expect_invalid(invalid_rotation ? Status{}
                                        : Status{std::unexpected(invalid_rotation.error())});
        bad.file.rotation.kind = RotationSchedule::Hourly;
        bad.file.rotation.custom_ns = 0ULL;
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 5ULL;
        bad.throttle.window_ns = 0ULL; // zero window
        const auto invalid_throttle = bad.build();
        expect_invalid(invalid_throttle ? Status{}
                                        : Status{std::unexpected(invalid_throttle.error())});
        bad.throttle = ThrottleConfigDraft{};
        bad.file_name = std::string_view(long_name, sizeof long_name - 1); // > 63
        const auto invalid_name = bad.build();
        expect_invalid(invalid_name ? Status{} : Status{std::unexpected(invalid_name.error())});
        NX_CHECK(!flv.writer_started()); // nothing was launched by rejected configs
    }
}

/// (b) happy path, Rotation::None: one fixed file, structural schema.
void test_file_logger_happy_path() {
    const char* flbase = file_logger_base();

    // --- (b) happy path, Rotation::None: one fixed file, structural schema.
    static FileLogger<256, 128> flh{};
    {
        FileLogDraft cfg{};
        cfg.app_name = "unit";
        cfg.base_dir = flbase;
        cfg.file_name = "app.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(flh.initialize(cfg).has_value());
        wait_writer(flh);
        NX_CHECK(flh.writer_start_code() == ErrorCode::Ok);

        flh.info("file hello");
        flh.warning("second line");
        flh.info("rendered {} {}", 3.5, LogLevel::Info);
        // @scenario logging/file-logger#Flushed data is durable
        NX_CHECK(flh.flush().has_value());

        char path[560];
        std::snprintf(path, sizeof path, "%s/app.jsonl", flbase);
        char content[40096];
        const std::size_t n = read_whole_file(path, content);
        NX_CHECK(n != SIZE_MAX);
        const std::string_view sv(content, n);
        NX_CHECK(sv.substr(0, 14) == "{\"timestamp\":\"");
        NX_CHECK(sv.find("\"mono_ns\":") != std::string_view::npos);
        NX_CHECK(sv.find("\"boot\":\"") != std::string_view::npos);
        if (sv.size() > 64) { // structural deep-checks only with real content present
            // exact field order: timestamp < level < app < thread_id < message
            const std::size_t i_ts = sv.find("\"timestamp\"");
            const std::size_t i_lv = sv.find("\"level\":\"info\"");
            const std::size_t i_ap = sv.find("\"app\":\"unit\"");
            const std::size_t i_ti = sv.find("\"thread_id\":");
            const std::size_t i_me = sv.find("\"message\":\"[file_logger_test.cpp:");
            NX_CHECK(i_ts < i_lv && i_lv < i_ap && i_ap < i_ti && i_ti < i_me);
            // 30-char ISO-8601: "YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ"
            const std::size_t q = sv.find('\"', i_ts + 12);
            NX_CHECK(q != std::string_view::npos && q + 31 < sv.size());
            if (q != std::string_view::npos && q + 31 < sv.size()) {
                const std::size_t ts_begin = q + 1;
                NX_CHECK(sv[ts_begin + 10] == 'T');
                NX_CHECK(sv[ts_begin + 19] == '.');
                NX_CHECK(sv[ts_begin + 29] == 'Z');
                NX_CHECK(sv[ts_begin + 30] == '\"');
            }
        }
        // message: "[basename:line] (function) text"}
        NX_CHECK(sv.find("file hello\"}\n") != std::string_view::npos);
        NX_CHECK(sv.find("test_file_logger") != std::string_view::npos);
        NX_CHECK(sv.find("second line") != std::string_view::npos);
        // @scenario logging/log-record#Consumer renders exactly as the call site would
        NX_CHECK(sv.find("rendered 3.5 info") != std::string_view::npos); // deferred render (spec)
        // @scenario logging/file-logger#No drops means no summary
        NX_CHECK(file_line_count(path) == 3);
        NX_CHECK(sv.find("Dropped ") == std::string_view::npos);
        const std::string fl_dump = flh.to_string();
        NX_CHECK(fl_dump.find("FileLogger(level=info") != std::string::npos);
        NX_CHECK(fl_dump.find("shard_capacity=256") != std::string::npos);
        NX_CHECK(fl_dump.find("dropped=") != std::string::npos);
        // A non-zero file skip is not reachable through the public FileLogger:
        // the 512-byte render scratch keeps every JSON line below the 4096-byte
        // overflow, which needs oversized source-location metadata. The counter
        // itself is covered directly by test_file_sink_skipped_line, and the
        // non-zero `skipped=` rendering is covered by ConsoleLogger's truncation
        // test through the same shared skipped_records() path.
        NX_CHECK(fl_dump.find("skipped=0") != std::string::npos);
        NX_CHECK(to_string(flh) == fl_dump);
    }
}

/// (b2) batching: many records through the batch path land exactly once, in
/// order, and `flush()` drains a partially filled final batch.
void test_file_logger_batch_order() {
    alignas(64) static char batch_base[512];
    std::snprintf(batch_base, sizeof batch_base, "/tmp/opencode/nexigen-fl-batch-%d", ::getpid());
    reset_path(batch_base); // a recycled PID must not seed this run with stale files

    static FileLogger<256, 128> flb{};
    FileLogDraft cfg{};
    cfg.app_name = "batch";
    cfg.base_dir = batch_base;
    cfg.file_name = "batch.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // no drop summary
    NX_CHECK(flb.initialize(cfg).has_value());
    wait_writer(flb);

    // 64 lines exercise the worker's batch boundary and leave the final batch
    // partially filled for the flush to drain.
    constexpr int kRecords = 64;
    for (int i = 0; i < kRecords; ++i) {
        flb.info("batch {}", i);
    }
    NX_CHECK(flb.flush().has_value()); // drains the partial final batch

    char path[560];
    std::snprintf(path, sizeof path, "%s/batch.jsonl", batch_base);
    // @scenario logging/file-logger#Accepted records land in the file
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords));

    char content[40096];
    const std::size_t n = read_whole_file(path, content);
    NX_CHECK(n != SIZE_MAX);
    const std::string_view sv(content, n);
    // Exactly one line per record and strict FIFO order.
    NX_CHECK(sv.find("batch 0\"}") != std::string_view::npos);
    NX_CHECK(sv.find("batch 63\"}") != std::string_view::npos);
    std::size_t pos = 0;
    std::size_t counted = 0;
    for (int i = 0; i < kRecords; ++i) {
        char needle[32];
        const int len = std::snprintf(needle, sizeof needle, "batch %d\"}", i);
        const std::size_t at =
            sv.find(std::string_view(needle, static_cast<std::size_t>(len)), pos);
        if (at == std::string_view::npos) {
            break;
        }
        pos = at + static_cast<std::size_t>(len);
        ++counted;
    }
    NX_CHECK(counted == static_cast<std::size_t>(kRecords));

    // A later partially filled batch is drained by the next flush too.
    flb.info("batch tail");
    // @scenario logging/file-logger#Flush drains the pending batch
    NX_CHECK(flb.flush().has_value());
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords) + 1U);

    NX_CHECK(flb.quiesce().has_value());
    std::error_code ignored;
    std::filesystem::remove_all(batch_base, ignored);
}

/// (c) flush surfaces a real write failure: /dev/full answers ENOSPC.
void test_file_logger_write_failure() {
    // --- (c) flush surfaces a real write failure: /dev/full answers ENOSPC.
    static FileLogger<64, 128> fld{};
    {
        FileLogDraft cfg{};
        cfg.app_name = "dev";
        cfg.base_dir = "/dev";  // mkdirat -> EEXIST (ignored)
        cfg.file_name = "full"; // character device that fails every write
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(fld.initialize(cfg).has_value());
        wait_writer(fld);
        fld.info("into the void"); // accepted wait-free regardless of the eventual write failure
        const Status f = fld.flush();
        // @scenario logging/file-logger#Flush surfaces write failure
        NX_CHECK(!f.has_value());
        NX_CHECK(f.error() == ErrorCode::SystemError); // spec: "Flush surfaces write failure"
    }
}

/// (c2) direct FileSink: an unrepresentable line is skipped, reported once,
/// and never written partially (spec: "Unrepresentable line is skipped and
/// reported").
void test_file_sink_skipped_line() {
    alignas(64) static char skip_base[512];
    std::snprintf(skip_base, sizeof skip_base, "/tmp/opencode/nexigen-fs-skip-%d", ::getpid());
    reset_path(skip_base); // a recycled PID must not seed this run with stale files

    // Multi-kilobyte function name pushes the escaped line past the 4096-byte
    // scratch while the rendered message stays empty.
    static constexpr std::size_t long_len = 5000;
    alignas(64) static char long_function[long_len + 1];
    static const bool long_function_ready = [] {
        std::memset(long_function, 'f', long_len);
        long_function[long_len] = '\0';
        return true;
    }();
    (void)long_function_ready;

    nexigen::logging::detail::FileSink::Settings settings{};
    fill_file_sink_settings(settings, skip_base, "app.jsonl", RotationSchedule::None);
    nexigen::logging::detail::FileSink sink{settings};
    NX_CHECK(sink.start().has_value());

    LogRecord<> rec{};
    rec.stamp = Timestamp::now().value_or(Timestamp{0});
    rec.thread_id = 1U;
    rec.level = LogLevel::Info;
    rec.file_name = "file_logger_test.cpp";
    rec.function_name = long_function;
    rec.line = 1U;

    const Status emitted = sink.on_event(rec);
    NX_CHECK(!emitted.has_value());
    if (!emitted.has_value()) {
        NX_CHECK(emitted.error() == ErrorCode::SystemError);
    }
    // @scenario logging/file-logger#Unrepresentable line is skipped and reported
    // @scenario logging/logger-concept#File overflow increments the count
    NX_CHECK(sink.skipped_records() == 1U); // cumulative overflow count
    const Status first = sink.flush();
    // @scenario logging/file-logger#Flush surfaces a skipped line
    NX_CHECK(!first.has_value());
    if (!first.has_value()) {
        NX_CHECK(first.error() == ErrorCode::SystemError);
    }
    NX_CHECK(sink.flush().has_value());     // the report cleared the pending flag
    NX_CHECK(sink.skipped_records() == 1U); // the diagnostic count is monotonic

    char path[560];
    std::snprintf(path, sizeof path, "%s/app.jsonl", skip_base);
    NX_CHECK(file_line_count(path) == 0U); // never a partial line

    sink.stop();
    std::error_code ignored;
    std::filesystem::remove_all(skip_base, ignored);
}

/// (c2b) direct FileSink: `stop()` without a preceding `flush()` still drains
/// the pending batch, so a direct user cannot lose a line at shutdown.
void test_file_sink_stop_drains_without_flush() {
    alignas(64) static char base[512];
    std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-fs-stop-%d", ::getpid());
    reset_path(base); // a recycled PID must not seed this run with stale files

    nexigen::logging::detail::FileSink::Settings settings{};
    fill_file_sink_settings(settings, base, "stop.jsonl", RotationSchedule::None);
    {
        nexigen::logging::detail::FileSink sink{settings};
        NX_CHECK(sink.start().has_value());

        LogRecord<> rec{};
        rec.stamp = Timestamp::now().value_or(Timestamp{0});
        rec.thread_id = 1U;
        rec.level = LogLevel::Info;
        rec.file_name = "file_logger_test.cpp";
        rec.function_name = "test_file_sink_stop_drains_without_flush";
        rec.line = 1U;
        rec.fmt = "pending line";
        rec.render = &nexigen::logging::detail::render_impl<128U>;

        NX_CHECK(sink.on_event(rec).has_value());
        // Deliberately no flush(): stop() must write the pending batch and sync
        // it, while a worker's flush()-then-stop() path avoids the second fsync.
        sink.stop();
    }

    char path[560];
    std::snprintf(path, sizeof path, "%s/stop.jsonl", base);
    NX_CHECK(file_line_count(path) == 1U);
    alignas(64) static char content[4096];
    const std::size_t n = read_whole_file(path, content);
    NX_CHECK(n != SIZE_MAX);
    NX_CHECK(std::string_view(content, n).find("pending line") != std::string_view::npos);

    std::error_code ignored;
    std::filesystem::remove_all(base, ignored);
}

/// (c3) direct FileSink: a failed period open during an hour switch latches
/// the failure yet still delivers the line to the previous descriptor (spec:
/// "Flush surfaces a rotation open failure").
void test_file_sink_rotation_failure() {
    alignas(64) static char rot_base[512];
    std::snprintf(rot_base, sizeof rot_base, "/tmp/opencode/nexigen-fs-rot-%d", ::getpid());
    reset_path(rot_base); // a recycled PID must not seed this run with stale files
    alignas(64) static char rot_stash[512];
    std::snprintf(rot_stash, sizeof rot_stash, "%.400s-old", rot_base);

    nexigen::logging::detail::FileSink::Settings settings{};
    fill_file_sink_settings(settings, rot_base, "app.jsonl", RotationSchedule::Hourly);
    nexigen::logging::detail::FileSink sink{settings};
    NX_CHECK(sink.start().has_value());

    // Keep the old descriptor's directory reachable under a stash name, then
    // replace the configured base path with a regular file so the next
    // period's mkdirat fails with ENOTDIR.
    std::error_code ignored;
    std::filesystem::remove_all(rot_stash, ignored);
    NX_CHECK(::rename(rot_base, rot_stash) == 0);
    {
        std::ofstream blocker{rot_base};
        NX_CHECK(blocker.is_open());
    }

    LogRecord<> rec{};
    const Timestamp now = Timestamp::now().value_or(Timestamp{0});
    rec.stamp = Timestamp{now.nanoseconds() + 3'600'000'000'000ULL}; // jump one UTC hour
    rec.thread_id = 1U;
    rec.level = LogLevel::Info;
    rec.file_name = "file_logger_test.cpp";
    rec.function_name = "test_file_sink_rotation_failure";
    rec.line = 1U;

    const Status emitted = sink.on_event(rec);
    NX_CHECK(emitted.has_value()); // delivered to the still-live old descriptor
    const Status flushed = sink.flush();
    // @scenario logging/file-logger#Flush surfaces a rotation open failure
    NX_CHECK(!flushed.has_value());
    if (!flushed.has_value()) {
        NX_CHECK(flushed.error() == ErrorCode::SystemError);
    }

    // The line reached the previous period file under the renamed tree.
    std::size_t files_with_one_line = 0;
    DIR* d = ::opendir(rot_stash);
    NX_CHECK(d != nullptr);
    if (d != nullptr) {
        while (const dirent* e = ::readdir(d)) {
            const std::string_view name{e->d_name};
            if (name == "." || name == "..") {
                continue;
            }
            char path[560];
            std::snprintf(path, sizeof path, "%s/%.*s/app.jsonl", rot_stash,
                          static_cast<int>(name.size()), name.data());
            if (file_line_count(path) == 1U) {
                ++files_with_one_line;
            }
        }
        ::closedir(d);
    }
    NX_CHECK(files_with_one_line == 1U);

    sink.stop();
    std::filesystem::remove_all(rot_stash, ignored);
    std::filesystem::remove(rot_base, ignored);
}

/// (c4) direct FileSink: a failed size-segment open latches the failure yet
/// still delivers the line to the previous segment (spec: "Flush surfaces a
/// rotation open failure").
void test_file_sink_size_rotation_failure() {
    alignas(64) static char size_base[512];
    std::snprintf(size_base, sizeof size_base, "/tmp/opencode/nexigen-fs-size-%d", ::getpid());
    reset_path(size_base); // a recycled PID must not seed this run with stale files
    alignas(64) static char size_stash[512];
    std::snprintf(size_stash, sizeof size_stash, "%.400s-old", size_base);

    nexigen::logging::detail::FileSink::Settings settings{};
    fill_file_sink_settings(settings, size_base, "app.jsonl", RotationSchedule::None);
    settings.max_file_size_bytes = 1ULL; // every later record tries to rotate
    nexigen::logging::detail::FileSink sink{settings};
    NX_CHECK(sink.start().has_value());

    LogRecord<> rec{};
    rec.stamp = Timestamp::now().value_or(Timestamp{0});
    rec.thread_id = 1U;
    rec.level = LogLevel::Info;
    rec.file_name = "file_logger_test.cpp";
    rec.function_name = "test_file_sink_size_rotation_failure";
    rec.line = 1U;
    NX_CHECK(sink.on_event(rec).has_value()); // first write seeds the size counter

    // Keep the old segment reachable under a stash name, then replace the
    // configured base path with a regular file so app.1.jsonl cannot be opened.
    std::error_code ignored;
    std::filesystem::remove_all(size_stash, ignored);
    NX_CHECK(::rename(size_base, size_stash) == 0);
    {
        std::ofstream blocker{size_base};
        NX_CHECK(blocker.is_open());
    }

    const Status emitted = sink.on_event(rec); // rotation fails; old fd still writes
    NX_CHECK(emitted.has_value());
    const Status flushed = sink.flush();
    NX_CHECK(!flushed.has_value());
    if (!flushed.has_value()) {
        NX_CHECK(flushed.error() == ErrorCode::SystemError);
    }

    char path[560];
    std::snprintf(path, sizeof path, "%s/app.jsonl", size_stash);
    NX_CHECK(file_line_count(path) == 2U); // both lines landed in the old segment
    char next_path[560];
    std::snprintf(next_path, sizeof next_path, "%s/app.1.jsonl", size_stash);
    NX_CHECK(file_line_count(next_path) == SIZE_MAX); // the next segment never opened

    sink.stop();
    std::filesystem::remove_all(size_stash, ignored);
    std::filesystem::remove(size_base, ignored);
}

/// (d) throttling: budget + RateLimited + automatic drop summary (6.2).
void test_file_logger_throttling() {
    const char* flbase = file_logger_base();

    // --- (d) throttling: budget + RateLimited + automatic drop summary (6.2).
    static FileLogger<256, 128> flt{};
    {
        alignas(64) static char thr_base[512];
        std::snprintf(thr_base, sizeof thr_base, "%.500s/thr", flbase);
        FileLogDraft cfg{};
        cfg.app_name = "thr";
        cfg.base_dir = thr_base;
        cfg.file_name = "thr.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.throttle =
            nexigen::test_support::throttle_config(true, 3ULL, 200'000'000ULL); // 3 per 200 ms
        NX_CHECK(flt.initialize(cfg).has_value());
        wait_writer(flt);

        const DroppedStats thr_before = flt.dropped();
        for (int i = 0; i < 10; ++i) {
            flt.info("thr user");
        }
        const DroppedStats thr_after = flt.dropped();
        const std::uint64_t rl = thr_after.rate_limited - thr_before.rate_limited;
        const int ok = 10 - static_cast<int>(rl);
        // @scenario logging/file-logger#Over-limit burst is throttled
        NX_CHECK(ok == 3);
        NX_CHECK(rl == 7);
        NX_CHECK(thr_after.buffer_full == 0ULL);

        // Resume in the next window: exactly one user record, and the summary
        // must land in the file reporting the exact per-cause counts.
        std::this_thread::sleep_for(std::chrono::milliseconds(220));
        flt.info("thr resumed");
        NX_CHECK(flt.flush().has_value());
        NX_CHECK(flt.pending_dropped().total() == 0ULL); // counters cleared by the summary
        NX_CHECK(flt.dropped().total() == 7ULL);         // cumulative total stays

        char path[560];
        std::snprintf(path, sizeof path, "%s/thr.jsonl", thr_base);
        char content[40096];
        const std::size_t n = read_whole_file(path, content);
        NX_CHECK(n != SIZE_MAX);
        const std::string_view sv(content, n);
        // @scenario logging/file-logger#Drops are announced on resume
        NX_CHECK(file_line_count(path) == 5); // 3 + summary + 1
        const std::size_t p_user3 =
            sv.find("thr user\"}", sv.find("thr user", sv.find("thr user") + 1) + 1);
        const std::size_t p_sum = sv.find("Dropped 7 record(s) in the last window (rate-limited: "
                                          "7, buffer-full: 0, slot-exhausted: 0, throttled: 0).");
        const std::size_t p_res = sv.find("thr resumed");
        NX_CHECK(p_user3 != std::string_view::npos);
        NX_CHECK(p_sum != std::string_view::npos);
        NX_CHECK(p_res != std::string_view::npos);
        if (p_user3 != std::string_view::npos && p_sum != std::string_view::npos &&
            p_res != std::string_view::npos) {
            NX_CHECK(p_user3 < p_sum && p_sum < p_res);
        }
        // the summary itself is a warning record
        const std::size_t sum_line_begin = sv.rfind('\n', p_sum) + 1;
        NX_CHECK(sv.substr(sum_line_begin, p_sum - sum_line_begin).find("\"level\":\"warning\"") !=
                 std::string_view::npos);
        std::printf("file_logger: throttle ok=%d rl=%llu summary line verified\n", ok,
                    static_cast<unsigned long long>(rl));
    }
}

/// (e2) background pool CPU above 63 and affinity-only placement.
void test_file_logger_high_cpu() {
    FileLogDraft cfg{};
    cfg.base_dir = std::string(file_logger_base()) + "/high-cpu";
    cfg.file.rotation.kind = RotationSchedule::None;
    nexigen::runtime::CpuSet high_cpu{};
    NX_CHECK(high_cpu.add(70).has_value());
    cfg.worker_thread.set_cpus(high_cpu);

    // The CPU set survives configuration JSON even when the host cannot run on
    // CPU 70; the writer must not truncate it to a 64-bit mask.
    const nlohmann::json document = cfg;
    FileLogDraft parsed{};
    from_json(document, parsed);
    NX_CHECK(parsed.worker_thread.cpus().contains(70U));
    NX_CHECK(parsed.worker_thread.cpus() == cfg.worker_thread.cpus());

    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (::sched_getaffinity(0, sizeof(allowed), &allowed) != 0) {
        return;
    }
    int high = -1;
    for (int cpu = 64; cpu < CPU_SETSIZE && high < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            high = cpu;
        }
    }
    if (high < 0) {
        std::printf("file_logger_high_cpu: no permitted CPU above 63; runtime apply skipped\n");
        return;
    }

    static FileLogger<128, 128> logger{};
    FileLogDraft runtime_cfg{};
    runtime_cfg.base_dir = std::string(file_logger_base()) + "/high-cpu-runtime";
    runtime_cfg.file_name = "app.jsonl";
    runtime_cfg.file.rotation.kind = RotationSchedule::None;
    nexigen::runtime::CpuSet runtime_cpus{};
    NX_CHECK(runtime_cpus.add(high).has_value());
    runtime_cfg.worker_thread.set_cpus(runtime_cpus);
    NX_CHECK(logger.initialize(runtime_cfg).has_value());
    wait_writer(logger);
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    // @scenario logging/file-logger#CPU above 63 is supported
    NX_CHECK((logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    // @scenario logging/file-logger#No scheduler request is made
    NX_CHECK((logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::scheduler_mask) == 0U);
    NX_CHECK((logger.writer_thread_report().applied() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK(logger.writer_thread_report().failed() == 0U);
    NX_CHECK(logger.flush().has_value());
}

/// (e) rotation + affinity during a live stream (6.3).
void test_file_logger_rotation() {
    const char* flbase = file_logger_base();

    // --- (e) rotation + affinity during a live stream (6.3).
    static FileLogger<256, 128> flr{};
    {
        std::uint64_t proc_mask = 0;
        static_cast<void>(nexigen::runtime::affinity::self_affinity(proc_mask));
        int allowed = 0;
        for (std::uint64_t m = proc_mask; m != 0ULL; m &= m - 1ULL) {
            ++allowed;
        }
        const std::uint64_t target = (allowed >= 2) ? (proc_mask & (~proc_mask + 1ULL)) : 0ULL;

        alignas(64) static char rot_base[512];
        std::snprintf(rot_base, sizeof rot_base, "%.500s/rot", flbase);
        FileLogDraft cfg{};
        cfg.app_name = "rot";
        cfg.base_dir = rot_base;
        cfg.file_name = "app.jsonl";
        cfg.file.rotation.kind = RotationSchedule::Custom;
        cfg.file.rotation.custom_ns = 150'000'000ULL; // 150 ms windows
        cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(target));
        NX_CHECK(flr.initialize(cfg).has_value());
        wait_writer(flr);
        NX_CHECK(flr.writer_start_code() == ErrorCode::Ok);
        if (target != 0ULL) {
            // spec: pinned writer reports the configured mask
            NX_CHECK(flr.writer_mask() == target);
            // @scenario logging/file-logger#Background pool pins the file writer
            NX_CHECK((flr.writer_thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK((flr.writer_thread_report().requested() &
                      nexigen::runtime::ThreadApplyReport::scheduler_mask) == 0U);
            NX_CHECK(flr.writer_thread_report().failed() == 0U);
        } else {
            std::printf("rotation test: single permitted core, mask assertion skipped\n");
        }

        // ~600 ms of 10 ms-paced records spans >= 3 period windows.
        std::uint64_t accepted = 0;
        std::chrono::steady_clock::duration slowest_info{};
        for (int i = 0; i < 60; ++i) {
            const std::uint64_t drops_b = flr.dropped().total();
            const auto info_start = std::chrono::steady_clock::now();
            flr.info("rot stream");
            const auto info_elapsed = std::chrono::steady_clock::now() - info_start;
            if (info_elapsed > slowest_info) {
                slowest_info = info_elapsed;
            }
            if (flr.dropped().total() == drops_b) {
                ++accepted;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        NX_CHECK(flr.flush().has_value());
        // @scenario logging/file-logger#Producers feel nothing at rotation
        NX_CHECK(slowest_info < std::chrono::milliseconds(500));
        NX_CHECK(accepted == 60); // 256-shard with a 10 ms cadence drains easily

        int period_dirs = 0;
        std::uint64_t lines_total = 0;
        DIR* d = ::opendir(rot_base);
        NX_CHECK(d != nullptr);
        if (d != nullptr) {
            while (const dirent* e = ::readdir(d)) {
                const std::string_view name{e->d_name};
                if (name.rfind("epoch-", 0) == 0) {
                    ++period_dirs;
                    char path[560];
                    std::snprintf(path, sizeof path, "%s/%.*s/app.jsonl", rot_base,
                                  static_cast<int>(name.size()), name.data());
                    const std::size_t lc = file_line_count(path);
                    NX_CHECK(lc != SIZE_MAX);
                    if (lc != SIZE_MAX) {
                        lines_total += lc;
                    }
                }
            }
            ::closedir(d);
        }
        NX_CHECK(period_dirs >= 3);        // >= 600 ms / 150 ms
        NX_CHECK(lines_total == accepted); // nothing lost or duplicated at the switch
        std::printf("file_logger: rotation across %d period dirs, %llu lines == %llu accepted\n",
                    period_dirs, static_cast<unsigned long long>(lines_total),
                    static_cast<unsigned long long>(accepted));
    }
}

/// (f) soak (6.4): producers flat-out against a formatting consumer —
/// wait-free drops, zero allocation in BOTH threads across the window.
void test_file_logger_soak() {
    // --- (f) soak (6.4): producers flat-out against a formatting consumer —
    // wait-free drops, zero allocation in BOTH threads across the window.
    static FileLogger<1024, 128> fls{};
    {
        const std::string soak_base = fresh_path("file-soak");
        FileLogDraft cfg{};
        cfg.app_name = "soak";
        cfg.base_dir = soak_base;
        cfg.file_name = "soak.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None; // clean accounting (no summaries)
        // The burst can exceed the 100 MiB default size cap on a fast machine;
        // one file keeps the whole run's line count below in a single segment.
        cfg.file.max_file_size_bytes = 0ULL;
        cfg.policy.spam_protection.max_messages_per_sec_per_shard =
            0; // soak measures ring drops only
        NX_CHECK(fls.initialize(cfg).has_value());
        wait_writer(fls);
        // Warm the producer TLS registration before measuring steady state.
        fls.info("warmup");
        NX_CHECK(fls.flush().has_value());

        const std::size_t arena_b = g_alloc_used;
        const std::size_t heap_b = heap_in_use();

        const chrono::Timestamp t_start = Timestamp::now().value_or(Timestamp{0});
        std::uint64_t attempts = 0;
        for (;;) {
            fls.info("soak payload line");
            ++attempts; // every call completed immediately, accepted or dropped-counted
            const core::Result<Timestamp> t_now = Timestamp::now();
            if (!t_now || (t_now->nanoseconds() - t_start.nanoseconds()) > 120'000'000ULL) {
                break; // ~120 ms window
            }
        }
        const std::uint64_t accepted = attempts - fls.dropped().buffer_full;
        // Both threads were active the entire window; nothing allocated.
        NX_CHECK(g_alloc_used == arena_b);
        NX_CHECK(heap_in_use() == heap_b);
        NX_CHECK(fls.dropped().buffer_full == attempts - accepted);

        NX_CHECK(fls.flush().has_value());
        char path[560];
        std::snprintf(path, sizeof path, "%s/soak.jsonl", soak_base.c_str());
        // flush() pushes a drop summary record; the count is the warmup line,
        // every accepted record, and that one summary.
        NX_CHECK(file_line_count(path) == static_cast<std::size_t>(accepted) + 2U);
        std::printf("file_logger: soak attempts=%llu accepted=%llu dropped=%llu lines=%llu\n",
                    static_cast<unsigned long long>(attempts),
                    static_cast<unsigned long long>(accepted),
                    static_cast<unsigned long long>(fls.dropped().buffer_full),
                    static_cast<unsigned long long>(accepted));
        reset_path(soak_base);
    }
}

void test_file_logger_time_base_source() {
    // Custom +1h calibration: the sink must use the published offset instead
    // of sampling the wall clock, and keep mono_ns authoritative.
    chrono::TimeBaseClock::detach();
    const std::string offset_name =
        nexigen::tests::publish_test_time_base("offset", 3'600'000'000'000LL, /*calibrated=*/true);
    NX_CHECK(!offset_name.empty());
    {
        static FileLogger<64, 128> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "tb-offset";
        cfg.base_dir = std::string(file_logger_base()) + "-tb-offset";
        reset_path(cfg.base_dir); // a recycled PID must not seed this run with stale files
        cfg.file_name = "app.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer(logger);
        logger.info("first");
        logger.info("second");
        logger.info("third");
        NX_CHECK(logger.flush().has_value());

        std::ifstream input{cfg.base_dir + "/app.jsonl"};
        NX_CHECK(input.is_open());
        std::string line;
        std::uint64_t previous_mono = 0;
        std::string previous_timestamp;
        std::size_t lines = 0;
        while (std::getline(input, line)) {
            const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
            NX_CHECK(!parsed.is_discarded());
            if (parsed.is_discarded()) {
                continue;
            }
            const std::string timestamp = parsed.at("timestamp").get<std::string>();
            const std::uint64_t mono = parsed.at("mono_ns").get<std::uint64_t>();
            char expected[31];
            chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono) + 3'600'000'000'000LL,
                                          expected);
            NX_CHECK(timestamp == std::string_view(expected, 30U));
            // @scenario logging/file-logger#Order within file matches monotonic order
            NX_CHECK(mono >= previous_mono);
            NX_CHECK(timestamp >= previous_timestamp);
            previous_mono = mono;
            previous_timestamp = timestamp;
            ++lines;
        }
        NX_CHECK(lines == 3U);
    }

    // Without a covering calibration the line carries mono_ns/boot and a null
    // timestamp, never a fabricated UTC value.
    chrono::TimeBaseClock::detach();
    const std::string empty_name =
        nexigen::tests::publish_test_time_base("uncalibrated", 0, /*calibrated=*/false);
    NX_CHECK(!empty_name.empty());
    {
        static FileLogger<64, 128> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "tb-uncalibrated";
        cfg.base_dir = std::string(file_logger_base()) + "-tb-uncal";
        reset_path(cfg.base_dir); // a recycled PID must not seed this run with stale files
        cfg.file_name = "app.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer(logger);
        logger.info("uncalibrated");
        NX_CHECK(logger.flush().has_value());

        std::ifstream input{cfg.base_dir + "/app.jsonl"};
        NX_CHECK(input.is_open());
        std::string line;
        NX_CHECK(static_cast<bool>(std::getline(input, line)));
        // @scenario logging/file-logger#Uncalibrated instant is explicit
        NX_CHECK(line.find("\"timestamp\":null") != std::string::npos);
        NX_CHECK(line.find("\"mono_ns\":") != std::string::npos);
        NX_CHECK(line.find("\"boot\":\"") != std::string::npos);
    }

    chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base();

    // With the calibrated default base, file timestamps track wall time.
    {
        static FileLogger<64, 128> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "tb-wall";
        cfg.base_dir = std::string(file_logger_base()) + "-tb-wall";
        reset_path(cfg.base_dir); // a recycled PID must not seed this run with stale files
        cfg.file_name = "app.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer(logger);
        logger.info("wall");
        NX_CHECK(logger.flush().has_value());

        std::ifstream input{cfg.base_dir + "/app.jsonl"};
        std::string line;
        NX_CHECK(static_cast<bool>(std::getline(input, line)));
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        NX_CHECK(!parsed.is_discarded());
        if (parsed.is_object()) {
            ::timespec realtime{};
            NX_CHECK(::clock_gettime(CLOCK_REALTIME, &realtime) == 0);
            const std::int64_t now_utc =
                static_cast<std::int64_t>(realtime.tv_sec) * 1'000'000'000LL + realtime.tv_nsec;
            char expected[31];
            char previous[31];
            chrono::format_utc_iso8601_ns(now_utc, expected);
            chrono::format_utc_iso8601_ns(now_utc - 1'000'000'000LL, previous);
            const std::string timestamp = parsed.at("timestamp").get<std::string>();
            // Same second, or the immediately neighbouring one when the log
            // crossed a second boundary.
            // @scenario logging/file-logger#File timestamps track wall time
            NX_CHECK(timestamp.substr(0, 19) == std::string_view(expected, 19U) ||
                     timestamp.substr(0, 19) == std::string_view(previous, 19U));
        }
    }
}

/// FileLogger cold path: validation, schema, write failure, throttling,
/// rotation/affinity and the allocation-free soak (spec logging/file-logger).
/// (k) uniform settings overload (spec logging/logging-settings "Settings
/// initialization is uniform across loggers").
void test_file_logger_settings_initialize() {
    static_cast<void>(::mkdir(file_logger_base(), 0755)); // EEXIST tolerated
    const std::string dir = std::string(file_logger_base()) + "/settings";
    static_cast<void>(::mkdir(dir.c_str(), 0755)); // EEXIST tolerated
    nexigen::tests::install_test_time_base();

    Settings settings{};
    settings = settings.with_sinks(settings.sinks().with_file(FileSinkSettings{dir}));
    settings = settings.with_options(settings.options().with_initial_log_level(LogLevel::Warning));
    settings = settings.with_options(settings.options().with_worker_poll_interval_us(2000U));
    settings = settings.with_options(settings.options().with_spam_protection(
        settings.options().spam_protection().with_max_messages_per_sec_per_shard(500U)));

    static FileLogger<64, 128> logger{};
    NX_CHECK(logger.initialize(settings).has_value());
    wait_writer(logger);
    NX_CHECK(logger.level() == LogLevel::Warning);
    // Emit from a fresh thread: the per-thread shard-pool cache is bounded and
    // this suite already ran several file loggers on the main thread.
    std::thread producer([logger_ptr = &logger] { logger_ptr->warning("settings line"); });
    producer.join();
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());

    // Capacity overflow is rejected before the worker starts.
    Settings too_big = settings;
    too_big = too_big.with_ring_capacity_set(true);
    too_big = too_big.with_options(
        too_big.options().with_spsc_ring_buffer_capacity(128U)); // > this logger's 64
    static FileLogger<64, 128> rejected{};
    const Status status = rejected.initialize(too_big);
    // @scenario logging/logging-settings#Capacity overflow is rejected uniformly
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == ErrorCode::InvalidArgument);
    NX_CHECK(!rejected.writer_started());

    std::printf("file_settings: uniform settings overload and capacity rejection verified\n");
}

// --- continuous production does not extend the barrier (change
// fix-flush-control-plane, task 3.1): a producer keeps enqueueing while
// `flush()` runs; the marker accepted before the barrier is durable when it
// returns, without waiting for the 10 s escape hatch, and later records are
// drained by the next flush.
void test_file_logger_continuous_flush() {
    alignas(64) static char cont_base[512];
    std::snprintf(cont_base, sizeof cont_base, "/tmp/opencode/nexigen-fl-cont-%d", ::getpid());
    reset_path(cont_base); // a recycled PID must not seed this run with stale files

    static FileLogger<4096, 128> cont{};
    FileLogDraft cfg{};
    cfg.app_name = "continuous";
    cfg.base_dir = cont_base;
    cfg.file_name = "continuous.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // no drop summary
    NX_CHECK(cont.initialize(cfg).has_value());
    wait_writer(cont);

    constexpr int kRecords = 2000;
    constexpr int kMarker = kRecords / 2;
    std::atomic<bool> marker_accepted{false};
    std::jthread producer([&] {
        for (int i = 0; i < kRecords; ++i) {
            cont.info("stream {}", i);
            if (i == kMarker) {
                marker_accepted.store(true, std::memory_order_release);
            }
        }
    });
    for (int i = 0; i < 5000 && !marker_accepted.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(marker_accepted.load(std::memory_order_acquire));

    // The producer is still running: a target-less barrier would starve here.
    const auto started = std::chrono::steady_clock::now();
    const core::Status first = cont.flush();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario logging/file-logger#Continuous production does not extend the barrier
    NX_CHECK(first.has_value());
    NX_CHECK(elapsed < std::chrono::seconds(2));

    char path[560];
    std::snprintf(path, sizeof path, "%s/continuous.jsonl", cont_base);
    alignas(64) static char content[1 << 20];
    const std::size_t mid = read_whole_file(path, content);
    NX_CHECK(mid != SIZE_MAX);
    // The marker accepted before the barrier is already durable.
    NX_CHECK(std::string_view(content, mid).find("stream 1000\"}") != std::string_view::npos);

    producer.join();
    // Later records are handled by the next flush: every accepted record is
    // durable and none was lost.
    NX_CHECK(cont.flush().has_value());
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords));
    NX_CHECK(cont.quiesce().has_value());

    std::error_code ignored;
    std::filesystem::remove_all(cont_base, ignored);
    std::printf("file_continuous_flush: marker durable without the escape hatch, tail next\n");
}

/// Batched writes cross the 16 KiB batch buffer; every line stays complete.
void test_file_logger_batch_lines_complete() {
    const std::string base = fresh_path("file-batch-lines");
    static FileLogger<512, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "batch-complete";
    cfg.base_dir = base;
    cfg.file_name = "batch.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    constexpr int kRecords = 200;
    for (int i = 0; i < kRecords; ++i) {
        logger.info("batched record {} padding padding padding padding padding padding padding", i);
    }
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/batch.jsonl", base.c_str());
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords));

    std::ifstream input{path};
    NX_CHECK(input.is_open());
    std::size_t lines = 0;
    bool every_line_complete = true;
    std::string line;
    while (std::getline(input, line)) {
        ++lines;
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("message")) {
            every_line_complete = false;
        }
    }
    // @scenario logging/file-logger#Batched write keeps every line complete
    NX_CHECK(lines == static_cast<std::size_t>(kRecords));
    NX_CHECK(every_line_complete);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Traffic below the configured window budget is accepted and written.
void test_file_logger_within_limit_passes() {
    const std::string base = fresh_path("file-within-limit");
    static FileLogger<1024, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "within";
    cfg.base_dir = base;
    cfg.file_name = "within.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.throttle = nexigen::test_support::throttle_config(true, 5ULL, 1'000'000'000ULL);
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    for (int i = 0; i < 5; ++i) {
        logger.info("within {}", i);
    }
    NX_CHECK(logger.flush().has_value());
    // @scenario logging/file-logger#Within-limit traffic passes
    NX_CHECK(logger.dropped().rate_limited == 0U);
    NX_CHECK(logger.pending_dropped().rate_limited == 0U);
    char path[560];
    std::snprintf(path, sizeof path, "%s/within.jsonl", base.c_str());
    NX_CHECK(file_line_count(path) == 5U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Size-based segment switches stay off the producer path and allocate nothing.
void test_file_logger_size_rotation_producer_hitch() {
    const std::string base = fresh_path("file-size-hitch");
    static FileLogger<2048, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "size-hitch";
    cfg.base_dir = base;
    cfg.file_name = "hitch.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.file.max_file_size_bytes = 256ULL;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    logger.info("warmup line");
    logger.info("trigger segment");
    char segment_one[560];
    std::snprintf(segment_one, sizeof segment_one, "%s/hitch.1.jsonl", base.c_str());
    bool switched = false;
    for (int i = 0; i < 5000 && !switched; ++i) {
        struct stat st{};
        switched = ::stat(segment_one, &st) == 0;
        if (!switched) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(switched);

    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    std::chrono::steady_clock::duration slowest{};
    constexpr int kRecords = 64;
    for (int i = 0; i < kRecords; ++i) {
        const auto started = std::chrono::steady_clock::now();
        logger.info("size hitch record {} padding padding padding padding padding padding", i);
        const auto elapsed = std::chrono::steady_clock::now() - started;
        if (elapsed > slowest) {
            slowest = elapsed;
        }
    }
    NX_CHECK(logger.flush().has_value());
    // @scenario logging/file-logger#Producers observe no size-rotation hitch
    NX_CHECK(slowest < std::chrono::milliseconds(500));
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);
    const std::vector<std::string> files = list_regular_files(base);
    NX_CHECK(files.size() >= 2U);
    NX_CHECK(total_lines(files) == static_cast<std::size_t>(kRecords) + 2U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Cyrillic format strings and arguments survive into the JSONL line.
void test_file_logger_utf8_line_round_trip() {
    const std::string base = fresh_path("file-utf8-round-trip");
    static FileLogger<4096, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "utf8";
    cfg.base_dir = base;
    cfg.file_name = "utf8.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    logger.info("Привет, {}: {}", "мир", "значение");
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/utf8.jsonl", base.c_str());
    char content[4096];
    const std::size_t n = read_whole_file(path, content);
    NX_CHECK(n != SIZE_MAX);
    const std::string_view raw(content, n);
    const nlohmann::json parsed = nlohmann::json::parse(raw, nullptr, false);
    // @scenario logging/file-logger#Non-ASCII payloads are preserved
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    NX_CHECK(raw.find("Привет, мир: значение") != std::string_view::npos);
    if (parsed.is_object()) {
        const std::string message = parsed.at("message").get<std::string>();
        NX_CHECK(message.find("Привет, мир: значение") != std::string::npos);
    }
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// The example's exact Cyrillic debug sentence round-trips through the file.
void test_file_logger_utf8_example_message() {
    const std::string base = fresh_path("file-utf8-example");
    static FileLogger<8192, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "nexigen-example";
    cfg.base_dir = base;
    cfg.file_name = "ex_file_logger.jsonl";
    cfg.policy.initial_level = LogLevel::Debug;
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/ex_file_logger.jsonl", base.c_str());
    char content[4096];
    const std::size_t n = read_whole_file(path, content);
    NX_CHECK(n != SIZE_MAX);
    const std::string_view raw(content, n);
    const nlohmann::json parsed = nlohmann::json::parse(raw, nullptr, false);
    // @scenario logging/file-logger#UTF-8 messages survive the pipeline
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    NX_CHECK(raw.find("Прямой вызов метода debug. Давление: 0.0025") != std::string_view::npos);
    if (parsed.is_object()) {
        const std::string message = parsed.at("message").get<std::string>();
        NX_CHECK(message.find("Прямой вызов метода debug. Давление: 0.0025") != std::string::npos);
    }
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Example-shaped hourly configuration produces the period JSONL file.
void test_file_logger_example_jsonl_produced() {
    const std::string base = fresh_path("file-example-jsonl");
    static FileLogger<16384, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "nexigen-example";
    cfg.base_dir = base;
    cfg.file_name = "ex_file_logger.jsonl";
    cfg.policy.initial_level = LogLevel::Debug;
    cfg.file.rotation.kind = RotationSchedule::Hourly;
    cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    cfg.throttle = nexigen::test_support::throttle_config(true, 4096ULL, 1'000'000'000ULL);
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    logger.info("example accepted record one");
    logger.warning("example accepted record two");
    NX_CHECK(logger.flush().has_value());
    const std::string path = find_period_file(base, "ex_file_logger.jsonl");
    // @scenario logging/file-logger#Configured JSONL file is produced
    NX_CHECK(!path.empty());
    if (!path.empty()) {
        NX_CHECK(file_line_count(path.c_str()) == 2U);
        NX_CHECK(verify_jsonl_message(path, "example accepted record one"));
        NX_CHECK(verify_jsonl_message(path, "example accepted record two"));
    }
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Cold-path reopen verification accepts matching records and detects mismatch.
void test_file_logger_example_cold_path_readback() {
    const std::string base = fresh_path("file-example-readback");
    static FileLogger<16384, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "nexigen-example";
    cfg.base_dir = base;
    cfg.file_name = "readback.jsonl";
    cfg.policy.initial_level = LogLevel::Debug;
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    logger.info("expected cold-path record");
    logger.debug("expected second record {}", 42);
    NX_CHECK(logger.flush().has_value());
    const std::string path = base + "/readback.jsonl";
    // @scenario logging/file-logger#Cold-path read-back verification
    NX_CHECK(verify_jsonl_message(path, "expected cold-path record"));
    NX_CHECK(verify_jsonl_message(path, "expected second record 42"));
    NX_CHECK(!verify_jsonl_message(path, "missing expectation"));
    NX_CHECK(!verify_jsonl_message(base + "/absent.jsonl", "expected cold-path record"));
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Direct sink: calibration change keeps mono_ns and derives UTC; steady state
/// formatting neither samples the wall clock nor allocates.
void test_file_sink_time_base_authority() {
    const std::string base = fresh_path("file-tb-authority");
    chrono::TimeBaseClock::detach();
    const std::string name_a =
        nexigen::tests::publish_test_time_base("file-auth-a", 3'600'000'000'000LL, true);
    NX_CHECK(!name_a.empty());

    nexigen::logging::detail::FileSink::Settings settings{};
    fill_file_sink_settings(settings, base.c_str(), "time.jsonl", RotationSchedule::None);
    nexigen::logging::detail::FileSink sink{settings};
    NX_CHECK(sink.start().has_value());

    LogRecord<128> rec{};
    rec.stamp = Timestamp{2'000'000'000ULL};
    rec.thread_id = 1U;
    rec.level = LogLevel::Info;
    rec.file_name = "src/app.cpp";
    rec.function_name = "void drive()";
    rec.line = 42U;
    rec.fmt = "authority";
    rec.render = &nexigen::logging::detail::render_impl<128U>;

    NX_CHECK(sink.on_event(rec).has_value());
    NX_CHECK(sink.flush().has_value());

    chrono::TimeBaseClock::detach();
    const std::string name_b = nexigen::tests::publish_test_time_base("file-auth-b", 0LL, true);
    NX_CHECK(!name_b.empty());
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    const Status steady = sink.on_event(rec);
    NX_CHECK(steady.has_value());
    NX_CHECK(sink.flush().has_value());
    // @scenario logging/file-logger#Sink does not sample the wall clock
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);

    std::ifstream input{base + "/time.jsonl"};
    NX_CHECK(input.is_open());
    std::string line1;
    std::string line2;
    NX_CHECK(static_cast<bool>(std::getline(input, line1)));
    NX_CHECK(static_cast<bool>(std::getline(input, line2)));
    const nlohmann::json doc1 = nlohmann::json::parse(line1, nullptr, false);
    const nlohmann::json doc2 = nlohmann::json::parse(line2, nullptr, false);
    NX_CHECK(!doc1.is_discarded() && doc1.is_object());
    NX_CHECK(!doc2.is_discarded() && doc2.is_object());
    char expected_a[31];
    char expected_b[31];
    chrono::format_utc_iso8601_ns(2'000'000'000LL + 3'600'000'000'000LL, expected_a);
    chrono::format_utc_iso8601_ns(2'000'000'000LL, expected_b);
    if (doc1.is_object() && doc2.is_object()) {
        // @scenario logging/file-logger#Monotonic instant is the source of truth
        NX_CHECK(doc1.at("mono_ns").get<std::uint64_t>() == 2'000'000'000ULL);
        NX_CHECK(doc2.at("mono_ns").get<std::uint64_t>() == 2'000'000'000ULL);
        NX_CHECK(doc1.at("timestamp").get<std::string>() == std::string_view(expected_a, 30U));
        NX_CHECK(doc2.at("timestamp").get<std::string>() == std::string_view(expected_b, 30U));
    }
    sink.stop();
    chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base();
    reset_path(base);
}

/// A valid background CPU set is applied and its effective mask is reported.
void test_file_logger_pinned_writer_mask() {
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    int cpu = -1;
    if (::sched_getaffinity(0, sizeof allowed, &allowed) == 0) {
        for (int c = 0; c < 64 && cpu < 0; ++c) {
            if (CPU_ISSET(static_cast<std::size_t>(c), &allowed)) {
                cpu = c;
            }
        }
        for (int c = 0; c < CPU_SETSIZE && cpu < 0; ++c) {
            if (CPU_ISSET(static_cast<std::size_t>(c), &allowed) &&
                c <= static_cast<int>(nexigen::runtime::CpuSet::max_cpu_id)) {
                cpu = c;
            }
        }
    }
    NX_CHECK(cpu >= 0);
    if (cpu < 0) {
        return;
    }

    const std::string base = fresh_path("file-pin-mask");
    static FileLogger<8, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "pin";
    cfg.base_dir = base;
    cfg.file_name = "pin.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    nexigen::runtime::CpuSet pinned_cpus{};
    NX_CHECK(pinned_cpus.add(cpu).has_value());
    cfg.worker_thread.set_cpus(pinned_cpus);
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);
    // @scenario logging/file-logger#Pinned writer reports the configured mask
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    NX_CHECK((logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((logger.writer_thread_report().applied() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK(logger.writer_thread_report().failed() == 0U);
    if (cpu < 64) {
        NX_CHECK(logger.writer_mask() == (1ULL << static_cast<unsigned>(cpu)));
    }
    logger.info("pinned writer output");
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/pin.jsonl", base.c_str());
    NX_CHECK(file_line_count(path) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// An empty background pool preserves inherited placement with no pin request.
void test_file_logger_unpinned_inherited_placement() {
    const std::string base = fresh_path("file-unpinned");
    static FileLogger<16, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "unpinned";
    cfg.base_dir = base;
    cfg.file_name = "unpinned.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(cfg.worker_thread.cpus().empty());
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);
    // @scenario logging/file-logger#Unpinned configuration is valid
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    NX_CHECK(logger.writer_thread_report().requested() == 0U);
    NX_CHECK(logger.writer_thread_report().applied() == 0U);
    NX_CHECK(logger.writer_thread_report().failed() == 0U);
    logger.info("unpinned writer output");
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/unpinned.jsonl", base.c_str());
    NX_CHECK(file_line_count(path) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

/// Validated file config initializes without re-running invariants; values and
/// output are identical to the raw compatibility overload.
void test_file_logger_validated_initialize() {
    const std::string base = fresh_path("file-validated");
    FileLogDraft raw{};
    raw.app_name = "validated-app";
    raw.base_dir = base;
    raw.file_name = "validated.jsonl";
    raw.file.rotation.kind = RotationSchedule::None;
    raw.policy.spam_protection.max_messages_per_sec_per_shard = 0U;
    const auto validated = nexigen::logging::make_validated_file_logger_config(raw);
    NX_CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    NX_CHECK(validated->app_name() == raw.app_name);
    NX_CHECK(validated->base_dir() == raw.base_dir);
    NX_CHECK(validated->file_name() == raw.file_name);
    NX_CHECK(validated->worker_thread() == raw.worker_thread);

    static FileLogger<64, 256> logger{};
    // clang-format off
    // @scenario logging/validated-config#Initializers consume validated configs without revalidation
    // clang-format on
    NX_CHECK(logger.initialize(*validated).has_value());
    wait_writer(logger);
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    logger.info("validated file line");
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/validated.jsonl", base.c_str());
    NX_CHECK(std::filesystem::exists(path));
    NX_CHECK(logger.quiesce().has_value());
    NX_CHECK(logger.initialize(*validated).has_value());
    wait_writer(logger);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);

    // Builder validation keeps the same field rejection token.
    static FileLogger<32, 256> second_logger{};
    FileLogDraft bad = raw;
    bad.base_dir.clear();
    std::string_view field{};
    const auto rejected = bad.build(&field);
    expect_invalid(rejected ? Status{} : Status{std::unexpected(rejected.error())});
    NX_CHECK(field == "base_dir");
    NX_CHECK(!second_logger.writer_started());
    // @scenario logging/validated-config#Legacy raw-config initializers delegate safely
    NX_CHECK(second_logger.initialize(*validated).has_value());
    wait_writer(second_logger);
    NX_CHECK(second_logger.quiesce().has_value());
    reset_path(base);
}

void test_file_logger() {
    test_file_logger_validation();
    test_file_logger_happy_path();
    test_file_logger_batch_order();
    test_file_logger_write_failure();
    test_file_sink_skipped_line();
    test_file_sink_stop_drains_without_flush();
    test_file_sink_rotation_failure();
    test_file_sink_size_rotation_failure();
    test_file_logger_throttling();
    test_file_logger_high_cpu();
    test_file_logger_rotation();
    test_file_logger_soak();
    test_file_logger_time_base_source();
    test_file_logger_settings_initialize();
    test_file_logger_continuous_flush();
    test_file_logger_batch_lines_complete();
    test_file_logger_within_limit_passes();
    test_file_logger_size_rotation_producer_hitch();
    test_file_logger_utf8_line_round_trip();
    test_file_logger_utf8_example_message();
    test_file_logger_example_jsonl_produced();
    test_file_logger_example_cold_path_readback();
    test_file_sink_time_base_authority();
    test_file_logger_pinned_writer_mask();
    test_file_logger_unpinned_inherited_placement();
    test_file_logger_validated_initialize();
}
} // namespace

void suite_file_logger() {
    run_suite("file_logger", test_file_logger);
}
