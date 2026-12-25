// nexigen::logging — consumer-thread writer: JSON lines to the active rotated
// descriptor (design D8-D15; spec logging/file-logger).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/fixed_writer.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/rotation_schedule.hpp>

namespace nexigen::logging::detail {

/// @brief Shared bounds-checked appender re-exported for logging JSON lines.
///
/// Stages bytes into caller-owned fixed storage; the first overflow marks the
/// writer failed permanently so the caller skips the whole record. Re-exporting
/// this single core type keeps the module free of a private escaping copy.
///
/// @note Spec `logging/file-logger`, requirement "Strict JSON record schema";
///       the escaping policy is inherited from the shared core writer.
using nexigen::core::FixedWriter;

/// @brief Scratch capacity for one fully escaped JSON line, in bytes.
///
/// Budget: timestamp (29) + decoration (~70) + app (≤64) + thread id (≤10) +
/// function name (bounded by escaping) + message (≤128 × 6 worst-case escape
/// expansion); 4 KiB is a generous static bound.
///
/// @note Spec `logging/file-logger`, requirement "Asynchronous wait-free
///       JSON-lines file output": the buffer is pre-allocated, so line
///       rendering never allocates.
inline constexpr std::size_t json_scratch_capacity = 4096;

/// @brief Format one record as a complete JSON line in `scratch`.
///
/// Emits the exact schema and field order
/// `timestamp, mono_ns, boot, level, app, thread_id, message`; the message is
/// decorated as `"[<basename>:<line>] (<function>) <user message>"`. Escaping
/// uses the shared `FixedWriter` policy, so UTF-8 passes through verbatim. When
/// no calibration covers the record's instant, `timestamp` is the JSON literal
/// `null` and `mono_ns`/`boot` stay authoritative.
///
/// @param utc_ns UTC timestamp in nanoseconds since the Unix epoch, or any
///        value when `utc_valid` is `false`.
/// @param utc_valid Whether a time-base calibration covers this instant.
/// @param mono_ns Canonical `CLOCK_MONOTONIC_RAW` nanoseconds of the record.
/// @param boot 16-character boot token text.
/// @param level Severity whose lowercase name is emitted.
/// @param app Configured application name, escaped.
/// @param thread_id Producing thread id, emitted as a JSON number.
/// @param file_name Source path; only its basename is emitted.
/// @param line Source line number.
/// @param function_name Function text exactly as `std::source_location`
///        reports it (no demangling).
/// @param message Rendered user message, escaped.
/// @param scratch Caller-owned buffer of exactly `json_scratch_capacity` bytes.
/// @return Line length in bytes including the trailing `'\n'`, or 0 when the
///         line would not fit; the caller then skips the record.
/// @note Spec `logging/file-logger`, requirement "Strict JSON record schema"
///       and requirement "Nanosecond UTC timestamps via calibrated clocks".
///       Mandate 10 (JSON serialization): rendering is allocation-free and
///       never emits a half line.
[[nodiscard]] std::size_t
format_json_line(std::int64_t utc_ns, bool utc_valid, std::uint64_t mono_ns, std::string_view boot,
                 core::LogLevel level, std::string_view app, std::uint32_t thread_id,
                 std::string_view file_name, std::uint32_t line, std::string_view function_name,
                 std::string_view message, char (&scratch)[json_scratch_capacity]) noexcept;

/// @brief Caller-owned path scratch: two fixed buffers, reused every rotation.
///
/// Both buffers are sized 560 bytes: `base_dir` (≤511) + '/' + a label
/// (≤`"epoch-"` + 20 digits) fits, and the file path adds '/' + `file_name`
/// (≤255); the rotation builder's `put()` bounds logic checks every append.
/// The owner is the consumer thread, which reuses one instance for the
/// logger's lifetime, so rotation performs no heap allocation.
///
/// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
///       directory rotation"; size-based segments reuse the same buffers under
///       requirement "Size-based file rotation".
struct RotationScratch {
    char dir[560]{};  ///< `"<base_dir>/<label>"` staging buffer, NUL-terminated.
    char file[560]{}; ///< `"<dir>/<file_name>"` staging buffer, NUL-terminated.
};

/// @brief Period identity for a UTC timestamp, monotonic in `utc_ns`.
///
/// Hourly keys are `floor(day * 24 + hour)`, Daily keys `floor(day)`, Custom
/// keys `floor(utc_ns / custom_ns)`; None always yields 0. A key change is
/// exactly what the consumer treats as a rotation boundary, so the key and
/// the rendered label can never disagree.
///
/// @param kind Rotation schedule selector.
/// @param custom_ns Custom period length in nanoseconds; 0 returns 0 without
///        rotating (the config error is surfaced at initialization).
/// @param utc_ns UTC timestamp in nanoseconds since the Unix epoch.
/// @return Opaque window index, non-decreasing in `utc_ns`.
/// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
///       directory rotation"; consumer thread only, allocation-free.
[[nodiscard]] std::int64_t period_key(RotationSchedule kind, std::uint64_t custom_ns,
                                      std::int64_t utc_ns) noexcept;

/// @brief Render the human-readable period label into `buf`, NUL-terminated.
///
/// Hourly produces `"YYYY-MM-DDTHH"` (13 chars), Daily `"YYYY-MM-DD"` (10),
/// Custom `"epoch-<n>"`; None produces 0.
///
/// @param kind Rotation schedule selector.
/// @param custom_ns Custom period length in nanoseconds, used by Custom.
/// @param utc_ns UTC timestamp in nanoseconds since the Unix epoch.
/// @param buf Caller-owned 64-byte label buffer.
/// @return The label length, or 0 when `buf` is too small (never partial).
/// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
///       directory rotation"; the label becomes the period directory name.
std::size_t period_label(RotationSchedule kind, std::uint64_t custom_ns, std::int64_t utc_ns,
                         char (&buf)[64]) noexcept;

/// @brief Create (if needed) and open the file for the period containing
///        `utc_ns`.
///
/// Directory is `"<base_dir>/<label>"` and file `"<dir>/<file_name>"`; for
/// `RotationSchedule::None` the directory is `base_dir` directly (single fixed
/// directory). `mkdirat` failures other than `EEXIST` and `openat` failures map
/// to `SystemError`.
///
/// @param kind Rotation schedule selector.
/// @param custom_ns Custom period length in nanoseconds, used by Custom.
/// @param utc_ns UTC timestamp in nanoseconds since the Unix epoch.
/// @param base_dir Root log directory; ≤511 bytes, no embedded NUL.
/// @param file_name Active file name; ≤255 bytes, no embedded NUL.
/// @param scratch Caller-owned path buffers, reused in place.
/// @param fd_out Receives the opened append descriptor; set to -1 on failure.
/// @return `Status`: OK on success, `InvalidArgument` for empty/oversized/NUL
///         path inputs or a rendered path that does not fit the scratch,
///         `SystemError` for directory/open failures.
/// @warning The previous descriptor is not touched here; the caller closes it
///          only after this open succeeds, so a failed rotation leaves the
///          previous file live.
/// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
///       directory rotation": fixed scratch only, no allocation.
[[nodiscard]] core::Status open_period(RotationSchedule kind, std::uint64_t custom_ns,
                                       std::int64_t utc_ns, std::string_view base_dir,
                                       std::string_view file_name, RotationScratch& scratch,
                                       int& fd_out) noexcept;

/// @brief Open a numbered size-based segment inside the period directory.
///
/// Segment 0 keeps `file_name`; segment N inserts `.<N>` before the last
/// extension (`app.jsonl` -> `app.1.jsonl`) or appends it when the name has no
/// usable extension. The directory selection matches `open_period`.
///
/// @param kind Rotation schedule selector.
/// @param custom_ns Custom period length in nanoseconds, used by Custom.
/// @param utc_ns UTC timestamp in nanoseconds since the Unix epoch.
/// @param base_dir Root log directory; ≤511 bytes, no embedded NUL.
/// @param file_name Configured file name; ≤255 bytes, no embedded NUL.
/// @param segment Segment index; 0 is the active file, 1 the first rollover.
/// @param scratch Caller-owned path buffers, reused in place.
/// @param fd_out Receives the opened append descriptor; set to -1 on failure.
/// @return `Status`: OK on success, `InvalidArgument` when a rendered name
///         would overflow the pre-allocated scratch (never truncation) or the
///         path inputs are unusable, `SystemError` for directory/open
///         failures.
/// @note Spec `logging/file-logger`, requirement "Size-based file rotation";
///       the write itself stays on the consumer thread with no allocation.
[[nodiscard]] core::Status open_segment(RotationSchedule kind, std::uint64_t custom_ns,
                                        std::int64_t utc_ns, std::string_view base_dir,
                                        std::string_view file_name, std::uint64_t segment,
                                        RotationScratch& scratch, int& fd_out) noexcept;

/// @brief Consumer-thread writer: JSON lines to the active rotated descriptor.
///
/// Owned by `detail::AsyncWorker` through `std::optional` and constructed in
/// place on `start()`, so all storage is fixed and resident before the first
/// record. Every method runs on the worker thread except construction and the
/// deletion-only copying rule; producers never reach this class.
///
/// @note Spec `logging/file-logger`, requirement "Asynchronous wait-free
///       JSON-lines file output".
class FileSink {
public:
    /// @brief Fixed-footprint snapshot of the validated config.
    ///
    /// Copied at `initialize()` (the logger never holds caller string_views at
    /// runtime) so rotation and formatting touch only inline, record-owned
    /// storage. Lengths are explicit because the arrays are plain C buffers
    /// without a terminator guarantee at capacity.
    struct Settings {
        /// Application name bytes.
        char app[64]{};
        /// Valid bytes in `app`.
        std::size_t app_len = 0;
        /// Configured base directory bytes.
        char base_dir[512]{};
        /// Valid bytes in `base_dir`.
        std::size_t base_len = 0;
        /// Configured file-name bytes.
        char file_name[64]{};
        /// Valid bytes in `file_name`.
        std::size_t file_name_len = 0;
        /// Rotation schedule vocabulary.
        RotationSchedule kind = RotationSchedule::Hourly;
        /// Custom rotation period in nanoseconds (used by `Custom`).
        std::uint64_t custom_ns = 0;
        /// Active-file ceiling in bytes; 0 disables size-based rotation.
        std::uint64_t max_file_size_bytes = 0;
        /// Retained matching-file cap including the active file; 0 disables.
        std::uint32_t max_files = 0;
        /// Retained matching-byte cap including the active file; 0 disables.
        std::uint64_t max_total_bytes = 0;
    };

    /// @brief Store a validated settings snapshot.
    ///
    /// @param settings Fixed-footprint config copied into the sink.
    explicit FileSink(Settings settings) noexcept : settings_{settings} {}

    /// @brief Copying is deleted: the sink owns a live file descriptor.
    FileSink(const FileSink&) = delete;
    /// @brief Copy assignment is deleted: the sink owns a live file descriptor.
    FileSink& operator=(const FileSink&) = delete;

    /// @brief Worker-thread cold start: sample UTC and open the current period.
    ///
    /// Samples the UTC offset once, computes the period key containing "now",
    /// opens the matching descriptor, and adopts its current size so a
    /// pre-existing file counts toward the size limit. Failure keeps the worker
    /// running but is reported in the start-code snapshot (design D15
    /// philosophy: pin/open trouble degrades to status surfaces, never to a dead
    /// logger without explanation).
    ///
    /// @return OK once the active descriptor is live; the offset-sampling error,
    ///         `ErrorCode::SystemError` for a clock failure, or the rotation
    ///         open error otherwise.
    /// @note Spec `logging/file-logger`, requirement "Nanosecond UTC timestamps
    ///       via calibrated clocks"; pre-existing content counting toward the
    ///       limit is specified by "Size-based file rotation".
    [[nodiscard]] core::Status start() noexcept {
        // The application infrastructure binds the published time base before
        // the logger exists; UTC is derived from it and the sink never samples
        // the wall clock itself.
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (!now) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const std::uint64_t mono = now->nanoseconds();
        last_utc_ns_ =
            chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(mono)).value_or(0);
        boot_token_ = chrono::current_boot_token();
        static_cast<void>(chrono::format_boot_token(boot_token_, boot_text_));
        active_key_ = period_key(settings_.kind, settings_.custom_ns, last_utc_ns_);
        segment_ = 0;
        const core::Status opened = open_current();
        if (opened) {
            fd_ = new_fd_; // promote the staged descriptor to active
            bytes_written_ = file_size(fd_);
            dirty_ = false; // fresh descriptor has no unsynced bytes
            prune_retention();
        }
        return opened;
    }

    /// @brief Render one drained record into the pending batch.
    ///
    /// Converts the monotonic stamp to UTC, switches period/segment when the
    /// record crosses a boundary (flushing the pending batch and opening the
    /// new descriptor before closing the old one), renders the deferred format
    /// into the sink's scratch, builds the strict JSON line, and appends the
    /// complete line to the pre-allocated batch buffer. The batch is written
    /// when it fills, before hour/size rotation, and on `on_batch_end()`/
    /// `flush()`/`stop()`. A line that does not fit the scratch is skipped,
    /// counted, and returned as `ErrorCode::SystemError` (no partial line is
    /// written) while also marking a pending error for `flush()`. A failed
    /// period open or size-segment open still appends the line to the live
    /// descriptor's batch and marks the same pending error, so the failure
    /// surfaces on the next `flush()`.
    ///
    /// @tparam Record Record type produced by the owning `Producer`.
    /// @param rec Drained record, owned by the worker for the duration of the
    ///        call; `render_into` may set its render-truncation flag.
    /// @note Spec `logging/file-logger`, requirement "Strict JSON record
    ///       schema"; boundary switching is "Hitch-free scheduled directory
    ///       rotation" and "Size-based file rotation"; rendering is
    ///       `logging/log-record`, requirement "Consumer-side rendering of
    ///       packed records".
    template <class Record> core::Status on_event(const Record& rec) noexcept {
        const std::uint64_t mono = rec.stamp.nanoseconds();
        const std::optional<std::int64_t> utc =
            chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(mono));
        if (settings_.kind != RotationSchedule::None && utc.has_value()) {
            const std::int64_t key = period_key(settings_.kind, settings_.custom_ns, *utc);
            if (key != active_key_) {
                // Drain the pending batch BEFORE the descriptor switch: every
                // line stays in the period it was rendered for.
                static_cast<void>(flush_batch());
                last_utc_ns_ = *utc;
                segment_ = 0;
                const core::Status opened = open_current();
                if (opened) { // spec: never lose the old fd before the new one is live
                    if (fd_ >= 0) {
                        static_cast<void>(::fsync(fd_)); // flush OS-side data of the old period
                        ::close(fd_);
                    }
                    fd_ = new_fd_;
                    active_key_ = key;
                    bytes_written_ = file_size(fd_);
                    dirty_ = false; // the old descriptor was fsynced and closed
                    prune_retention();
                } else {
                    // The old descriptor is still live, so the line is still
                    // delivered; latch the rotation failure for `flush()`.
                    pending_write_error_ = 1U;
                }
            }
        }

        // Deferred formatting executes HERE (spec logging/log-record): the
        // pack renders into pre-allocated scratch, allocation-free; the JSON
        // line then escapes the RENDERED text (schema unchanged).
        const std::size_t msg_len = rec.render_into(msg_, msg_capacity);

        const std::size_t len = format_json_line(
            utc.value_or(0), utc.has_value(), mono,
            std::string_view(boot_text_, chrono::boot_token_text_size), rec.level,
            std::string_view(settings_.app, settings_.app_len), rec.thread_id,
            std::string_view(rec.file_name), rec.line, std::string_view(rec.function_name),
            std::string_view(msg_, msg_len), line_);
        if (len == 0U) {
            malformed_.fetch_add(1U, std::memory_order_relaxed); // overflowing line skipped
            // The record was not delivered; latch the loss and report it now.
            pending_write_error_ = 1U;
            return std::unexpected(core::ErrorCode::SystemError);
        }
        // Size checks include bytes still sitting in the batch so the active
        // file ceiling covers the pending batch as well.
        if (settings_.max_file_size_bytes != 0ULL && (bytes_written_ + batch_used_) > 0ULL &&
            bytes_written_ + batch_used_ + len > settings_.max_file_size_bytes) {
            static_cast<void>(flush_batch()); // drain the current segment first
            if (!rotate_segment()) {          // open-before-close; on failure the old fd stays live
                // The line still goes to the old descriptor; surface the
                // rotation failure on the next `flush()`.
                pending_write_error_ = 1U;
            }
        }
        // A complete line is never split across batches: if it does not fit
        // the remaining capacity, write the current batch and start a new one.
        if (batch_used_ + len > batch_capacity) {
            static_cast<void>(flush_batch());
        }
        std::memcpy(batch_buffer_ + batch_used_, line_, len);
        batch_used_ += len;
        return {};
    }

    /// @brief Batch boundary: write every complete line accumulated so far.
    ///
    /// Called by `detail::AsyncWorker` after each non-empty bounded batch and
    /// after the shutdown drain. A failed write latches `pending_write_error_`
    /// and clears the batch; the next `flush()` reports it once.
    ///
    /// @note Spec `logging/file-logger`, requirement "Asynchronous wait-free
    ///       JSON-lines file output" (the writer may combine complete lines
    ///       into one write attempt).
    void on_batch_end() noexcept { static_cast<void>(flush_batch()); }

    /// @brief Snapshot records skipped because their JSON line did not fit.
    ///
    /// Cumulative and monotonic for the sink's lifetime; a relaxed load because
    /// this is a diagnostic snapshot, not synchronization. The loss itself is
    /// still reported once by the next `flush()`.
    ///
    /// @return Number of unrepresentable lines skipped so far.
    /// @note Spec `logging/logger-concept`, requirement "Sink skips are
    ///       observable" and `logging/file-logger`, requirement "Strict JSON
    ///       record schema".
    [[nodiscard]] std::size_t skipped_records() const noexcept {
        return malformed_.load(std::memory_order_relaxed);
    }

    /// @brief Flush hook: drain the batch, re-sample UTC, fsync, report failure.
    ///
    /// Re-samples the UTC offset (NTP tolerance, design D10) so wall-clock
    /// corrections reach subsequent records, writes any pending complete-line
    /// batch, fsyncs the active descriptor, and reports any delivery failure
    /// accumulated since the previous call. A successful fsync clears the dirty
    /// flag so a following `stop()` need not repeat it (design D3). The pending
    /// failure covers a failed write, a skipped scratch-overflow line, and a
    /// failed period/segment open during rotation.
    ///
    /// @return OK when no pending failure and the fsync succeeded;
    ///         `ErrorCode::SystemError` otherwise. The report clears the pending
    ///         flag, so the next call is OK unless a new failure occurred.
    /// @note Spec `logging/file-logger`, requirement "Flush synchronizes the
    ///       file" (including the "Flush drains the pending batch", "Flush
    ///       surfaces write failure", "Flush surfaces a skipped line" and
    ///       "Flush surfaces a rotation open failure" scenarios).
    [[nodiscard]] core::Status flush() noexcept {
        bool failed = pending_write_error_ != 0U;
        if (fd_ >= 0) {
            if (!flush_batch()) {
                failed = true;
            }
            if (::fsync(fd_) == 0) {
                dirty_ = false; // descriptor synchronized (design D3)
            } else {
                failed = true; // dirty_ stays set for the next attempt
            }
        } else if (batch_used_ != 0U) {
            // No live descriptor: the pending lines cannot be delivered.
            batch_used_ = 0U;
            failed = true;
        }
        pending_write_error_ = 0U; // the report consumes everything observed here
        if (failed) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    /// @brief Worker shutdown: drain the batch, fsync only when dirty, close.
    ///
    /// Idempotent: the descriptor is reset to `-1`, so a second call is a no-op.
    /// Called by the worker after its final drain and flush. The pending batch
    /// is still drained so a direct sink user that never called `flush()` cannot
    /// lose a line; the `fsync` is skipped when the worker's preceding `flush()`
    /// already synchronized the descriptor (design D3).
    ///
    /// @note Spec `logging/file-logger`, requirement "Flush synchronizes the
    ///       file"; the worker calls this after its final drain and publish.
    void stop() noexcept {
        static_cast<void>(flush_batch());
        if (fd_ >= 0) {
            if (dirty_) {
                static_cast<void>(::fsync(fd_));
            }
            ::close(fd_);
            fd_ = -1;
        }
        dirty_ = false;
    }

private:
    /// @brief Oldest closed candidate discovered during a retention scan.
    struct RetentionCandidate {
        char path[1024]{};          ///< Full path of the candidate file.
        std::int64_t mtime_sec{0};  ///< `st_mtim.tv_sec` of the candidate.
        std::int64_t mtime_nsec{0}; ///< `st_mtim.tv_nsec` of the candidate.
        std::int64_t period_key{0}; ///< Comparable period label key.
        std::uint64_t segment{0};   ///< Segment index parsed from the name.
        bool valid{false};          ///< Whether a candidate has been recorded.
    };

    /// @brief Aggregated retained-set size plus the oldest closable file.
    struct RetentionTotals {
        std::uint64_t count{0};      ///< Matching files including the active file.
        std::uint64_t bytes{0};      ///< Matching bytes including the active file.
        RetentionCandidate oldest{}; ///< Oldest closed candidate, if any.
    };

    /// @brief Identity of the currently open active descriptor.
    struct ActiveFileIdentity {
        dev_t dev{0};          ///< Device id from `fstat(fd_)`.
        ino_t ino{0};          ///< Inode id from `fstat(fd_)`.
        std::uint64_t size{0}; ///< Active file size from `fstat(fd_)`.
        bool valid{false};     ///< Whether `fstat` succeeded.
    };

    /// @brief Parse a canonical positive decimal segment index.
    /// @param digits Decimal text without a sign; leading zeros are rejected.
    /// @param out Receives the parsed value only on success.
    /// @return `true` when `digits` is a canonical positive `uint64_t`.
    [[nodiscard]] static bool parse_segment_number(std::string_view digits,
                                                   std::uint64_t& out) noexcept;

    /// @brief Match a directory entry against the logger's file-name pattern.
    /// @param configured Configured `file_name` value.
    /// @param name Directory entry basename.
    /// @param segment Receives the parsed segment index on success.
    /// @return `true` when `name` is the configured name or a valid segment.
    [[nodiscard]] static bool candidate_name_matches(std::string_view configured,
                                                     std::string_view name,
                                                     std::uint64_t& segment) noexcept;

    /// @brief Parse a fixed-width decimal field at `pos` in `text`.
    /// @param text Source label bytes; the caller guarantees `pos + len <= size`.
    /// @param pos Starting offset.
    /// @param len Number of digits to read.
    /// @param out Receives the value on success.
    /// @return `true` when the slice contains only ASCII digits.
    [[nodiscard]] static bool decimal_field(std::string_view text, std::size_t pos, std::size_t len,
                                            std::uint32_t& out) noexcept;

    /// @brief Parse and validate the `YYYY-MM-DD` prefix of a period label.
    /// @param name Label text with at least 10 bytes.
    /// @param year Receives the year on success.
    /// @param month Receives the month (`01..12`) on success.
    /// @param day Receives the day (`01..31`) on success.
    /// @return `true` when the prefix is a valid ISO date field.
    [[nodiscard]] static bool iso_date_fields(std::string_view name, std::uint32_t& year,
                                              std::uint32_t& month, std::uint32_t& day) noexcept;

    /// @brief Validate and key an hourly or daily ISO period-label directory.
    /// @param kind `Hourly` or `Daily`.
    /// @param name Directory basename.
    /// @param key_out Receives a chronologically ordered numeric key.
    /// @return `true` when `name` matches the schedule's exact label grammar.
    [[nodiscard]] static bool iso_period_key(RotationSchedule kind, std::string_view name,
                                             std::int64_t& key_out) noexcept;

    /// @brief Parse a canonical non-negative magnitude bounded by `limit`.
    /// @param digits Decimal text without a sign.
    /// @param limit Largest allowed magnitude.
    /// @param out Receives the value on success.
    /// @return `true` when `digits` is canonical and within `limit`.
    [[nodiscard]] static bool bounded_magnitude(std::string_view digits, std::uint64_t limit,
                                                std::uint64_t& out) noexcept;

    /// @brief Validate and key a custom `epoch-<signed integer>` directory.
    /// @param name Directory basename.
    /// @param key_out Receives the signed period key.
    /// @return `true` when `name` is a canonical `period_label` spelling.
    [[nodiscard]] static bool custom_period_key(std::string_view name,
                                                std::int64_t& key_out) noexcept;

    /// @brief Join a directory and basename into a bounded path buffer.
    /// @param dir NUL-terminated directory path.
    /// @param name Entry basename.
    /// @param out Caller-owned fixed path buffer; validated config bounds fit.
    static void join_path(const char* dir, std::string_view name, char (&out)[1024]) noexcept;

    /// @brief Snapshot the active descriptor's dev/inode and size.
    /// @return Identity; `valid == false` when `fstat` fails.
    [[nodiscard]] ActiveFileIdentity active_file_identity() const noexcept;

    /// @brief Whether a candidate refers to the currently open active file.
    /// @param st Candidate `lstat` result.
    /// @param path Candidate full path.
    /// @param active Active descriptor identity.
    /// @return `true` when the candidate must never be deleted.
    [[nodiscard]] bool is_active_file(const struct stat& st, const char* path,
                                      const ActiveFileIdentity& active) const noexcept;

    /// @brief Whether a candidate sorts before the current oldest candidate.
    /// @param st Candidate `lstat` result.
    /// @param period_key Candidate period key.
    /// @param segment Candidate segment index.
    /// @param current Previously selected candidate.
    /// @return `true` when the candidate is older than `current`.
    [[nodiscard]] static bool candidate_precedes(const struct stat& st, std::int64_t period_key,
                                                 std::uint64_t segment,
                                                 const RetentionCandidate& current) noexcept;

    /// @brief Record a candidate when it is older than the current best.
    /// @param totals Scan totals whose `oldest` slot is updated.
    /// @param st Candidate `lstat` result.
    /// @param path Candidate full path.
    /// @param period_key Candidate period key.
    /// @param segment Candidate segment index.
    static void consider_candidate(RetentionTotals& totals, const struct stat& st, const char* path,
                                   std::int64_t period_key, std::uint64_t segment) noexcept;

    /// @brief Inspect one directory entry for retention accounting.
    /// @param dir_path Directory containing the entry.
    /// @param name Entry basename.
    /// @param period_key Comparable period key of `dir_path`.
    /// @param active Active descriptor identity.
    /// @param totals Scan totals updated in place.
    /// @return `false` on a non-ENOENT stat or path-buffer error.
    [[nodiscard]] bool scan_candidate_entry(const char* dir_path, std::string_view name,
                                            std::int64_t period_key,
                                            const ActiveFileIdentity& active,
                                            RetentionTotals& totals) const noexcept;

    /// @brief Scan one candidate directory's entries for retention.
    /// @param dir_path Directory path.
    /// @param period_key Comparable period key of the directory.
    /// @param active Active descriptor identity.
    /// @param totals Scan totals updated in place.
    /// @return `false` on a directory read or entry stat failure.
    [[nodiscard]] bool scan_candidate_dir(const char* dir_path, std::int64_t period_key,
                                          const ActiveFileIdentity& active,
                                          RetentionTotals& totals) const noexcept;

    /// @brief Scan recognized immediate period directories under `base_dir`.
    /// @param base_dir NUL-terminated base directory.
    /// @param active Active descriptor identity.
    /// @param totals Scan totals updated in place.
    /// @return `false` on a scan error; unrecognized directories and symlinks are ignored.
    [[nodiscard]] bool scan_period_entries(const char* base_dir, const ActiveFileIdentity& active,
                                           RetentionTotals& totals) const noexcept;

    /// @brief Scan every logger-owned directory for retention accounting.
    /// @param active Active descriptor identity.
    /// @param totals Receives the retained count, bytes, and oldest candidate.
    /// @return `false` on a scan error.
    [[nodiscard]] bool scan_retention_totals(const ActiveFileIdentity& active,
                                             RetentionTotals& totals) const noexcept;

    /// @brief Whether the scanned totals violate a configured retention cap.
    /// @param totals Current retained-set totals.
    /// @return `true` when `max_files` or `max_total_bytes` requires deletions.
    [[nodiscard]] bool retention_exceeded(const RetentionTotals& totals) const noexcept;

    /// @brief Delete the oldest closed logger-owned files until caps hold.
    ///
    /// Runs only on the writer thread at startup and after rotation. The active
    /// descriptor is never unlinked; scan/stat/unlink errors latch
    /// `pending_write_error_` and end the current pass without disturbing the
    /// writer. Both caps at `0` make the call a no-op.
    ///
    /// @note Spec `logging/file-logger`, requirement "Bounded file retention
    ///       deletes oldest log files" and "Retention pruning is
    ///       writer-thread safe and reported".
    void prune_retention() noexcept;

    /// @brief Open the descriptor for the current period and segment.
    ///
    /// Renders the period directory plus segment name into `paths_` and stages
    /// the descriptor in `new_fd_`. The active `fd_` is untouched, so a failed
    /// open leaves the previous file live.
    ///
    /// @return OK when a descriptor was staged; the rotation error otherwise.
    /// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
    ///       directory rotation" (open before close).
    [[nodiscard]] core::Status open_current() noexcept {
        int fd = -1;
        const core::Status opened = open_segment(
            settings_.kind, settings_.custom_ns, last_utc_ns_,
            std::string_view(settings_.base_dir, settings_.base_len),
            std::string_view(settings_.file_name, settings_.file_name_len), segment_, paths_, fd);
        if (!opened) {
            return opened;
        }
        new_fd_ = fd;
        return {};
    }

    /// @brief Size-based segment switch with open-before-close ordering.
    ///
    /// Opens the next numbered segment BEFORE closing the current one (same
    /// never-lose-a-line order as directory rotation). On failure the previous
    /// descriptor stays live and `segment_` rolls back, so the next size check
    /// retries instead of writing to a dead descriptor.
    ///
    /// @return `true` when the next segment is live, `false` when the open
    ///         failed and the old descriptor remains active.
    /// @note Spec `logging/file-logger`, requirement "Size-based file rotation".
    [[nodiscard]] bool rotate_segment() noexcept {
        ++segment_;
        const core::Status opened = open_current();
        if (!opened) {
            --segment_;
            return false;
        }
        if (fd_ >= 0) {
            static_cast<void>(::fsync(fd_));
            ::close(fd_);
        }
        fd_ = new_fd_;
        bytes_written_ = file_size(fd_);
        dirty_ = false; // the old descriptor was fsynced and closed
        prune_retention();
        return true;
    }

    /// @brief Read the current size of an open descriptor.
    ///
    /// @param fd Descriptor to stat; a negative descriptor yields 0.
    /// @return Size in bytes, or 0 when the stat fails or reports a negative
    ///         size.
    /// @note Spec `logging/file-logger`, requirement "Size-based file rotation"
    ///       (pre-existing content counts toward the limit).
    [[nodiscard]] static std::uint64_t file_size(int fd) noexcept {
        struct stat st{};
        if (fd < 0 || ::fstat(fd, &st) != 0 || st.st_size < 0) {
            return 0;
        }
        return static_cast<std::uint64_t>(st.st_size);
    }

    /// @brief Write the pending batch to the active descriptor in full.
    ///
    /// Hands the whole complete-line batch to `core::sink_io::write_all`, which
    /// retries `EINTR` and composes partial writes in file order. On success
    /// `bytes_written_` advances by the batch size and `dirty_` is set (the
    /// descriptor now needs an `fsync` before `stop()`); on failure the pending
    /// error is latched and the batch is dropped (the loss is reported by the
    /// next `flush()`). Never allocates and never blocks on anything but the
    /// file.
    ///
    /// @return `true` when the batch was empty or fully written, `false` on a
    ///         write error or a missing descriptor.
    /// @note Spec `logging/file-logger`, requirement "Asynchronous wait-free
    ///       JSON-lines file output" (one write attempt per complete-line
    ///       batch).
    [[nodiscard]] bool flush_batch() noexcept {
        if (batch_used_ == 0U) {
            return true;
        }
        const std::size_t bytes = batch_used_;
        batch_used_ = 0U;
        if (fd_ < 0 || !core::sink_io::write_all(fd_, batch_buffer_, bytes)) {
            pending_write_error_ = 1U;
            return false;
        }
        bytes_written_ += static_cast<std::uint64_t>(bytes);
        dirty_ = true; // unsynced bytes on fd_
        return true;
    }

    /// Validated fixed-footprint config supplied at construction.
    Settings settings_{};
    int fd_ = -1;                  ///< active period descriptor (consumer-only)
    int new_fd_ = -1;              ///< staged fd during a rotation switch
    std::int64_t active_key_ = 0;  ///< period identity of fd_
    std::int64_t last_utc_ns_ = 0; ///< utc at the current boundary
    std::uint64_t boot_token_ = 0; ///< kernel boot token of this process
    char boot_text_[chrono::boot_token_text_size + 1U]{}; ///< 16-hex boot token
    std::uint64_t segment_ = 0;       ///< size-based segment index (writer-only)
    std::uint64_t bytes_written_ = 0; ///< active segment size (writer-only)
    /// @brief Unsynced bytes on `fd_`; worker-only (design D3).
    bool dirty_ = false;
    /// @brief Formatter overflow skips; relaxed third-thread diagnostic snapshot.
    std::atomic<std::uint64_t> malformed_{0};
    /// Set after a failed write and cleared by the next `flush()`.
    std::uint8_t pending_write_error_ = 0;
    RotationScratch paths_{}; ///< pre-allocated path buffers (D11)
    /// Render scratch capacity reserved for one deferred message.
    static constexpr std::size_t msg_capacity = 512;
    /// Complete-line batch capacity; one full scratch line always fits.
    static constexpr std::size_t batch_capacity = std::size_t{16} * 1024U;
    static_assert(json_scratch_capacity <= batch_capacity,
                  "one complete JSON line must always fit the file batch");
    char msg_[msg_capacity]{};                       ///< pre-allocated render scratch (design D7)
    alignas(64) char line_[json_scratch_capacity]{}; ///< JSON staging scratch (D12)
    /// Pre-allocated complete-line batch; `batch_used_` valid bytes.
    alignas(64) char batch_buffer_[batch_capacity]{};
    std::size_t batch_used_ = 0; ///< valid bytes pending in `batch_buffer_`
};

} // namespace nexigen::logging::detail
