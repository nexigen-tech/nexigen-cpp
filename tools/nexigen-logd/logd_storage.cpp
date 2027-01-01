// nexigen::tools::logd_daemon — frame rendering, storage sink, rotation and drain.
#include "logd_internal.hpp"

namespace nexigen::tools::logd_daemon {

/// UTC nanoseconds for a frame: the published time base wins when bound and a
/// calibration covers the instant; otherwise the sampled offset is used.
///
/// A bound-but-uncalibrated instant yields `nullopt` so the rendered
/// `timestamp` stays the explicit JSON `null` (rotation falls back to the
/// sampled offset separately).
[[nodiscard]] std::optional<std::int64_t> frame_utc_ns(const logging::LogFrame& frame,
                                                       std::int64_t utc_offset_ns) noexcept {
    if (chrono::TimeBaseClock::attached()) {
        return chrono::TimeBaseClock::utc_from_canonical(
            static_cast<std::int64_t>(frame.timestamp_ns));
    }
    return chrono::utc_from_mono_ns(frame.timestamp_ns, utc_offset_ns);
}

/// Render one LogFrame into a complete JSON line in the provided buffer.
///
/// Schema and field order match `FileSink`:
/// `timestamp, mono_ns, boot, app, level, thread_id, pid, message`. Untrusted
/// text (`app`, `level`, `boot`, `message`) goes through the shared
/// `core::FixedWriter` escaping policy, so quotes, backslashes, control bytes
/// and UTF-8 always produce valid JSON. A line that overflows the scratch is
/// reported as length 0 and the caller skips it; no partial line is written.
///
/// @param frame Frame to render.
/// @param out Caller-owned scratch buffer.
/// @param cap Writable bytes at `out`.
/// @param utc_offset_ns Sampled monotonic-to-UTC offset.
/// @return Line length in bytes including the trailing `'\n'`, or 0 on
///         overflow/conversion failure.
std::size_t format_frame(const logging::LogFrame& frame, char* out, std::size_t cap,
                         std::int64_t utc_offset_ns) {
    char boot_text[chrono::boot_token_text_size + 1U];
    static_cast<void>(chrono::format_boot_token(chrono::current_boot_token(), boot_text));
    const std::optional<std::int64_t> utc = frame_utc_ns(frame, utc_offset_ns);
    core::FixedWriter writer{out, cap};
    static_cast<void>(writer.append_sv("{\"timestamp\":"));
    if (utc.has_value()) {
        char ts_buf[31];
        chrono::format_utc_iso8601_ns(*utc, ts_buf);
        static_cast<void>(writer.append_char('"'));
        static_cast<void>(writer.append_sv(std::string_view(ts_buf, 30)));
        static_cast<void>(writer.append_char('"'));
    } else {
        static_cast<void>(writer.append_sv("null"));
    }
    static_cast<void>(writer.append_sv(",\"mono_ns\":"));
    static_cast<void>(writer.append_u64(frame.timestamp_ns));
    static_cast<void>(writer.append_sv(",\"boot\":\""));
    static_cast<void>(
        writer.append_escaped(std::string_view(boot_text, chrono::boot_token_text_size)));
    static_cast<void>(writer.append_sv("\",\"app\":\""));
    static_cast<void>(writer.append_escaped(frame.app_id_text()));
    static_cast<void>(writer.append_sv("\",\"level\":\""));
    static_cast<void>(writer.append_escaped(core::to_string(frame.log_level)));
    static_cast<void>(writer.append_sv("\",\"thread_id\":"));
    static_cast<void>(writer.append_u64(frame.thread_id));
    static_cast<void>(writer.append_sv(",\"pid\":"));
    static_cast<void>(writer.append_u64(frame.pid));
    static_cast<void>(writer.append_sv(",\"message\":\""));
    static_cast<void>(writer.append_escaped(frame.payload_text()));
    static_cast<void>(writer.append_sv("\"}\n"));
    return writer.ok() ? writer.size() : 0U;
}

/// Write bytes to a file descriptor (EINTR-safe, zero-byte write is failure).
///
/// @param fd Destination descriptor.
/// @param buf Bytes to write.
/// @param len Number of bytes.
/// @param err Receives the failing errno (0 on success); a zero-byte write
///        reports `EIO` because it cannot make progress.
/// @return `true` when every byte was written.
bool write_all(int fd, const char* buf, std::size_t len, int& err) noexcept {
    std::size_t off = 0;
    while (off < len) {
        const ssize_t w = ::write(fd, buf + off, len - off);
        if (w > 0) {
            off += static_cast<std::size_t>(w);
        } else if (w == 0) {
            err = EIO; // no progress: treat as failure instead of spinning
            return false;
        } else if (errno == EINTR) {
            continue;
        } else {
            err = errno;
            return false;
        }
    }
    err = 0;
    return true;
}

/// Hour identity used to detect a rotation boundary (`YYYYMMDDHH` packed).
[[nodiscard]] std::int64_t hour_key_of(const chrono::CivilTime& civil) noexcept {
    return static_cast<std::int64_t>(civil.year) * 1000000LL +
           static_cast<std::int64_t>(civil.month) * 10000LL +
           static_cast<std::int64_t>(civil.day) * 100LL + civil.hour;
}

/// Size of an open file, or 0 when `fstat` fails.
[[nodiscard]] std::uint64_t file_size_of(int fd) noexcept {
    struct stat st{};
    if (::fstat(fd, &st) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(st.st_size);
}

/// Copy `src` into `dst`, truncating to `N - 1` bytes and NUL-terminating.
template <std::size_t N> void copy_truncated(char (&dst)[N], std::string_view src) noexcept {
    const std::size_t n = src.size() < N - 1U ? src.size() : N - 1U;
    static_cast<void>(src.copy(dst, n));
    dst[n] = '\0';
}

namespace {

/// Report a storage failure once and count every occurrence.
///
/// Prints `nexigen-logd: storage: <op> <path>: <strerror>` to stderr; repeats
/// for the same `(op, path)` pair are counted but not printed again. The
/// counter therefore tracks every dropped write/open, while stderr stays
/// readable under a persistent failure.
void report_storage(Sink& sink, std::string_view op, std::string_view path, int err) noexcept {
    sink.counters.on_storage_failure();
    if (std::string_view(sink.last_error_op) == op &&
        std::string_view(sink.last_error_path) == path) {
        return;
    }
    copy_truncated(sink.last_error_op, op);
    copy_truncated(sink.last_error_path, path);
    std::fprintf(stderr, "nexigen-logd: storage: %.*s %.*s: %s\n", static_cast<int>(op.size()),
                 op.data(), static_cast<int>(path.size()), path.data(), std::strerror(err));
}

/// Open `<log_dir>/<YYYY-MM-DDTHH>/nexigen.jsonl` for `utc_ns`.
///
/// On failure the descriptor stays `-1`, the diagnostic is reported, and the
/// intended hour key is already recorded by the caller so the next frame
/// retries the open instead of writing elsewhere.
void open_hour_file(Sink& sink, const std::string& log_dir, std::int64_t utc_ns) noexcept {
    const chrono::CivilTime civil = chrono::civil_from_utc_ns(utc_ns);
    std::snprintf(sink.hour_dir, sizeof(sink.hour_dir), "%s/%04lld-%02d-%02dT%02d", log_dir.c_str(),
                  static_cast<long long>(civil.year), static_cast<int>(civil.month),
                  static_cast<int>(civil.day), static_cast<int>(civil.hour));
    std::snprintf(sink.active_path, sizeof(sink.active_path), "%s/nexigen.jsonl", sink.hour_dir);
    if (::mkdir(sink.hour_dir, 0755) != 0 && errno != EEXIST) {
        report_storage(sink, "mkdir", sink.hour_dir, errno);
        sink.fd = -1;
        return;
    }
    const int fd = ::open(sink.active_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        report_storage(sink, "open", sink.active_path, errno);
        sink.fd = -1;
        return;
    }
    sink.fd = fd;
    sink.bytes_in_file = file_size_of(fd);
}

} // namespace

/// Open the current wall-clock hour at startup so the directory exists before
/// the first frame; every frame then follows its own UTC hour.
void open_initial(Sink& sink, const std::string& log_dir, std::int64_t utc_offset_ns) noexcept {
    const auto now = chrono::Timestamp::now();
    const std::int64_t utc = now ? chrono::utc_from_mono_ns(now->nanoseconds(), utc_offset_ns) : 0;
    open_hour_file(sink, log_dir, utc);
    sink.hour_key = hour_key_of(chrono::civil_from_utc_ns(utc));
}

namespace {

/// Flush the pending batch to the active descriptor.
///
/// A failed write is reported and the batch is dropped (the counter records
/// the loss); the daemon keeps draining so a transient failure does not wedge
/// the process.
void flush_batch(Sink& sink) noexcept {
    if (sink.used == 0U) {
        return;
    }
    if (sink.fd < 0) {
        sink.used = 0U;
        return;
    }
    int err = 0;
    if (write_all(sink.fd, sink.buffer, sink.used, err)) {
        sink.bytes_in_file += sink.used;
    } else {
        report_storage(sink, "write", sink.active_path, err);
    }
    sink.used = 0U;
}

/// `fsync` the active descriptor and report a failure.
void fsync_active(Sink& sink) noexcept {
    if (sink.fd < 0) {
        return;
    }
    if (::fsync(sink.fd) != 0) {
        report_storage(sink, "fsync", sink.active_path, errno);
    }
}

/// Close the active descriptor and report a failure; always resets `fd` to -1.
void close_active(Sink& sink) noexcept {
    if (sink.fd < 0) {
        return;
    }
    if (::close(sink.fd) != 0) {
        report_storage(sink, "close", sink.active_path, errno);
    }
    sink.fd = -1;
}

/// Open a fresh active file in the current hour directory.
void reopen_active(Sink& sink) noexcept {
    const int fd = ::open(sink.active_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        report_storage(sink, "open", sink.active_path, errno);
        sink.fd = -1;
        return;
    }
    sink.fd = fd;
    sink.bytes_in_file = file_size_of(fd);
}

/// Parse `nexigen.<n>.jsonl` and return its index.
[[nodiscard]] bool parse_archive_index(std::string_view name, std::uint64_t& index) noexcept {
    constexpr std::string_view prefix = "nexigen.";
    constexpr std::string_view suffix = ".jsonl";
    if (name.size() <= prefix.size() + suffix.size()) {
        return false;
    }
    if (name.substr(0, prefix.size()) != prefix ||
        name.substr(name.size() - suffix.size()) != suffix) {
        return false;
    }
    const std::string_view digits =
        name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
    if (digits.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint64_t>(c - '0');
    }
    index = value;
    return true;
}

/// First free archive index at or above `start`, skipping files left by a
/// previous run (`nexigen.<n>.jsonl`).
[[nodiscard]] std::uint64_t next_archive_index(const char* hour_dir, std::uint64_t start) noexcept {
    std::uint64_t next = start < 1U ? 1U : start;
    DIR* dir = ::opendir(hour_dir);
    if (dir == nullptr) {
        return next;
    }
    while (const dirent* entry = ::readdir(dir)) {
        if (entry->d_type != DT_REG && entry->d_type != DT_UNKNOWN) {
            continue;
        }
        std::uint64_t index = 0;
        if (parse_archive_index(std::string_view(entry->d_name), index) && index >= next) {
            next = index + 1U;
        }
    }
    ::closedir(dir);
    return next;
}

/// Delete oldest numbered archives while more than `max_archive_files` remain.
///
/// `0` means unlimited: every archive is kept, so a deployment never loses
/// history by accident. The scan uses `opendir`/`readdir` with a fixed stack
/// buffer and removes one oldest entry per pass, so rotation stays allocation
/// free on the daemon thread.
void enforce_retention(Sink& sink) noexcept {
    const std::size_t keep = sink.max_archive_files;
    if (keep == 0U) {
        return;
    }
    for (;;) {
        DIR* dir = ::opendir(sink.hour_dir);
        if (dir == nullptr) {
            report_storage(sink, "opendir", sink.hour_dir, errno);
            return;
        }
        std::size_t count = 0U;
        std::uint64_t oldest = std::numeric_limits<std::uint64_t>::max();
        char oldest_name[256]{};
        while (const dirent* entry = ::readdir(dir)) {
            if (entry->d_type != DT_REG && entry->d_type != DT_UNKNOWN) {
                continue;
            }
            std::uint64_t index = 0;
            const std::string_view name(entry->d_name);
            if (!parse_archive_index(name, index)) {
                continue;
            }
            ++count;
            if (index < oldest) {
                oldest = index;
                copy_truncated(oldest_name, name);
            }
        }
        ::closedir(dir);
        if (count <= keep) {
            return;
        }
        char path[kActivePathCap];
        core::FixedWriter writer{path, sizeof(path) - 1U};
        static_cast<void>(writer.append_sv(sink.hour_dir));
        static_cast<void>(writer.append_char('/'));
        static_cast<void>(writer.append_sv(oldest_name));
        if (!writer.ok()) {
            report_storage(sink, "path", sink.hour_dir, ENAMETOOLONG);
            return;
        }
        path[writer.size()] = '\0';
        if (::unlink(path) != 0) {
            report_storage(sink, "unlink", path, errno);
            return;
        }
    }
}

/// Rotate the active file by size: flush/fsync the batch, rename `nexigen.jsonl`
/// to the next free `nexigen.<n>.jsonl`, enforce retention, then open a fresh
/// active file. On rename/open failure the daemon reports and retries later
/// instead of losing the stream.
void rotate_by_size(Sink& sink) noexcept {
    flush_batch(sink);
    fsync_active(sink);
    close_active(sink);
    sink.bytes_in_file = 0U;
    const std::uint64_t index = next_archive_index(sink.hour_dir, sink.segment + 1U);
    char archive[kActivePathCap];
    std::snprintf(archive, sizeof(archive), "%s/nexigen.%llu.jsonl", sink.hour_dir,
                  static_cast<unsigned long long>(index));
    if (::rename(sink.active_path, archive) != 0) {
        report_storage(sink, "rename", sink.active_path, errno);
        reopen_active(sink);
        return;
    }
    sink.segment = index;
    enforce_retention(sink);
    reopen_active(sink);
}

/// Switch to the frame's UTC hour, flushing the pending batch first.
///
/// The target hour comes from the frame timestamp (published time base or
/// sampled offset), never from wall-clock `Timestamp::now()`. A failed open
/// leaves `fd` at -1 and the hour key at the intended value; the next frame
/// retries the open and the dropped line is counted as a storage error.
void rotate_if_needed(const logging::LogFrame& frame, const logging::ValidatedLogDaemonConfig& cfg,
                      std::int64_t utc_offset_ns, Sink& sink) {
    const std::int64_t frame_utc =
        frame_utc_ns(frame, utc_offset_ns)
            .value_or(chrono::utc_from_mono_ns(frame.timestamp_ns, utc_offset_ns));
    const std::int64_t key = hour_key_of(chrono::civil_from_utc_ns(frame_utc));
    if (key == sink.hour_key && sink.fd >= 0) {
        return;
    }
    if (sink.fd >= 0) {
        flush_batch(sink);
        fsync_active(sink);
        close_active(sink);
    }
    sink.hour_key = key;
    sink.segment = 0U;
    sink.bytes_in_file = 0U;
    open_hour_file(sink, std::string(cfg.log_directory()), frame_utc);
}

/// Append one rendered frame to the pending batch, flushing at half a buffer.
///
/// A line that does not fit the remaining scratch is counted and skipped, never
/// half-written. Size rotation happens before the line is accepted, so the
/// pending batch is flushed and fsynced to the old file first.
void append_frame(const logging::LogFrame& frame, std::int64_t utc_offset_ns, Sink& sink) {
    if (sink.fd < 0) {
        return; // rotate_if_needed already reported the open failure for this frame
    }
    std::size_t line_len =
        format_frame(frame, sink.buffer + sink.used, kBufSz - sink.used, utc_offset_ns);
    if (line_len == 0U) {
        sink.counters.on_skipped_line();
        return;
    }
    if (sink.max_file_bytes != 0U && sink.bytes_in_file > 0U &&
        sink.bytes_in_file + line_len > sink.max_file_bytes) {
        rotate_by_size(sink);
        if (sink.fd < 0) {
            return;
        }
        line_len = format_frame(frame, sink.buffer, kBufSz, utc_offset_ns);
        if (line_len == 0U) {
            sink.counters.on_skipped_line();
            return;
        }
    }
    sink.used += line_len;
    if (sink.used >= kBufSz / 2U) {
        flush_batch(sink);
    }
}

} // namespace

/// Drain every frame the subscriber has queued, applying the storage threshold.
void drain_subscriber(com::Subscriber<logging::LogFrame, com::TransportHeader>& sub,
                      const logging::ValidatedLogDaemonConfig& cfg, std::int64_t utc_offset_ns,
                      Sink& sink) {
    for (;;) {
        auto got = sub.receive();
        if (!got || !got->has_value()) {
            break;
        }
        const logging::LogFrame& frame = (*got)->payload();
        if (frame.version != logging::LogFrame::format_version) {
            continue; // unknown wire version: reject instead of misreading offsets
        }
        if (frame.log_level < cfg.min_log_level_storage()) {
            continue;
        }
        rotate_if_needed(frame, cfg, utc_offset_ns, sink);
        append_frame(frame, utc_offset_ns, sink);
    }
    // Time-based flush: the batch-flush timer wakes the WaitSet, but the pending
    // bytes must actually reach the file on that cadence (the size-based flush
    // in append_frame only fires at half the buffer). Without this a low-rate
    // producer leaves the log file empty until ~32 KiB accumulate or shutdown.
    const std::chrono::milliseconds flush_ms(
        cfg.batch_flush_interval_ms() > 0U ? cfg.batch_flush_interval_ms() : 500U);
    const auto now = std::chrono::steady_clock::now();
    if (now - sink.last_flush >= flush_ms) {
        flush_batch(sink);
        sink.last_flush = now;
    }
}

/// Flush the pending batch, `fsync` it, then close the active descriptor.
void flush_and_close(Sink& sink) {
    flush_batch(sink);
    fsync_active(sink);
    close_active(sink);
}

} // namespace nexigen::tools::logd_daemon
