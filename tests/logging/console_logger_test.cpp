// Split from console_logger_test.cpp: nexigen::logging ConsoleLogger.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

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
    int debug_probe_line = 0;
    {
        ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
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
        debug_probe_line = __LINE__ + 1;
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
            ConsoleLogDraft tcfg{};
            tcfg.policy.initial_level = LogLevel::Verbose;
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
    // @scenario logging/console-logger#Ordinary messages go to stdout
    NX_CHECK(std::strstr(out_buf, "hello out") != nullptr);
    NX_CHECK(std::strstr(err_buf, "hello out") == nullptr);
    NX_CHECK(std::strstr(out_buf, "hello err") == nullptr);
    // @scenario logging/console-logger#Destruction does not lose accepted records
    NX_CHECK(std::strstr(out_buf, "destr a") != nullptr);
    NX_CHECK(std::strstr(out_buf, "destr b") != nullptr);
    // rendered deferred formats reached the console exactly (spec scenarios)
    // @scenario logging/console-logger#Enum and float arguments render in the line
    NX_CHECK(std::strstr(out_buf, "Прямой вызов метода debug. Давление: 0.0025") != nullptr);
    // @scenario core/log-level#Level formats inside a log call
    // @scenario logging/console-logger#Levels format directly
    NX_CHECK(std::strstr(out_buf, "Level is warning") != nullptr);
    // @scenario logging/console-logger#Problems go to stderr
    NX_CHECK(std::strstr(err_buf, "hello err") != nullptr);
    NX_CHECK(std::strstr(err_buf, "fatal err") != nullptr);
    NX_CHECK(std::strstr(err_buf, "storm") == nullptr);
    // ordering on the stdout stream
    const char* p_dbg = std::strstr(out_buf, "stdout dbg");
    const char* p_hi = std::strstr(out_buf, "hello out");
    // @scenario logging/console-logger#Records reach the console in FIFO order
    NX_CHECK(p_dbg != nullptr && p_hi != nullptr && p_dbg < p_hi);
    // self-descriptive pieces: lowercase level, basename:line, function
    // @scenario logging/console-logger#Line is self-descriptive
    NX_CHECK(std::strstr(out_buf, " info ") != nullptr);
    NX_CHECK(std::strstr(out_buf, "console_logger_test.cpp:") != nullptr);
    NX_CHECK(std::strstr(out_buf, "test_console") != nullptr);
    char debug_location[64]{};
    std::snprintf(debug_location, sizeof debug_location, "console_logger_test.cpp:%d",
                  debug_probe_line);
    // @scenario logging/logger-concept#Float format call survives the pipeline
    NX_CHECK(std::strstr(out_buf, debug_location) != nullptr);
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
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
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
        // @scenario logging/console-logger#A write failure is reported by the next flush
        NX_CHECK(!first.has_value());
        NX_CHECK(first.error() == core::ErrorCode::SystemError);

        // The report is cleared: no write happened between the two flushes.
        const core::Status second = logger.flush();
        // @scenario logging/console-logger#The failure report is cleared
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
        ConsoleLogDraft cfg{};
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
    settings = settings.with_options(settings.options().with_initial_log_level(LogLevel::Warning));
    settings = settings.with_options(settings.options().with_worker_poll_interval_us(2000U));
    settings = settings.with_options(settings.options().with_spam_protection(
        settings.options().spam_protection().with_max_messages_per_sec_per_shard(500U)));

    ConsoleLogger<64, 128> logger{};
    // @scenario logging/logging-settings#Every logger initializes from the same settings
    NX_CHECK(logger.initialize(settings).has_value());
    for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.level() == LogLevel::Warning);
    NX_CHECK(logger.quiesce().has_value());

    // Capacity overflow is rejected before the worker starts.
    Settings too_big = settings;
    too_big = too_big.with_ring_capacity_set(true);
    too_big = too_big.with_options(
        too_big.options().with_spsc_ring_buffer_capacity(128U)); // > this logger's 64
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
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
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
        // @scenario logging/console-logger#Flush returns after the last record is visible
        // @scenario logging/console-logger#Continuous production does not extend the barrier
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

// --- Truncation visibility (change polish-logging-api-observability, design
// D3/D6; spec logging/console-logger "Console truncation is counted and
// reported", logging/logger-concept "Sink skips are observable").

/// @brief Strict-enough UTF-8 validity check for captured console output.
///
/// Rejects any line that ends with an incomplete multi-byte sequence, which is
/// exactly the failure mode the byte-boundary truncation must not produce.
bool valid_utf8(std::string_view text) noexcept {
    std::size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::size_t need = 0;
        if ((lead & 0x80U) == 0U) {
            need = 1;
        } else if ((lead & 0xE0U) == 0xC0U) {
            need = 2;
        } else if ((lead & 0xF0U) == 0xE0U) {
            need = 3;
        } else if ((lead & 0xF8U) == 0xF0U) {
            need = 4;
        } else {
            return false;
        }
        if (i + need > text.size()) {
            return false;
        }
        for (std::size_t j = 1; j < need; ++j) {
            if ((static_cast<unsigned char>(text[i + j]) & 0xC0U) != 0x80U) {
                return false;
            }
        }
        i += need;
    }
    return true;
}

void test_console_truncation() {
    // Capture stdout: Info routes there, and the console sink writes raw fd 1.
    int out_pipe[2]{};
    NX_CHECK(::pipe(out_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(out_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);

    // A message literal longer than the sink's 256-byte render scratch.
    static constexpr char long_message[] =
        "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm"
        "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm"
        "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm"
        "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm";

    {
        static ConsoleLogger<64, 512> logger{};
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
        NX_CHECK(logger.initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(logger.writer_started());
        NX_CHECK(logger.skipped_records() == 0U); // a clean logger reports zero

        // A third thread reads the snapshot while the worker increments it; the
        // counter is atomic, so TSan must accept the relaxed loads.
        std::atomic<bool> stop_reader{false};
        std::jthread reader([&stop_reader] {
            while (!stop_reader.load(std::memory_order_relaxed)) {
                static_cast<void>(logger.skipped_records());
            }
        });
        for (int i = 0; i < 64; ++i) {
            logger.info(long_message);
        }
        const core::Status first = logger.flush();
        // @scenario logging/console-logger#Long message is written truncated and reported once
        NX_CHECK(!first.has_value());
        NX_CHECK(first.error() == core::ErrorCode::SystemError);
        // @scenario logging/log-record#Render overflow is bounded
        // @scenario logging/logger-concept#Console truncation increments the count
        NX_CHECK(logger.skipped_records() == 64U);
        NX_CHECK(logger.flush().has_value());      // the loss is reported once
        NX_CHECK(logger.skipped_records() == 64U); // monotonic snapshot
        // The diagnostic string renders the current non-zero skip count.
        // @scenario logging/logger-concept#File and console render skip counts
        NX_CHECK(logger.to_string().find("skipped=64") != std::string::npos);
        stop_reader.store(true, std::memory_order_relaxed);
        reader.join();
        NX_CHECK(logger.quiesce().has_value());
    }

    // A long function name fills the assembled 512-byte line buffer. The line
    // is still written truncated; the count grows and the next flush reports it.
    {
        static constexpr std::size_t long_len = 600;
        alignas(64) static char long_function[long_len + 1];
        static const bool ready = [] {
            std::memset(long_function, 'f', long_len);
            long_function[long_len] = '\0';
            return true;
        }();
        (void)ready;

        detail::ConsoleSink sink{};
        LogRecord<> rec{};
        rec.stamp = Timestamp::now().value_or(Timestamp{0});
        rec.thread_id = 1U;
        rec.level = LogLevel::Info;
        rec.file_name = "console_logger_test.cpp";
        rec.function_name = long_function;
        rec.line = 1U;
        rec.fmt = "";
        rec.render = &detail::render_impl<128U>;
        NX_CHECK(sink.on_event(rec).has_value());
        NX_CHECK(sink.skipped_records() == 1U);
        NX_CHECK(!sink.flush().has_value());
        NX_CHECK(sink.flush().has_value());
    }

    // A long multi-byte function field fills the same line buffer mid-sequence.
    // The metadata prefix must also stop on a code-point boundary and count the
    // loss once (spec scenario "Truncated metadata does not split a sequence").
    {
        static constexpr std::size_t char_count = 200;
        alignas(64) static char long_field[1 + 3 * char_count + 1];
        static const bool ready = [] {
            std::size_t i = 0;
            long_field[i++] = 'a'; // shifts the 3-byte code points off the prefix
            for (std::size_t k = 0; k < char_count; ++k) {
                long_field[i++] = static_cast<char>(0xE2); // "€" lead byte
                long_field[i++] = static_cast<char>(0x82);
                long_field[i++] = static_cast<char>(0xAC);
            }
            long_field[i] = '\0';
            return true;
        }();
        (void)ready;

        detail::ConsoleSink sink{};
        LogRecord<> rec{};
        // Fixed stamp makes the prefix length deterministic, so the 458-byte
        // room for the function field ends inside a three-byte code point.
        rec.stamp = Timestamp{1'234'567'890'123'456'789ULL};
        rec.thread_id = 1U;
        rec.level = LogLevel::Info;
        rec.file_name = "console_logger_test.cpp";
        rec.function_name = long_field;
        rec.line = 1U;
        rec.fmt = "";
        rec.render = &detail::render_impl<128U>;
        NX_CHECK(sink.on_event(rec).has_value());
        NX_CHECK(sink.skipped_records() == 1U);
        NX_CHECK(!sink.flush().has_value());
        NX_CHECK(sink.flush().has_value());
    }

    // A long Cyrillic message fills the 256-byte render scratch mid-sequence.
    // The written prefix must stop at a code-point boundary while the loss is
    // still counted and reported once (design D2/D5).
    {
        alignas(64) static char cyrillic[1 + 2 * 160 + 1];
        static const bool ready = [] {
            std::size_t i = 0;
            cyrillic[i++] = 'a'; // shifts the 2-byte pairs onto an odd boundary
            for (int k = 0; k < 160; ++k) {
                cyrillic[i++] = static_cast<char>(0xD0); // "П" lead byte
                cyrillic[i++] = static_cast<char>(0x9F); // continuation byte
            }
            cyrillic[i] = '\0';
            return true;
        }();
        (void)ready;

        ConsoleLogger<64, 512> cyr{};
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
        NX_CHECK(cyr.initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !cyr.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(cyr.writer_started());
        cyr.info("{}", std::string_view(cyrillic));
        const core::Status first = cyr.flush();
        NX_CHECK(!first.has_value());
        NX_CHECK(cyr.skipped_records() == 1U);
        NX_CHECK(cyr.flush().has_value()); // the loss is reported once
        NX_CHECK(cyr.quiesce().has_value());
    }

    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    ::close(saved_out);
    ::close(out_pipe[1]);

    alignas(64) static char out_buf[1 << 17];
    const std::size_t out_len = read_all(out_pipe[0], out_buf, sizeof out_buf);
    ::close(out_pipe[0]);
    NX_CHECK(out_len > 0U); // the truncated lines were actually written
    const std::string_view captured(out_buf, out_len);
    // @scenario logging/console-logger#Truncated metadata does not split a sequence
    // @scenario logging/console-logger#Cyrillic message is cut at a code-point boundary
    NX_CHECK(captured.find("mmmmmmmm") != std::string_view::npos);     // long message prefix
    NX_CHECK(captured.find("ffffffff") != std::string_view::npos);     // long-line function text
    NX_CHECK(captured.find("\xD0\x9F") != std::string_view::npos);     // Cyrillic prefix written
    NX_CHECK(captured.find("\xE2\x82\xAC") != std::string_view::npos); // metadata prefix written
    NX_CHECK(valid_utf8(captured)); // never a partial code point, even when cut
    std::printf("console_truncation: %zu bytes of truncated output, skip counters verified\n",
                out_len);
}

/// @brief Console sink wrapper that forces every drained record onto a long line.
///
/// Delegates to the real `detail::ConsoleSink`; only the record's
/// `function_name` is replaced with a 600-byte literal so the assembled line
/// fills the 512-byte buffer. The wrapper lets the test drive `AsyncWorker` with
/// real producers instead of calling the sink directly.
struct LongLineConsoleSink {
    detail::ConsoleSink sink{};         ///< Real sink under test.
    const char* long_function{nullptr}; ///< Static 600-byte function name.

    /// @brief Construct around a static long function name.
    explicit LongLineConsoleSink(const char* function) noexcept : long_function{function} {}
    /// @brief Enter the sink contract.
    [[nodiscard]] core::Status start() noexcept { return sink.start(); }
    /// @brief Rewrite the location to force line truncation, then delegate.
    core::Status on_event(const LogRecord<128>& rec) noexcept {
        LogRecord<128> line = rec;
        line.function_name = long_function;
        return sink.on_event(line);
    }
    /// @brief Report a pending sink failure once.
    [[nodiscard]] core::Status flush() noexcept { return sink.flush(); }
    /// @brief Leave the sink contract.
    void stop() noexcept { sink.stop(); }
    /// @brief Forward the cumulative truncation snapshot.
    [[nodiscard]] std::size_t skipped_records() const noexcept { return sink.skipped_records(); }
};

/// @brief Long lines truncate while two real producers keep logging.
///
/// Strengthens the "producers never block" scenario: two producer threads emit
/// records into the worker's shards while the consumer assembles and writes
/// truncated 512-byte lines. `/dev/null` keeps the write path exercised without
/// pipe backpressure, so the timing bound measures producer enqueue latency.
void test_console_concurrent_truncation() {
    const int devnull = ::open("/dev/null", O_WRONLY);
    NX_CHECK(devnull >= 0);
    if (devnull < 0) {
        return;
    }
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(devnull, STDOUT_FILENO) == STDOUT_FILENO);

    static constexpr std::size_t long_len = 600;
    alignas(64) static char long_function[long_len + 1];
    static const bool ready = [] {
        std::memset(long_function, 'f', long_len);
        long_function[long_len] = '\0';
        return true;
    }();
    (void)ready;

    // Two producer threads fit this pool exactly; the worker is the only
    // consumer, so the truncating sink still sees a single-threaded line buffer.
    using P = detail::Producer<256, 128, 2>;
    static P producer{};
    NX_CHECK(producer.initialize().has_value());

    detail::AsyncWorker<P, LongLineConsoleSink> worker{};
    NX_CHECK(worker.start(producer, nexigen::runtime::ThreadSpec{}, long_function).has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    constexpr int kPerProducer = 250;
    constexpr int kTotal = 2 * kPerProducer;
    std::chrono::steady_clock::duration slowest{};
    const auto produce = [&] {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kPerProducer; ++i) {
            producer.emit(LogLevel::Info, "long line {}", i);
        }
        return std::chrono::steady_clock::now() - start;
    };
    std::chrono::steady_clock::duration first_elapsed{};
    std::chrono::steady_clock::duration second_elapsed{};
    std::jthread first([&] { first_elapsed = produce(); });
    std::jthread second([&] { second_elapsed = produce(); });
    first.join();
    second.join();
    slowest = first_elapsed > second_elapsed ? first_elapsed : second_elapsed;
    // @scenario logging/console-logger#Long line is counted without blocking the producer
    NX_CHECK(slowest < std::chrono::seconds(2)); // producers never wait on the writer

    const core::Status reported = worker.flush();
    NX_CHECK(!reported.has_value());
    NX_CHECK(reported.error() == core::ErrorCode::SystemError);
    NX_CHECK(worker.skipped_records() == static_cast<std::size_t>(kTotal));
    NX_CHECK(worker.flush().has_value()); // the loss is reported once
    NX_CHECK(worker.skipped_records() == static_cast<std::size_t>(kTotal));
    worker.stop();

    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    ::close(saved_out);
    ::close(devnull);
    std::printf("console_concurrent_truncation: %d records, slowest producer %lld us\n", kTotal,
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(slowest).count()));
}

/// Validated console config initializes with identical worker behavior and no
/// config-invariant revalidation.
void test_console_validated_initialize() {
    ConsoleLogDraft raw{};
    raw.policy.initial_level = LogLevel::Warning;
    raw.policy.worker_poll_interval_us = 250U;
    NX_CHECK(raw.worker_thread.set_name("val-console").has_value());
    const auto validated = nexigen::logging::make_validated_console_logger_config(raw);
    NX_CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    ConsoleLogger<32, 128> logger{};
    NX_CHECK(logger.initialize(*validated).has_value());
    for (int i = 0; i < 1000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.level() == LogLevel::Warning);
    NX_CHECK(logger.quiesce().has_value());

    ConsoleLogDraft bad = raw;
    bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
    std::string_view field{};
    const auto rejected_config = bad.build(&field);
    NX_CHECK(!rejected_config.has_value());
    if (!rejected_config.has_value()) {
        NX_CHECK(rejected_config.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "worker_thread");
    ConsoleLogger<32, 128> rejected{};
    NX_CHECK(rejected.initialize(*validated).has_value());
    for (int i = 0; i < 1000 && !rejected.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(rejected.quiesce().has_value());
}

void test_console_spec_closure() {
    ConsoleLogDraft defaults{};
    const auto default_validated = make_validated_console_logger_config(defaults);
    NX_CHECK(default_validated.has_value());
    if (default_validated.has_value()) {
        const SpamProtectionConfig default_spam{};
        // @scenario logging/console-logger#Default console config uses the default anti-spam policy
        NX_CHECK(default_validated->policy().spam_protection().enable_repeat_suppression() ==
                 default_spam.enable_repeat_suppression());
        NX_CHECK(default_validated->policy().spam_protection().repeat_suppression_window_ms() ==
                 default_spam.repeat_suppression_window_ms());
        NX_CHECK(default_validated->policy().spam_protection().max_messages_per_sec_per_shard() ==
                 default_spam.max_messages_per_sec_per_shard());
        NX_CHECK(default_validated->policy().spam_protection().bypass_min_level() ==
                 default_spam.bypass_min_level());
    }

    ConsoleLogDraft raw{};
    raw.policy.initial_level = LogLevel::Debug;
    raw.policy.worker_poll_interval_us = 4321U;
    raw.policy.spam_protection.enable_repeat_suppression = true;
    raw.policy.spam_protection.repeat_suppression_window_ms = 77U;
    raw.policy.spam_protection.max_messages_per_sec_per_shard = 13U;
    raw.policy.spam_protection.bypass_min_level = LogLevel::Error;
    NX_CHECK(raw.worker_thread.set_name("spec-console").has_value());
    const auto validated = make_validated_console_logger_config(raw);
    NX_CHECK(validated.has_value());
    if (!validated.has_value()) {
        return;
    }
    const auto& config = *validated;
    const std::string config_text = config.to_string();
    // @scenario logging/console-logger#Config and logger render
    NX_CHECK(config_text.find("debug") != std::string::npos);
    NX_CHECK(config_text.find("worker_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(config_text.find("worker_poll_interval_us=4321") != std::string::npos);
    // @scenario logging/console-logger#Console config diagnostics include anti-spam fields
    NX_CHECK(config_text.find("enable_repeat_suppression=true") != std::string::npos);
    NX_CHECK(config_text.find("repeat_suppression_window_ms=77") != std::string::npos);
    NX_CHECK(config_text.find("max_messages_per_sec_per_shard=13") != std::string::npos);
    NX_CHECK(config_text.find("bypass_min_level=error") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config_text);

    nlohmann::json document;
    to_json(document, config);
    const auto parsed = ValidatedConsoleLoggerConfig::from_json(document);
    NX_CHECK(parsed.has_value());
    if (parsed.has_value()) {
        // @scenario logging/console-logger#Console config JSON round-trips the policy
        NX_CHECK(parsed->policy().spam_protection().enable_repeat_suppression());
        NX_CHECK(parsed->policy().spam_protection().repeat_suppression_window_ms() == 77U);
        NX_CHECK(parsed->policy().spam_protection().max_messages_per_sec_per_shard() == 13U);
        NX_CHECK(parsed->policy().spam_protection().bypass_min_level() == LogLevel::Error);
        NX_CHECK(parsed->worker_thread() == config.worker_thread());
    }

    ConsoleLogger<32, 128> logger{};
    NX_CHECK(logger.initialize(config).has_value());
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    // @scenario logging/console-logger#Flush on an idle logger succeeds immediately
    NX_CHECK(logger.pending() == 0U);
    NX_CHECK(logger.flush().has_value());
    const std::string logger_text = logger.to_string();
    NX_CHECK(logger_text.find("ConsoleLogger(level=debug") != std::string::npos);
    NX_CHECK(logger_text.find("message_capacity=") != std::string::npos);
    NX_CHECK(logger_text.find("pending=") != std::string::npos);
    NX_CHECK(logger_text.find("dropped=") != std::string::npos);
    // @scenario logging/console-logger#Console diagnostics render
    const std::string dropped_text = logger.dropped().to_string();
    NX_CHECK(dropped_text.find("rate_limited=") != std::string::npos);
    NX_CHECK(dropped_text.find("total=") != std::string::npos);

    const std::string capture_path =
        "/tmp/opencode/console-spec-closure-" + std::to_string(::getpid()) + ".out";
    const auto capture_stdout = [&](auto&& action) -> std::string {
        const int fd = ::open(capture_path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0644);
        NX_CHECK(fd >= 0);
        const int saved = ::dup(STDOUT_FILENO);
        const int saved_err = ::dup(STDERR_FILENO);
        NX_CHECK(saved >= 0 && saved_err >= 0);
        NX_CHECK(::dup2(fd, STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(fd, STDERR_FILENO) == STDERR_FILENO);
        static_cast<void>(::close(fd));
        action();
        NX_CHECK(::dup2(saved, STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
        static_cast<void>(::close(saved));
        static_cast<void>(::close(saved_err));
        std::ifstream input(capture_path, std::ios::binary);
        const std::string captured{std::istreambuf_iterator<char>{input},
                                   std::istreambuf_iterator<char>{}};
        return captured;
    };
    logger.set_level(LogLevel::Warning);
    NX_CHECK(logger.level() == LogLevel::Warning);
    const std::string filtered_output = capture_stdout([&] {
        logger.info("filtered below level");
        logger.warning("visible at warning");
        NX_CHECK(logger.flush().has_value());
    });
    // @scenario logging/console-logger#Runtime level filtering is visible
    NX_CHECK(filtered_output.find("filtered below level") == std::string::npos);
    NX_CHECK(filtered_output.find("visible at warning") != std::string::npos);
    NX_CHECK(logger.quiesce().has_value());

    const int devnull = ::open("/dev/null", O_WRONLY);
    NX_CHECK(devnull >= 0);
    if (devnull >= 0) {
        const int saved_out = ::dup(STDOUT_FILENO);
        const int saved_err = ::dup(STDERR_FILENO);
        NX_CHECK(saved_out >= 0 && saved_err >= 0);
        NX_CHECK(::dup2(devnull, STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(devnull, STDERR_FILENO) == STDERR_FILENO);
        ConsoleLogger<16, 128> small{};
        ConsoleLogDraft small_cfg{};
        small_cfg.policy.initial_level = LogLevel::Info;
        small_cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
        NX_CHECK(small.initialize(small_cfg).has_value());
        for (int i = 0; i < 5000 && !small.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(small.writer_started());
        const auto started = std::chrono::steady_clock::now();
        std::vector<std::thread> producers;
        for (int t = 0; t < 4; ++t) {
            producers.emplace_back([&small, t] {
                for (int i = 0; i < 100; ++i) {
                    small.info("storm {} {}", t, i);
                }
            });
        }
        for (auto& producer : producers) {
            producer.join();
        }
        const auto elapsed = std::chrono::steady_clock::now() - started;
        const std::uint64_t drops = small.dropped().total();
        const bool flushed = small.flush().has_value();
        const bool quiesced = small.quiesce().has_value();
        NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
        static_cast<void>(::close(saved_out));
        static_cast<void>(::close(saved_err));
        static_cast<void>(::close(devnull));
        // @scenario logging/console-logger#Producer never waits on the console
        NX_CHECK(elapsed < std::chrono::seconds(2));
        NX_CHECK(drops > 0U);
        NX_CHECK(flushed);
        NX_CHECK(quiesced);
    }
    static_cast<void>(std::remove(capture_path.c_str()));
}
} // namespace

void suite_console() {
    run_suite("console", test_console);
    run_suite("console_write_failure", test_console_write_failure);
    run_suite("console_settings", test_console_settings_initialize);
    run_suite("console_continuous_flush", test_console_continuous_flush);
    run_suite("console_truncation", test_console_truncation);
    run_suite("console_concurrent_truncation", test_console_concurrent_truncation);
    run_suite("console_validated_config", test_console_validated_initialize);
    run_suite("console_spec_closure", test_console_spec_closure);
}
