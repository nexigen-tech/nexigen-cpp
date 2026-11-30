// nexigen::logging end-to-end throughput benchmark (change
// add-logging-throughput-and-batching; design D4).
//
// Measures a temporary FileLogger through the whole producer -> ring ->
// background worker -> batched file-write path, prints records/s, and under the
// strict Release/RelWithDebInfo configuration asserts a conservative floor.
// Debug/sanitizer builds only print the number: instrumented timings are not
// representative of the batched syscall path.
//
// FileSink batching means the worker combines complete JSON lines into one
// `write` attempt (up to 16 KiB or the batch boundary), so this benchmark
// captures the syscall reduction that the per-record write path lacked.

#include "logging_test_support.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace {

// Sanitizer detection (mirrors the diagnostics/latency harnesses): the numeric
// throughput gate is compiled out under ASan/TSan.
#ifndef NX_SANITIZER_BUILD
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define NX_SANITIZER_BUILD 1
#endif
#endif
#endif
#ifndef NX_SANITIZER_BUILD
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define NX_SANITIZER_BUILD 1
#endif
#endif

/// Records emitted in the measured window. The ring can hold the whole burst,
/// so the producer never drops and the measurement covers the sink path.
constexpr std::uint64_t kRecords = 100'000;
/// Conservative strict-configuration floor (records/s). The printed number is
/// the useful benchmark; the floor only catches a regression from batching or
/// the worker loop.
constexpr std::uint64_t kFloorRecordsPerSecond = 250'000;

void test_throughput() {
    alignas(64) static char base[512];
    std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-throughput-%d", ::getpid());

    // One shard big enough for the measured burst: no buffer-full drops, so
    // `kRecords` is exactly the end-to-end work the worker performs.
    static FileLogger<131072, 128, 1> logger{};
    FileLoggerConfig cfg{};
    cfg.app_name = "tput";
    cfg.base_dir = base;
    cfg.file_name = "app.jsonl";
    cfg.rotation.kind = RotationSchedule::None;
    cfg.spam_protection.max_messages_per_sec_per_shard = 0; // no rate limiting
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
    std::snprintf(path, sizeof path, "%s/app.jsonl", base);
    // Every emitted record plus the warmup line; batching never splits or loses
    // a line.
    NX_CHECK(file_line_count(path) == static_cast<std::size_t>(kRecords) + 1U);
    NX_CHECK(logger.quiesce().has_value());

#if defined(NEXIGEN_LOGGING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    NX_CHECK(records_per_second >= static_cast<double>(kFloorRecordsPerSecond));
#else
    NX_CHECK(records_per_second > 0.0); // non-gated: print-only correctness
#endif

    std::error_code ignored;
    std::filesystem::remove_all(base, ignored);
}

} // namespace

void suite_throughput() {
    run_suite("throughput", test_throughput);
}
