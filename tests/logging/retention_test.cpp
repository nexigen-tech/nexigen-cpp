// nexigen::logging — bounded file retention on the FileSink writer thread
// (change logging-file-retention-placement; spec logging/file-logger and
// logging/config-json).

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

using detail::FileSink;

[[nodiscard]] bool path_exists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

[[nodiscard]] bool is_symlink_path(const std::string& path) {
    std::error_code error;
    return std::filesystem::is_symlink(path, error);
}

void prepare_dir(const std::string& dir) {
    reset_path(dir);
    NX_CHECK(::mkdir(dir.c_str(), 0755) == 0);
}

void set_mtime(const std::string& path, std::time_t seconds, long nanoseconds = 0L) {
    const timespec times[2] = {{seconds, nanoseconds}, {seconds, nanoseconds}};
    NX_CHECK(::utimensat(AT_FDCWD, path.c_str(), times, 0) == 0);
}

void seed_file(const std::string& dir, const std::string& name, std::size_t bytes,
               std::time_t seconds, long nanoseconds = 0L) {
    const std::string path = dir + "/" + name;
    write_text(path, std::string(bytes, 'x'));
    set_mtime(path, seconds, nanoseconds);
}

[[nodiscard]] FileSink::Settings
sink_settings(const std::string& base, const char* file_name = "app.jsonl",
              RotationSchedule kind = RotationSchedule::None, std::uint64_t custom_ns = 0,
              std::uint64_t max_file_size = 0, std::uint32_t max_files = 0,
              std::uint64_t max_total_bytes = 0) {
    FileSink::Settings settings{};
    std::snprintf(settings.app, sizeof settings.app, "%s", "ret");
    settings.app_len = std::strlen(settings.app);
    std::snprintf(settings.base_dir, sizeof settings.base_dir, "%s", base.c_str());
    settings.base_len = std::strlen(settings.base_dir);
    std::snprintf(settings.file_name, sizeof settings.file_name, "%s", file_name);
    settings.file_name_len = std::strlen(settings.file_name);
    settings.kind = kind;
    settings.custom_ns = custom_ns;
    settings.max_file_size_bytes = max_file_size;
    settings.max_files = max_files;
    settings.max_total_bytes = max_total_bytes;
    return settings;
}

[[nodiscard]] LogRecord<128> retention_record(Timestamp stamp, const char* fmt) {
    LogRecord<128> rec{};
    rec.stamp = stamp;
    rec.thread_id = 1U;
    rec.level = LogLevel::Info;
    rec.file_name = "retention_test.cpp";
    rec.function_name = "retention";
    rec.line = 42U;
    rec.fmt = fmt;
    rec.render = &detail::render_impl<128U>;
    return rec;
}

void test_retention_config_round_trip() {
    FileLogDraft defaults{};
    // @scenario logging/file-logger#Defaults disable retention
    NX_CHECK(defaults.file.max_files == 0U);
    NX_CHECK(defaults.file.max_total_bytes == 0ULL);
    NX_CHECK(defaults.to_string().find("max_files=0") != std::string::npos);
    NX_CHECK(defaults.to_string().find("max_total_bytes=0") != std::string::npos);
    NX_CHECK(std::format("{}", defaults) == defaults.to_string());

    FileLogDraft cfg{};
    cfg.file.max_files = 8U;
    cfg.file.max_total_bytes = 512ULL * 1024ULL * 1024ULL;
    NX_CHECK(cfg.worker_thread.set_name("file-ret").has_value());
    nexigen::runtime::CpuSet worker_cpus{};
    NX_CHECK(worker_cpus.add(1).has_value());
    NX_CHECK(worker_cpus.add(2).has_value());
    cfg.worker_thread.set_cpus(worker_cpus);
    NX_CHECK(
        cfg.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 5).has_value());
    cfg.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);

    nlohmann::json document;
    to_json(document, cfg);
    FileLogDraft parsed{};
    // @scenario logging/file-logger#Retention config round-trips
    from_json(document, parsed);
    NX_CHECK(parsed.file.max_files == cfg.file.max_files);
    NX_CHECK(parsed.file.max_total_bytes == cfg.file.max_total_bytes);
    NX_CHECK(parsed.worker_thread == cfg.worker_thread);
    NX_CHECK(std::format("{}", cfg) == cfg.to_string());
    NX_CHECK(cfg.to_string().find("max_files=8") != std::string::npos);
    NX_CHECK(cfg.to_string().find("max_total_bytes=536870912") != std::string::npos);
    NX_CHECK(cfg.to_string().find("worker_thread=ThreadSpec(") != std::string::npos);
}

void test_retention_startup_max_files() {
    const std::string base = fresh_path("retention-startup-files");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 64U, 1'700'000'100);
    seed_file(base, "app.1.jsonl", 64U, 1'700'000'200);
    seed_file(base, "app.2.jsonl", 64U, 1'700'000'300);
    seed_file(base, "app.3.jsonl", 64U, 1'700'000'400);

    FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 0, 2U, 0)};
    const std::size_t allocations_before = g_alloc_used;
    // @scenario logging/file-logger#Startup prunes stale files
    NX_CHECK(sink.start().has_value());
    NX_CHECK(g_alloc_used == allocations_before);
    NX_CHECK(sink.flush().has_value());
    NX_CHECK(path_exists(base + "/app.jsonl")); // active kept even though oldest
    NX_CHECK(!path_exists(base + "/app.1.jsonl"));
    NX_CHECK(!path_exists(base + "/app.2.jsonl"));
    NX_CHECK(path_exists(base + "/app.3.jsonl"));
    sink.stop();
    reset_path(base);

    // Equal mtimes fall back to the segment index tie-break.
    const std::string tie_base = fresh_path("retention-tie-break");
    prepare_dir(tie_base);
    seed_file(tie_base, "app.jsonl", 16U, 1'700'000'500);
    seed_file(tie_base, "app.1.jsonl", 16U, 1'700'000'400);
    seed_file(tie_base, "app.2.jsonl", 16U, 1'700'000'400);
    FileSink tie_sink{sink_settings(tie_base, "app.jsonl", RotationSchedule::None, 0, 0, 2U, 0)};
    NX_CHECK(tie_sink.start().has_value());
    NX_CHECK(tie_sink.flush().has_value());
    NX_CHECK(path_exists(tie_base + "/app.jsonl"));
    NX_CHECK(!path_exists(tie_base + "/app.1.jsonl"));
    NX_CHECK(path_exists(tie_base + "/app.2.jsonl"));
    tie_sink.stop();
    reset_path(tie_base);
}

void test_retention_startup_bytes_and_combined() {
    const std::string base = fresh_path("retention-startup-bytes");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 100U, 1'700'000'100);
    seed_file(base, "app.1.jsonl", 100U, 1'700'000'200);
    seed_file(base, "app.2.jsonl", 100U, 1'700'000'300);
    seed_file(base, "app.3.jsonl", 100U, 1'700'000'400);

    FileSink bytes_sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 0, 0, 250ULL)};
    NX_CHECK(bytes_sink.start().has_value());
    NX_CHECK(bytes_sink.flush().has_value());
    NX_CHECK(path_exists(base + "/app.jsonl"));
    NX_CHECK(!path_exists(base + "/app.1.jsonl"));
    NX_CHECK(!path_exists(base + "/app.2.jsonl"));
    NX_CHECK(path_exists(base + "/app.3.jsonl"));
    bytes_sink.stop();
    reset_path(base);

    const std::string combined = fresh_path("retention-startup-combined");
    prepare_dir(combined);
    seed_file(combined, "app.jsonl", 100U, 1'700'000'100);
    seed_file(combined, "app.1.jsonl", 100U, 1'700'000'200);
    seed_file(combined, "app.2.jsonl", 100U, 1'700'000'300);
    seed_file(combined, "app.3.jsonl", 100U, 1'700'000'400);
    seed_file(combined, "app.4.jsonl", 100U, 1'700'000'500);
    FileSink combined_sink{
        sink_settings(combined, "app.jsonl", RotationSchedule::None, 0, 0, 4U, 250ULL)};
    NX_CHECK(combined_sink.start().has_value());
    NX_CHECK(combined_sink.flush().has_value());
    NX_CHECK(path_exists(combined + "/app.jsonl"));
    NX_CHECK(!path_exists(combined + "/app.1.jsonl"));
    NX_CHECK(!path_exists(combined + "/app.2.jsonl"));
    NX_CHECK(!path_exists(combined + "/app.3.jsonl"));
    NX_CHECK(path_exists(combined + "/app.4.jsonl"));
    combined_sink.stop();
    reset_path(combined);
}

void test_retention_zero_limits_legacy() {
    const std::string base = fresh_path("retention-zero");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 32U, 1'700'000'100);
    seed_file(base, "app.1.jsonl", 32U, 1'700'000'200);
    seed_file(base, "app.2.jsonl", 32U, 1'700'000'300);

    FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 0, 0U, 0ULL)};
    // @scenario logging/file-logger#Zero limits preserve legacy behavior
    NX_CHECK(sink.start().has_value());
    NX_CHECK(sink.flush().has_value());
    NX_CHECK(path_exists(base + "/app.jsonl"));
    NX_CHECK(path_exists(base + "/app.1.jsonl"));
    NX_CHECK(path_exists(base + "/app.2.jsonl"));
    sink.stop();
    reset_path(base);
}

void test_retention_foreign_files_and_symlinks() {
    const std::string base = fresh_path("retention-foreign");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 64U, 1'700'000'100);
    seed_file(base, "app.1.jsonl", 64U, 1'700'000'200);
    seed_file(base, "app.2.jsonl", 64U, 1'700'000'300);

    const std::vector<std::string> foreign{
        "other.jsonl",
        "app.0.jsonl",
        "app.01.jsonl",
        "app.+1.jsonl",
        "app.-1.jsonl",
        "app.1.jsonl.bak",
        "app.1.txt",
        "app..jsonl",
        "app.x.jsonl",
        "app.1.jsonl.tmp",
        "app.1 .jsonl",
        "app.1.jsonl ",
        "app.99999999999999999999.jsonl",
    };
    for (const std::string& name : foreign) {
        seed_file(base, name, 8U, 1'700'000'150);
    }
    const std::string target = base + "/target.txt";
    write_text(target, "target\n");
    set_mtime(target, 1'700'000'050);
    NX_CHECK(::mkdir((base + "/app.3.jsonl").c_str(), 0755) == 0);
    NX_CHECK(::symlink(target.c_str(), (base + "/app.4.jsonl").c_str()) == 0);
    NX_CHECK(::symlink("/tmp/opencode/nexigen-missing-target", (base + "/app.5.jsonl").c_str()) ==
             0);

    FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 0, 1U, 0)};
    // @scenario logging/file-logger#Foreign files and symlinks are untouched
    NX_CHECK(sink.start().has_value());
    NX_CHECK(sink.flush().has_value());
    NX_CHECK(path_exists(base + "/app.jsonl"));
    NX_CHECK(!path_exists(base + "/app.1.jsonl"));
    NX_CHECK(!path_exists(base + "/app.2.jsonl"));
    for (const std::string& name : foreign) {
        NX_CHECK(path_exists(base + "/" + name));
    }
    NX_CHECK(path_exists(target));
    NX_CHECK(std::filesystem::is_directory(base + "/app.3.jsonl"));
    NX_CHECK(is_symlink_path(base + "/app.4.jsonl"));
    NX_CHECK(is_symlink_path(base + "/app.5.jsonl"));
    sink.stop();
    reset_path(base);
}

void test_retention_active_alone_over_cap() {
    const std::string base = fresh_path("retention-active-over-cap");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 500U, 1'700'000'100);

    FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 64U, 1U, 100ULL)};
    // @scenario logging/file-logger#Active file alone over cap is kept
    NX_CHECK(sink.start().has_value());
    NX_CHECK(path_exists(base + "/app.jsonl"));
    NX_CHECK(sink.flush().has_value()); // no deletion attempted; clean flush

    const Timestamp now = Timestamp::now().value_or(Timestamp{0});
    const LogRecord<128> rec =
        retention_record(now, "next segment rotates the oversized active file");
    NX_CHECK(sink.on_event(rec).has_value());
    NX_CHECK(sink.flush().has_value());
    NX_CHECK(!path_exists(base + "/app.jsonl"));
    NX_CHECK(path_exists(base + "/app.1.jsonl"));
    NX_CHECK(file_line_count((base + "/app.1.jsonl").c_str()) == 1U);
    sink.stop();
    reset_path(base);
}

void test_retention_size_rotation_oldest_first() {
    const std::string base = fresh_path("retention-size-rotation");
    prepare_dir(base);
    FileSink sink{sink_settings(base, "sz.jsonl", RotationSchedule::None, 0, 64U, 3U, 0)};
    NX_CHECK(sink.start().has_value());
    const Timestamp now = Timestamp::now().value_or(Timestamp{0});
    for (int i = 0; i < 8; ++i) {
        const LogRecord<128> rec = retention_record(now, "rotation record payload padding padding");
        // @scenario logging/file-logger#Size rotation triggers oldest-first pruning
        NX_CHECK(sink.on_event(rec).has_value());
        sink.on_batch_end();
    }
    NX_CHECK(sink.flush().has_value());
    const std::vector<std::string> files = list_regular_files(base);
    NX_CHECK(files.size() == 3U);
    NX_CHECK(has_basename(files, "sz.5.jsonl"));
    NX_CHECK(has_basename(files, "sz.6.jsonl"));
    NX_CHECK(has_basename(files, "sz.7.jsonl"));
    NX_CHECK(!has_basename(files, "sz.jsonl"));
    NX_CHECK(!has_basename(files, "sz.4.jsonl"));
    sink.stop();
    reset_path(base);
}

void test_retention_period_directory_grammar() {
    auto check_schedule = [](RotationSchedule kind, std::uint64_t custom_ns,
                             const std::vector<std::string>& recognized,
                             const std::vector<std::string>& ignored,
                             const std::string& symlink_label) {
        const std::string base = fresh_path("retention-period-grammar");
        prepare_dir(base);
        for (const std::string& label : recognized) {
            const std::string dir = base + "/" + label;
            NX_CHECK(::mkdir(dir.c_str(), 0755) == 0);
            seed_file(dir, "app.jsonl", 32U, 1'700'000'100);
            seed_file(dir, "app.1.jsonl", 32U, 1'700'000'200);
        }
        for (const std::string& label : ignored) {
            const std::string dir = base + "/" + label;
            NX_CHECK(::mkdir(dir.c_str(), 0755) == 0);
            seed_file(dir, "app.jsonl", 32U, 1'700'000'100);
        }
        const std::string target = base + "/symlink-target";
        NX_CHECK(::mkdir(target.c_str(), 0755) == 0);
        seed_file(target, "app.jsonl", 32U, 1'700'000'100);
        NX_CHECK(::symlink(target.c_str(), (base + "/" + symlink_label).c_str()) == 0);
        const std::string regular_label = base + "/regular-label";
        write_text(regular_label, "not a directory\n");

        FileSink sink{sink_settings(base, "app.jsonl", kind, custom_ns, 0, 1U, 0)};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.flush().has_value());
        for (const std::string& label : recognized) {
            NX_CHECK(!path_exists(base + "/" + label + "/app.jsonl"));
            NX_CHECK(!path_exists(base + "/" + label + "/app.1.jsonl"));
        }
        for (const std::string& label : ignored) {
            NX_CHECK(path_exists(base + "/" + label + "/app.jsonl"));
        }
        NX_CHECK(path_exists(target + "/app.jsonl"));
        NX_CHECK(is_symlink_path(base + "/" + symlink_label));
        NX_CHECK(path_exists(regular_label));
        sink.stop();
        reset_path(base);
    };

    check_schedule(RotationSchedule::Daily, 0, {"2020-01-01", "2020-01-02"},
                   {"2020-1-01", "2020-01-1", "2020-13-01", "2020-00-10", "2020-01-00",
                    "2020-01-32", "2020-01-01T00", "epoch-1", "2020-01-01x", "abcd-01-01"},
                   "2001-01-01");
    check_schedule(RotationSchedule::Hourly, 0, {"2020-01-01T10", "2020-01-01T11"},
                   {"2020-01-01T24", "2020-01-01T1", "2020-01-01 10", "2020-01-01", "epoch-1"},
                   "2001-01-01T00");
    check_schedule(RotationSchedule::Custom, 1'000'000'000ULL, {"epoch-10", "epoch--1"},
                   {"epoch-+1", "epoch-01", "epoch-0x", "epoch-1x", "epoch-", "epoch--0",
                    "epoch-99999999999999999999", "2020-01-01"},
                   "epoch-99");
}

void test_retention_scheduled_rotation_prunes_across_dirs() {
    const std::string base = fresh_path("retention-scheduled");
    prepare_dir(base);
    const std::string notes = base + "/notes";
    NX_CHECK(::mkdir(notes.c_str(), 0755) == 0);
    seed_file(notes, "app.jsonl", 32U, 1'700'000'100);

    FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::Daily, 0, 0, 2U, 0)};
    NX_CHECK(sink.start().has_value());
    const Timestamp first = Timestamp::now().value_or(Timestamp{0});
    const std::uint64_t mono0 = first.nanoseconds();
    constexpr std::uint64_t day_ns = 86'400'000'000'000ULL;
    auto label_for = [](std::int64_t utc_ns) {
        char label[64]{};
        const std::size_t len = detail::period_label(RotationSchedule::Daily, 0, utc_ns, label);
        NX_CHECK(len == 10U);
        return std::string(label, len);
    };
    const auto utc0 = chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(mono0));
    NX_CHECK(utc0.has_value());
    if (!utc0.has_value()) {
        sink.stop();
        reset_path(base);
        return;
    }
    const std::string day0 = label_for(*utc0);
    const std::string day1 = label_for(*utc0 + static_cast<std::int64_t>(day_ns));
    const std::string day2 = label_for(*utc0 + static_cast<std::int64_t>(2ULL * day_ns));

    const LogRecord<128> rec0 = retention_record(first, "day zero");
    const LogRecord<128> rec1 = retention_record(Timestamp{mono0 + day_ns}, "day one");
    const LogRecord<128> rec2 = retention_record(Timestamp{mono0 + 2ULL * day_ns}, "day two");
    NX_CHECK(sink.on_event(rec0).has_value());
    NX_CHECK(sink.on_event(rec1).has_value());
    NX_CHECK(sink.on_event(rec2).has_value());
    NX_CHECK(sink.flush().has_value());

    // @scenario logging/file-logger#Scheduled rotation prunes across period directories
    NX_CHECK(!path_exists(base + "/" + day0 + "/app.jsonl"));
    NX_CHECK(path_exists(base + "/" + day1 + "/app.jsonl"));
    NX_CHECK(path_exists(base + "/" + day2 + "/app.jsonl"));
    NX_CHECK(path_exists(notes + "/app.jsonl"));
    sink.stop();
    reset_path(base);
}

void test_retention_errors_latch_on_next_flush() {
    // Unlink failure: read-only directory with an existing writable active file.
    const std::string base = fresh_path("retention-unlink-error");
    prepare_dir(base);
    seed_file(base, "app.jsonl", 16U, 1'700'000'400);
    seed_file(base, "app.1.jsonl", 16U, 1'700'000'100);
    NX_CHECK(::chmod(base.c_str(), 0555) == 0);
    {
        FileSink sink{sink_settings(base, "app.jsonl", RotationSchedule::None, 0, 0, 1U, 0)};
        // @scenario logging/file-logger#Retention errors latch on next flush
        NX_CHECK(sink.start().has_value());
        NX_CHECK(path_exists(base + "/app.1.jsonl"));
        const Timestamp now = Timestamp::now().value_or(Timestamp{0});
        const LogRecord<128> rec = retention_record(now, "record survives retention error");
        NX_CHECK(sink.on_event(rec).has_value());
        const Status first_flush = sink.flush();
        NX_CHECK(!first_flush.has_value());
        if (!first_flush.has_value()) {
            NX_CHECK(first_flush.error() == ErrorCode::SystemError);
        }
        NX_CHECK(sink.flush().has_value());
        const std::string active = base + "/app.jsonl";
        NX_CHECK(file_line_count(active.c_str()) == 1U);
        NX_CHECK(sink.on_event(rec).has_value());
        NX_CHECK(sink.flush().has_value());
        NX_CHECK(file_line_count(active.c_str()) == 2U);
        sink.stop();
    }
    NX_CHECK(::chmod(base.c_str(), 0755) == 0);
    reset_path(base);

    // Scan failure: a recognized period directory that cannot be opened.
    const std::string scan_base = fresh_path("retention-scan-error");
    prepare_dir(scan_base);
    // A distinct recognized hour label from the current one.
    const std::string scan_dir = scan_base + "/2020-01-01T00";
    NX_CHECK(::mkdir(scan_dir.c_str(), 0755) == 0);
    seed_file(scan_dir, "app.jsonl", 16U, 1'700'000'100);
    NX_CHECK(::chmod(scan_dir.c_str(), 0000) == 0);
    {
        FileSink sink{sink_settings(scan_base, "app.jsonl", RotationSchedule::Hourly, 0, 0, 1U, 0)};
        NX_CHECK(sink.start().has_value());
        const Status flushed = sink.flush();
        NX_CHECK(!flushed.has_value());
        if (!flushed.has_value()) {
            NX_CHECK(flushed.error() == ErrorCode::SystemError);
        }
        sink.stop();
    }
    NX_CHECK(::chmod(scan_dir.c_str(), 0755) == 0);
    NX_CHECK(path_exists(scan_dir + "/app.jsonl"));
    reset_path(scan_base);

    // Entry-stat failure: the recognized directory is readable (opendir and
    // readdir succeed) but not searchable, so lstat on the matching entry fails.
    const std::string stat_base = fresh_path("retention-stat-error");
    prepare_dir(stat_base);
    const std::string stat_dir = stat_base + "/2020-01-01T00";
    NX_CHECK(::mkdir(stat_dir.c_str(), 0755) == 0);
    seed_file(stat_dir, "app.jsonl", 16U, 1'700'000'100);
    NX_CHECK(::chmod(stat_dir.c_str(), 0400) == 0);
    {
        FileSink sink{sink_settings(stat_base, "app.jsonl", RotationSchedule::Hourly, 0, 0, 1U, 0)};
        NX_CHECK(sink.start().has_value());
        const Status flushed = sink.flush();
        NX_CHECK(!flushed.has_value());
        if (!flushed.has_value()) {
            NX_CHECK(flushed.error() == ErrorCode::SystemError);
        }
        sink.stop();
    }
    NX_CHECK(::chmod(stat_dir.c_str(), 0755) == 0);
    NX_CHECK(path_exists(stat_dir + "/app.jsonl"));
    reset_path(stat_base);
}

void test_producers_observe_no_retention_work() {
    const std::string base = fresh_path("retention-producer");
    prepare_dir(base);
    static FileLogger<64, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "ret";
    cfg.base_dir = base;
    cfg.file_name = "stream.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.file.max_file_size_bytes = 256U;
    cfg.file.max_files = 2U;
    NX_CHECK(logger.initialize(cfg).has_value());
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    std::chrono::steady_clock::duration slowest{};
    for (int i = 0; i < 120; ++i) {
        const auto start = std::chrono::steady_clock::now();
        logger.info("producer {} across rotation and retention", i);
        const auto elapsed = std::chrono::steady_clock::now() - start;
        if (elapsed > slowest) {
            slowest = elapsed;
        }
    }
    // @scenario logging/file-logger#Producers observe no retention work
    NX_CHECK(slowest < std::chrono::milliseconds(250));
    NX_CHECK(logger.flush().has_value());
    const std::vector<std::string> files = list_regular_files(base);
    NX_CHECK(files.size() <= 2U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

} // namespace

void suite_retention_config() {
    run_suite("retention_config", test_retention_config_round_trip);
}

void suite_retention_startup() {
    run_suite("retention_startup_files", test_retention_startup_max_files);
    run_suite("retention_startup_bytes", test_retention_startup_bytes_and_combined);
    run_suite("retention_zero_limits", test_retention_zero_limits_legacy);
    run_suite("retention_foreign_files", test_retention_foreign_files_and_symlinks);
    run_suite("retention_active_over_cap", test_retention_active_alone_over_cap);
}

void suite_retention_rotation() {
    run_suite("retention_size_rotation", test_retention_size_rotation_oldest_first);
    run_suite("retention_period_grammar", test_retention_period_directory_grammar);
    run_suite("retention_scheduled_rotation", test_retention_scheduled_rotation_prunes_across_dirs);
}

void suite_retention_errors() {
    run_suite("retention_errors", test_retention_errors_latch_on_next_flush);
    run_suite("retention_producer", test_producers_observe_no_retention_work);
}
