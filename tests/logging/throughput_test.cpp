// nexigen::logging end-to-end throughput benchmarks (change
// add-logging-throughput-and-batching, design D4; console and fixture cleanup
// from change logging-throughput-followups).
//
// Measures a temporary FileLogger and a ConsoleLogger through the whole
// producer -> ring -> background worker -> sink path, prints records/s, and
// under the strict Release/RelWithDebInfo configuration asserts a conservative
// floor. Debug/sanitizer builds only print the number: instrumented timings are
// not representative of the batched syscall path.
//
// FileSink batching means the worker combines complete JSON lines into one
// `write` attempt (up to 16 KiB or the batch boundary), so this benchmark
// captures the syscall reduction that the per-record write path lacked.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace {

/// Records emitted in the measured window. The ring can hold the whole burst,
/// so the producer never drops and the measurement covers the sink path.
constexpr std::uint64_t kRecords = 100'000;
/// Strict-configuration floor (records/s). Locally measured throughput is
/// ~3.5–4.1M records/s (up to ~4.3M on quieter runs), so 1M keeps more than 3x
/// headroom while still catching a return to per-record writes or a broken
/// worker loop. The printed number remains the useful benchmark.
[[maybe_unused]] constexpr std::uint64_t kFloorRecordsPerSecond = 1'000'000;
/// Strict-configuration console floor (records/s). The console path is
/// syscall-bound (one `write` per line), so the gate is deliberately
/// conservative; the printed number is the useful benchmark.
[[maybe_unused]] constexpr std::uint64_t kConsoleFloorRecordsPerSecond = 100'000;

/// @brief Scope guard routing fd 1 to `/dev/null` for a measured window.
///
/// The console sink writes raw fd 1, and the worker thread shares the process
/// descriptor table, so one `dup2` redirects the whole measured span. The guard
/// restores the original descriptor on every exit path, including a failed
/// check, so the harness never keeps printing into the void.
class StdoutToDevNull {
public:
    StdoutToDevNull() noexcept {
        devnull_ = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
        if (devnull_ < 0) {
            return;
        }
        saved_ = ::dup(STDOUT_FILENO);
        if (saved_ < 0) {
            return;
        }
        active_ = (::dup2(devnull_, STDOUT_FILENO) == STDOUT_FILENO);
    }
    StdoutToDevNull(const StdoutToDevNull&) = delete;
    StdoutToDevNull& operator=(const StdoutToDevNull&) = delete;
    ~StdoutToDevNull() {
        if (active_) {
            static_cast<void>(::dup2(saved_, STDOUT_FILENO));
        }
        if (saved_ >= 0) {
            ::close(saved_);
        }
        if (devnull_ >= 0) {
            ::close(devnull_);
        }
    }
    [[nodiscard]] bool active() const noexcept { return active_; }

private:
    int saved_ = -1;
    int devnull_ = -1;
    bool active_ = false;
};

void test_throughput() {
    // Collision-free fixture: a stale entry from a crashed run is removed first.
    const std::string base = fresh_path("throughput-file");

    // One shard big enough for the measured burst: no buffer-full drops, so
    // `kRecords` is exactly the end-to-end work the worker performs.
    static FileLogger<131072, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "tput";
    cfg.base_dir = base;
    cfg.file_name = "app.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // no rate limiting
    NX_CHECK(logger.initialize(cfg).has_value());
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);

    // Warm the TLS shard registration and the formatting/write path.
    logger.info("throughput warmup");
    NX_CHECK(logger.flush().has_value());
    const std::uint64_t drops_before = logger.dropped().buffer_full;

    const auto started = std::chrono::steady_clock::now();
    for (std::uint64_t i = 0; i < kRecords; ++i) {
        logger.info("throughput payload {}", i);
    }
    const Status flushed = logger.flush();
    const auto finished = std::chrono::steady_clock::now();
    NX_CHECK(flushed.has_value());
    NX_CHECK(logger.dropped().buffer_full == drops_before); // whole burst fit

    const double seconds = std::chrono::duration<double>(finished - started).count();
    const double records_per_second = seconds > 0.0 ? static_cast<double>(kRecords) / seconds : 0.0;
    std::printf("throughput: file %.0f records/s (%llu records in %.3f s)\n", records_per_second,
                static_cast<unsigned long long>(kRecords), seconds);

    char path[560];
    std::snprintf(path, sizeof path, "%s/app.jsonl", base.c_str());
    // Every emitted record plus the warmup line; batching never splits or loses
    // a line.
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords) + 1U);
    NX_CHECK(logger.quiesce().has_value());

#if defined(NEXIGEN_LOGGING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    NX_CHECK(records_per_second >= static_cast<double>(kFloorRecordsPerSecond));
#else
    NX_CHECK(records_per_second > 0.0); // non-gated: print-only correctness
#endif

    reset_path(base);
    std::error_code ignored;
    NX_CHECK(!std::filesystem::exists(base, ignored)); // fixture cleaned up
}

/// @brief End-to-end console throughput: producer -> ring -> worker -> raw fd 1.
///
/// `ConsoleLogger<131072, 128, 1>` formats every message on the worker and
/// writes one line per record; fd 1 is `/dev/null` for the measured window so
/// the number depends on formatting and the write syscall, not a terminal.
void test_console_throughput() {
    // One shard big enough for the measured burst: no drops, so `kRecords` is
    // exactly the work the worker performs.
    static ConsoleLogger<131072, 128, 1> logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Info;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // no rate limiting
    NX_CHECK(logger.initialize(cfg).has_value());
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());

    double records_per_second = 0.0;
    double seconds = 0.0;
    {
        StdoutToDevNull redirect{};
        NX_CHECK(redirect.active());

        // Warm the TLS shard registration and the formatting/write path.
        logger.info("console throughput warmup");
        NX_CHECK(logger.flush().has_value());
        const std::uint64_t drops_before = logger.dropped().buffer_full;

        const auto started = std::chrono::steady_clock::now();
        for (std::uint64_t i = 0; i < kRecords; ++i) {
            logger.info("console throughput payload {}", i);
        }
        const Status flushed = logger.flush();
        const auto finished = std::chrono::steady_clock::now();
        NX_CHECK(flushed.has_value());
        NX_CHECK(logger.dropped().buffer_full == drops_before); // whole burst fit
        NX_CHECK(logger.quiesce().has_value()); // stop the worker while still redirected

        seconds = std::chrono::duration<double>(finished - started).count();
        records_per_second = seconds > 0.0 ? static_cast<double>(kRecords) / seconds : 0.0;
    } // fd 1 restored before the report

    std::printf("throughput: console %.0f records/s (%llu records in %.3f s)\n", records_per_second,
                static_cast<unsigned long long>(kRecords), seconds);

#if defined(NEXIGEN_LOGGING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    NX_CHECK(records_per_second >= static_cast<double>(kConsoleFloorRecordsPerSecond));
#else
    NX_CHECK(records_per_second > 0.0); // non-gated: print-only correctness
#endif
}

} // namespace

void suite_throughput() {
    run_suite("throughput", test_throughput);
    run_suite("throughput_console", test_console_throughput);
}
