// nexigen::logging — console writer (consumer thread): renders each record's
// deferred format into fixed scratch, formats a plain line, writes it to the
// routed fd, tolerates partial writes/EINTR (spec logging/console-logger).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <pthread.h>
#include <signal.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>

#include <nexigen/core/result.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/logging/detail/fixed_text.hpp>

namespace nexigen::logging::detail {

/// @brief Consumer-thread writer for the console.
///
/// Renders each drained record's deferred format into fixed scratch, builds a
/// plain single-line diagnostic (monotonic seconds with nanosecond fraction,
/// lowercase level, `basename:line`, `(function)`, message), and writes it to
/// the severity-routed standard stream, tolerating partial writes and `EINTR`.
/// All storage is pre-allocated, so the sink never allocates; instances are
/// constructed in place by the worker on the consumer thread and are never
/// touched by producers.
///
/// A failed write (closed stdout/stderr, `EPIPE`) is recorded by the worker and
/// reported by the next `flush()`; producers stay unblocked, and `start()`
/// blocks `SIGPIPE` on the worker thread so a standalone logger cannot terminate
/// the process.
///
/// @note Spec `logging/console-logger`, requirement "Asynchronous wait-free
///       console output", requirement "Console line content", and requirement
///       "Flush drains asynchronously-accepted records".
class ConsoleSink {
    /// @brief Capacity of the staged output line, including the newline.
    static constexpr std::size_t line_capacity = 512;
    /// @brief Capacity of the deferred-format render buffer, in bytes.
    static constexpr std::size_t msg_capacity = 256;

    /// @brief Pre-allocated line scratch; consumer-only, never reallocated.
    char line_[line_capacity]{};
    /// @brief Pre-allocated deferred-render scratch; consumer-only.
    char msg_[msg_capacity]{};
    /// @brief Bytes currently staged in `line_`.
    std::size_t len_ = 0;
    /// @brief Set after a failed write and cleared by the next `flush()`.
    ///
    /// Worker-owned like `len_`; the flush barrier publishes the resulting
    /// status to the caller, so no cross-thread atomic is required.
    bool pending_write_error_ = false;
    /// @brief Worker-only, per-record flag: the line did not fit its buffer.
    bool line_truncated_ = false;
    /// @brief Cumulative rendered-message/line truncations; relaxed snapshot.
    std::atomic<std::uint64_t> truncated_{0};

    /// @brief Consume a pending `SIGPIPE` raised by the current thread.
    ///
    /// `start()` blocks `SIGPIPE` on the worker thread, so a write to a closed
    /// pipe leaves the signal pending for this thread instead of terminating the
    /// process. A zero-timeout `sigtimedwait` clears it without blocking. The
    /// loop is bounded because at most one signal is expected per failed write
    /// and no further write happens inside it.
    static void drain_pending_sigpipe() noexcept {
        sigset_t pending;
        static_cast<void>(::sigemptyset(&pending));
        static_cast<void>(::sigaddset(&pending, SIGPIPE));
        const timespec zero{0, 0};
        for (int attempt = 0; attempt < 8; ++attempt) {
            if (::sigtimedwait(&pending, nullptr, &zero) != SIGPIPE) {
                break;
            }
        }
    }

    /// @brief Bounded appender: write only if space remains; never reallocates.
    ///
    /// @param c Byte to append; dropped when the line is full.
    void append_char(char c) noexcept {
        if (len_ < line_capacity - 1) {
            line_[len_++] = c;
        } else {
            line_truncated_ = true;
        }
    }
    /// @brief Bounded string-view appender, truncating at the line capacity.
    ///
    /// @param sv Bytes to append; the copy stops at the last writable slot and
    ///        backs off to a UTF-8 code-point boundary when the buffer fills
    ///        mid-sequence.
    void append_sv(std::string_view sv) noexcept {
        const std::size_t room = (len_ < line_capacity - 1) ? (line_capacity - 1 - len_) : 0;
        const std::size_t take = utf8_safe_prefix(sv, room);
        for (std::size_t i = 0; i < take; ++i) {
            line_[len_++] = sv[i];
        }
        if (take != sv.size()) {
            line_truncated_ = true;
        }
    }
    /// @brief Append an unsigned decimal value, zero-padded to a minimum width.
    ///
    /// @param value Value to render.
    /// @param min_width Minimum digit count; extra leading zeros are appended.
    void append_u64(std::uint64_t value, unsigned min_width) noexcept {
        char digits[20];
        std::size_t n = 0;
        do {
            digits[n++] = static_cast<char>('0' + (value % 10U));
            value /= 10U;
        } while (value != 0U);
        while (n < min_width) {
            digits[n++] = '0';
        } // zero-pad below line_capacity
        while (n > 0) {
            append_char(digits[--n]);
        }
    }

    /// @brief Return the final path component of `path`.
    ///
    /// @param path Source path as recorded in the record.
    /// @return The substring after the last '/', or `path` when it has none.
    static std::string_view basename(std::string_view path) noexcept {
        const std::size_t slash = path.find_last_of('/');
        return (slash == std::string_view::npos) ? path : path.substr(slash + 1);
    }

public:
    /// @brief Enter the sink contract and shield the worker from `SIGPIPE`.
    ///
    /// Blocks `SIGPIPE` on the calling (worker) thread with `pthread_sigmask`,
    /// so a `::write` to a closed stdout/stderr returns `EPIPE` instead of
    /// terminating the process. The caller's mask and the process-wide
    /// disposition stay untouched.
    ///
    /// @return OK once the mask is installed; `ErrorCode::SystemError` when the
    ///         signal-set setup or `pthread_sigmask` fails.
    /// @note Spec `logging/console-logger`, requirement "Flush drains
    ///       asynchronously-accepted records", scenario "A write failure is
    ///       reported by the next flush".
    [[nodiscard]] core::Status start() noexcept {
        sigset_t pipe;
        if (::sigemptyset(&pipe) != 0 || ::sigaddset(&pipe, SIGPIPE) != 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (::pthread_sigmask(SIG_BLOCK, &pipe, nullptr) != 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }
    /// @brief Leave the sink contract; nothing is owned by the console sink.
    void stop() noexcept {}

    /// @brief Synchronize the sink and report a write failure since the last call.
    ///
    /// Mirrors `FileSink::flush()` for the console: an unbuffered `::write` is
    /// already done, so the only work is surfacing `pending_write_error_` and
    /// clearing it. The worker's flush barrier publishes the status to the
    /// waiting caller.
    ///
    /// @return OK when no write failed since the previous `flush()`;
    ///         `ErrorCode::SystemError` otherwise, with the flag cleared so the
    ///         next call is OK unless a later write fails.
    /// @note Spec `logging/console-logger`, requirement "Flush drains
    ///       asynchronously-accepted records", scenarios "A write failure is
    ///       reported by the next flush" and "The failure report is cleared".
    [[nodiscard]] core::Status flush() noexcept {
        const bool failed = pending_write_error_;
        pending_write_error_ = false;
        if (failed) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    /// @brief Snapshot records whose rendered message or line was truncated.
    ///
    /// Cumulative and monotonic for the sink's lifetime; a relaxed load because
    /// this is a diagnostic snapshot, not synchronization. The truncated line is
    /// still written, and the loss is reported once by the next `flush()`.
    ///
    /// @return Number of truncated records so far.
    /// @note Spec `logging/console-logger`, requirement "Console truncation is
    ///       counted and reported" and `logging/logger-concept`, requirement
    ///       "Sink skips are observable".
    [[nodiscard]] std::size_t skipped_records() const noexcept {
        return truncated_.load(std::memory_order_relaxed);
    }

    /// @brief Render one record and write its console line.
    ///
    /// Deferred formatting executes here on the consumer thread into `msg_`,
    /// allocation-free and bounded. Levels at or above `Warning` go to
    /// `STDERR_FILENO`, all lower levels to `STDOUT_FILENO`.
    ///
    /// A failed write is recorded in `pending_write_error_` and never returned
    /// from this hook, so the producer side stays unblocked; the next `flush()`
    /// reports it.
    ///
    /// @tparam Record Record type exposing `render_into`, `stamp`, `level`,
    ///         `file_name`, `line`, and `function_name`.
    /// @param rec Drained record; read only, never retained.
    /// @return OK unconditionally; write failures surface through `flush()`.
    /// @note Spec `logging/console-logger`, requirement "Console line content"
    ///       and requirement "Stream routing by severity"; truncation follows
    ///       requirement "Console truncation preserves UTF-8 boundaries". Deferred
    ///       rendering per `logging/log-record`, requirement "Consumer-side
    ///       rendering of packed records". The level name goes through `to_string`
    ///       (mandate 9).
    template <class Record> core::Status on_event(const Record& rec) noexcept {
        // Deferred formatting executes HERE (spec logging/log-record):
        // render_into writes the pack through the record's callback into
        // msg_ scratch, allocation-free and bounded, flagging truncation.
        line_truncated_ = false;
        const std::size_t raw_len = rec.render_into(msg_, msg_capacity);
        const std::string_view rendered(msg_, raw_len);
        // A filled render buffer may end mid-sequence: normalize it once so the
        // appended prefix never carries a partial code point (design D2).
        const std::size_t msg_len = utf8_safe_prefix(rendered, raw_len);
        const bool render_truncated = rec.render_truncated() || msg_len != raw_len;

        len_ = 0;
        const std::uint64_t ns_total = rec.stamp.nanoseconds();
        append_u64(ns_total / 1'000'000'000ULL, 1U);
        append_char('.');
        append_u64(ns_total % 1'000'000'000ULL, 9U);
        append_char(' ');
        append_sv(to_string(rec.level));
        append_char(' ');
        append_sv(basename(std::string_view(rec.file_name != nullptr ? rec.file_name : "")));
        append_char(':');
        append_u64(rec.line, 1U);
        append_char(' ');
        append_char('(');
        append_sv(std::string_view(rec.function_name != nullptr ? rec.function_name : ""));
        append_char(')');
        append_char(' ');
        append_sv(rendered.substr(0, msg_len));
        append_char('\n');
        // The truncated line is still written so console diagnostics stay
        // useful; the loss is counted once per record and latched for the next
        // flush, matching the file sink's overflow report.
        if (line_truncated_ || render_truncated) {
            truncated_.fetch_add(1U, std::memory_order_relaxed);
            pending_write_error_ = true;
        }
        const int fd = (rec.level >= core::LogLevel::Warning) ? STDERR_FILENO : STDOUT_FILENO;
        // Shared full-write loop with the console-only SIGPIPE hook: on EPIPE
        // the pending signal generated by this thread is consumed instead of
        // terminating the process. Any failure is surfaced by the next flush().
        const core::Status written =
            core::sink_io::write_all(fd, line_, len_, [this](int error) noexcept {
                if (error == EPIPE) {
                    drain_pending_sigpipe();
                }
            });
        if (!written.has_value()) {
            pending_write_error_ = true;
        }
        return {};
    }
};

} // namespace nexigen::logging::detail
