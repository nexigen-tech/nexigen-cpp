// Split from console_logger_test.cpp: nexigen::logging ConsoleLogger.

#include "logging_test_support.hpp"

#include <cerrno>

namespace {

// --- console logger suite (task 4.3 / spec logging/console-logger).

#include <signal.h>

// Drain a pipe to EOF (write ends must be closed by caller first).

void test_console() {
    // Capture stdout/stderr via redirected fds: the console sink writes
    // straight to fd 1/2, so a process-wide dup2 routes the worker thread too.
    int out_pipe[2]{};
    int err_pipe[2]{};
    NX_CHECK(::pipe(out_pipe) == 0);
    NX_CHECK(::pipe(err_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_out >= 0 && saved_err >= 0);
    NX_CHECK(::dup2(out_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(err_pipe[1], STDERR_FILENO) == STDERR_FILENO);

    int storm_accepted = 0;
    int storm_full = 0;
    {
        ConsoleLogger<32, 128> logger{};
        ConsoleLogger<32, 128>::Config cfg{};
        cfg.initial_level = LogLevel::Verbose;
        NX_CHECK(logger.initialize(cfg).has_value());
        for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(logger.writer_started());

        // Routing + content: debug/info -> stdout, warning/fatal -> stderr.
        logger.debug("stdout dbg");
        logger.info("hello out");
        logger.warning("hello err");
        logger.fatal("fatal err");
        // Deferred render (spec console-logger scenarios): float pack and enum.
        logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);
        logger.info("Level is {}", LogLevel::Warning);
        NX_CHECK(logger.flush().has_value());

        // Fill the tiny shard: calls return immediately, drops are counted
        // (the producer never waits on console backpressure).
        const std::uint64_t drops_before = logger.dropped().buffer_full;
        for (int i = 0; i < 64; ++i) {
            logger.info("storm");
        }
        storm_full = static_cast<int>(logger.dropped().buffer_full - drops_before);
        storm_accepted = 64 - storm_full;
        NX_CHECK(storm_accepted + storm_full == 64);
        NX_CHECK(logger.flush().has_value());

        // Logger dump (mandate 9): level + pool shape + counters.
        const std::string dump = logger.to_string();
        NX_CHECK(dump.find("ConsoleLogger(level=verbose") != std::string::npos);
        NX_CHECK(dump.find("shard_capacity=32") != std::string::npos);
        NX_CHECK(dump.find("shards=32") != std::string::npos);

        // Destruction without flush still drains everything accepted.
        {
            ConsoleLogger<16, 128> transient{};
            ConsoleLogger<16, 128>::Config tcfg{};
            tcfg.initial_level = LogLevel::Verbose;
            NX_CHECK(transient.initialize(tcfg).has_value());
            transient.info("destr a");
            transient.info("destr b");
        } // joins here; both lines must be in the pipe
    }

    // Restore the real terminals and close our write ends so readers hit EOF.
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_out);
    ::close(saved_err);
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);

    alignas(64) static char out_buf[1 << 17];
    alignas(64) static char err_buf[1 << 17];
    const std::size_t out_len = read_all(out_pipe[0], out_buf, sizeof out_buf);
    const std::size_t err_len = read_all(err_pipe[0], err_buf, sizeof err_buf);
    ::close(out_pipe[0]);
    ::close(err_pipe[0]);

    // Exactly one line per accepted record (incl. the destructor-drained pair),
    // in FIFO order, with self-descriptive content. The drop summary from
    // flush() may add one extra stderr line (Warning level).
    const std::size_t expected_out = 6 + static_cast<std::size_t>(storm_accepted);
    NX_CHECK(count_char(out_buf, out_len, '\n') == expected_out);
    NX_CHECK(count_char(err_buf, err_len, '\n') >= 2); // 2 user + optional drop summary
    NX_CHECK(std::strstr(out_buf, "stdout dbg") != nullptr);
    NX_CHECK(std::strstr(out_buf, "hello out") != nullptr);
    NX_CHECK(std::strstr(out_buf, "hello err") == nullptr);
    NX_CHECK(std::strstr(out_buf, "destr a") != nullptr);
    NX_CHECK(std::strstr(out_buf, "destr b") != nullptr);
    // rendered deferred formats reached the console exactly (spec scenarios)
    NX_CHECK(std::strstr(out_buf, "Прямой вызов метода debug. Давление: 0.0025") != nullptr);
    NX_CHECK(std::strstr(out_buf, "Level is warning") != nullptr);
    NX_CHECK(std::strstr(err_buf, "hello err") != nullptr);
    NX_CHECK(std::strstr(err_buf, "fatal err") != nullptr);
    NX_CHECK(std::strstr(err_buf, "storm") == nullptr);
    // ordering on the stdout stream
    const char* p_dbg = std::strstr(out_buf, "stdout dbg");
    const char* p_hi = std::strstr(out_buf, "hello out");
    NX_CHECK(p_dbg != nullptr && p_hi != nullptr && p_dbg < p_hi);
    // self-descriptive pieces: lowercase level, basename:line, function
    NX_CHECK(std::strstr(out_buf, " info ") != nullptr);
    NX_CHECK(std::strstr(out_buf, "console_logger_test.cpp:") != nullptr);
    NX_CHECK(std::strstr(out_buf, "test_console") != nullptr);
    // leading monotonic seconds.nanoseconds stamp
    NX_CHECK(out_buf[0] >= '0' && out_buf[0] <= '9');
    NX_CHECK(std::strchr(out_buf, '.') != nullptr);
    std::printf("console: out=%zu B (%zu lines), err=%zu B, storm ok=%d full=%d\n", out_len,
                expected_out, err_len, storm_accepted, storm_full);
}

// --- Closed-stream diagnostics (tasks 3.3/3.4; spec logging/console-logger).

void test_console_write_failure() {
    // Keep the harness on the default disposition: if the worker did not block
    // SIGPIPE, the EPIPE below would terminate the whole test process.
    struct sigaction saved{};
    NX_CHECK(::sigaction(SIGPIPE, nullptr, &saved) == 0);
    struct sigaction dfl{};
    dfl.sa_handler = SIG_DFL;
    dfl.sa_flags = 0;
    NX_CHECK(::sigemptyset(&dfl.sa_mask) == 0);
    NX_CHECK(::sigaction(SIGPIPE, &dfl, nullptr) == 0);

    // A pipe with no reader: every write end returns EPIPE.
    int closed_pipe[2]{};
    NX_CHECK(::pipe(closed_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_out >= 0 && saved_err >= 0);
    NX_CHECK(::dup2(closed_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(closed_pipe[1], STDERR_FILENO) == STDERR_FILENO);
    ::close(closed_pipe[0]);
    ::close(closed_pipe[1]);

    {
        ConsoleLogger<64, 128> logger{};
        ConsoleLogger<64, 128>::Config cfg{};
        cfg.initial_level = LogLevel::Verbose;
        NX_CHECK(logger.initialize(cfg).has_value());
        for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(logger.writer_started());

        // Producers stay unblocked even though every write fails.
        for (int i = 0; i < 8; ++i) {
            logger.info("lost {}", i);
        }
        const core::Status first = logger.flush();
        NX_CHECK(!first.has_value());
        NX_CHECK(first.error() == core::ErrorCode::SystemError);

        // The report is cleared: no write happened between the two flushes.
        const core::Status second = logger.flush();
        NX_CHECK(second.has_value());

        // Warning routes to stderr, which is also closed; the next flush sees it.
        logger.warning("lost warning");
        const core::Status third = logger.flush();
        NX_CHECK(!third.has_value());
        NX_CHECK(third.error() == core::ErrorCode::SystemError);
        NX_CHECK(logger.flush().has_value());

        // Quiescence surfaces the same sink status before joining.
        logger.error("lost error");
        const core::Status quiesced = logger.quiesce();
        NX_CHECK(!quiesced.has_value());
        NX_CHECK(quiesced.error() == core::ErrorCode::SystemError);
    }

    // A second logger proves the closed stream still cannot kill the process.
    {
        ConsoleLogger<32, 128> logger{};
        ConsoleLogger<32, 128>::Config cfg{};
        NX_CHECK(logger.initialize(cfg).has_value());
        for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(logger.writer_started());
        logger.info("still alive");
        NX_CHECK(!logger.flush().has_value());
    }

    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_out);
    ::close(saved_err);
    NX_CHECK(::sigaction(SIGPIPE, &saved, nullptr) == 0);

    std::printf("console_write_failure: EPIPE reported, process survived\n");
}

// --- Uniform settings overload (spec logging/logging-settings "Settings
// initialization is uniform across loggers").

void test_console_settings_initialize() {
    Settings settings{};
    settings.options.initial_log_level = LogLevel::Warning;
    settings.options.worker_poll_interval_us = 2000U;
    settings.options.spam_protection.max_messages_per_sec_per_shard = 500U;

    ConsoleLogger<64, 128> logger{};
    NX_CHECK(logger.initialize(settings).has_value());
    for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.level() == LogLevel::Warning);
    NX_CHECK(logger.quiesce().has_value());

    // Capacity overflow is rejected before the worker starts.
    Settings too_big = settings;
    too_big.ring_capacity_set = true;
    too_big.options.spsc_ring_buffer_capacity = 128U; // > this logger's 64
    ConsoleLogger<64, 128> rejected{};
    const Status status = rejected.initialize(too_big);
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == ErrorCode::InvalidArgument);
    NX_CHECK(!rejected.writer_started());

    std::printf("console_settings: uniform settings overload and capacity rejection verified\n");
}

// --- JSON formatter suite (task 5.4 / spec logging/file-logger schema).

// --- continuous production does not extend the barrier (change
// fix-flush-control-plane, task 3.2): the marker accepted before the barrier is
// visible on the stream when `flush()` returns, and records accepted afterwards
// are handled by the next flush.
void test_console_continuous_flush() {
    int out_pipe[2]{};
    NX_CHECK(::pipe(out_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(out_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);

    alignas(64) static char out_buf[1 << 20];
    std::mutex buf_mutex;
    std::size_t total = 0;
    // A concurrency reader keeps the pipe from filling: a full pipe would block
    // the worker's write and turn any barrier into the escape hatch.
    std::jthread reader([&] {
        char chunk[4096];
        for (;;) {
            const ssize_t got = ::read(out_pipe[0], chunk, sizeof chunk);
            if (got > 0) {
                std::lock_guard<std::mutex> lock{buf_mutex};
                const std::size_t count = static_cast<std::size_t>(got);
                if (total + count <= sizeof out_buf) {
                    std::memcpy(out_buf + total, chunk, count);
                    total += count;
                }
                continue;
            }
            if (got < 0 && errno == EINTR) {
                continue;
            }
            break; // EOF: the write end was closed
        }
    });
    {
        static ConsoleLogger<4096, 128> logger{};
        ConsoleLogger<4096, 128>::Config cfg{};
        cfg.initial_level = LogLevel::Verbose;
        NX_CHECK(logger.initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(logger.writer_started());

        constexpr int kRecords = 2000;
        constexpr int kMarker = kRecords / 2;
        std::atomic<bool> marker_accepted{false};
        std::jthread producer([&] {
            for (int i = 0; i < kRecords; ++i) {
                logger.info("stream {}", i);
                if (i == kMarker) {
                    marker_accepted.store(true, std::memory_order_release);
                }
            }
        });
        for (int i = 0; i < 5000 && !marker_accepted.load(std::memory_order_acquire); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(marker_accepted.load(std::memory_order_acquire));

        // The producer is still running: the barrier must not wait for it.
        const auto started = std::chrono::steady_clock::now();
        const core::Status first = logger.flush();
        const auto elapsed = std::chrono::steady_clock::now() - started;
        NX_CHECK(first.has_value());
        NX_CHECK(elapsed < std::chrono::seconds(2));

        // The marker accepted before the barrier is already on the stream; the
        // reader thread may lag the successful write by a scheduling step.
        bool marker_visible = false;
        for (int i = 0; i < 2000 && !marker_visible; ++i) {
            {
                std::lock_guard<std::mutex> lock{buf_mutex};
                marker_visible =
                    std::string_view(out_buf, total).find("stream 1000") != std::string_view::npos;
            }
            if (!marker_visible) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        NX_CHECK(marker_visible);

        producer.join();
        NX_CHECK(logger.flush().has_value()); // next flush carries the tail
        NX_CHECK(logger.quiesce().has_value());
    } // logger quiesced: no worker can write after this point

    // Restore the terminal, close the write end, and let the reader hit EOF.
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    ::close(saved_out);
    ::close(out_pipe[1]);
    reader.join();
    ::close(out_pipe[0]);
    {
        std::lock_guard<std::mutex> lock{buf_mutex};
        out_buf[total] = '\0';
        NX_CHECK(count_char(out_buf, total, '\n') == 2000U);
        NX_CHECK(std::strstr(out_buf, "stream 1999") != nullptr);
    }
    std::printf("console_continuous_flush: marker visible before return, tail on next flush\n");
}

} // namespace

void suite_console() {
    run_suite("console", test_console);
    run_suite("console_write_failure", test_console_write_failure);
    run_suite("console_settings", test_console_settings_initialize);
    run_suite("console_continuous_flush", test_console_continuous_flush);
}
