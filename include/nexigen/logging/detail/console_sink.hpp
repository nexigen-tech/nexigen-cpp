// nexigen::logging — console writer (consumer thread): renders each record's
// deferred format into fixed scratch, formats a plain line, writes it to the
// routed fd, tolerates partial writes/EINTR (spec logging/console-logger).
#pragma once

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

namespace nexigen::logging::detail {

/// @brief Consumer-thread writer for the console.
///
/// Renders each drained record's deferred format into fixed scratch, builds a
/// plain single-line diagnostic (epoch seconds with nanosecond fraction,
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
        }
    }
    /// @brief Bounded string-view appender, truncating at the line capacity.
    ///
    /// @param sv Bytes to append; the copy stops at the last writable slot.
    void append_sv(std::string_view sv) noexcept {
        const std::size_t room = (len_ < line_capacity - 1) ? (line_capacity - 1 - len_) : 0;
        const std::size_t take = sv.size() < room ? sv.size() : room;
        for (std::size_t i = 0; i < take; ++i) {
            line_[len_++] = sv[i];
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

    /// @brief Write `bytes` of `line_` to `fd`, retrying partial writes/EINTR.
    ///
    /// @param fd Routed standard-stream descriptor.
    /// @param bytes Number of staged bytes to write.
    /// @return `true` when every byte reached `fd`; `false` when a non-`EINTR`
    ///         error (a closed tty, `EPIPE`, a zero-length write) ended the
    ///         loop.
    /// @note A closed tty or pipe never propagates to a producer: the caller
    ///       records the failure in `pending_write_error_` and `flush()` reports
    ///       it later. An `EPIPE` also consumes the pending `SIGPIPE` generated
    ///       by this thread.
    [[nodiscard]] bool write_all(int fd, std::size_t bytes) noexcept {
        std::size_t off = 0;
        while (off < bytes) {
            const ssize_t wrote = ::write(fd, line_ + off, bytes - off);
            if (wrote > 0) {
                off += static_cast<std::size_t>(wrote);
                continue;
            }
            if (wrote < 0 && errno == EINTR) {
                continue;
            }
            if (wrote < 0 && errno == EPIPE) {
                drain_pending_sigpipe();
            }
            return false;
        }
        return true;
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
    ///       and requirement "Stream routing by severity"; deferred rendering
    ///       per `logging/log-record`, requirement "Consumer-side rendering of
    ///       packed records". The level name goes through `to_string`
    ///       (mandate 9).
    template <class Record> core::Status on_event(const Record& rec) noexcept {
        // Deferred formatting executes HERE (spec logging/log-record):
        // render_into writes the pack through the record's callback into
        // msg_ scratch, allocation-free and bounded, flagging truncation.
        const std::size_t msg_len = rec.render_into(msg_, msg_capacity);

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
        append_sv(std::string_view(msg_, msg_len));
        append_char('\n');
        const int fd = (rec.level >= core::LogLevel::Warning) ? STDERR_FILENO : STDOUT_FILENO;
        if (!write_all(fd, len_)) {
            pending_write_error_ = true;
        }
        return {};
    }
};

} // namespace nexigen::logging::detail
