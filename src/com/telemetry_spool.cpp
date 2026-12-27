// nexigen::com — bounded raw-frame telemetry spool implementation.
#include <nexigen/com/telemetry_spool.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/runtime/spsc_ring_buffer.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace nexigen::com {

namespace {

/// @brief On-disk 64-byte spool file header.
struct alignas(8) FileHeader {
    std::uint32_t magic{kTelemetrySpoolFileMagic};
    std::uint16_t version{kTelemetrySpoolVersion};
    std::uint16_t header_size{static_cast<std::uint16_t>(kTelemetrySpoolHeaderSize)};
    std::uint16_t record_header_size{static_cast<std::uint16_t>(kTelemetrySpoolRecordHeaderSize)};
    std::uint8_t reserved[6]{};
    std::uint64_t max_bytes{0};
    std::uint64_t write_offset{kTelemetrySpoolHeaderSize};
    std::uint64_t oldest_offset{kTelemetrySpoolHeaderSize};
    std::uint64_t next_spool_seq{1};
    std::uint64_t dropped_total{0};
    std::uint64_t replayed_total{0};
};
static_assert(sizeof(FileHeader) == kTelemetrySpoolHeaderSize);

/// @brief On-disk 64-byte record header.
struct alignas(8) RecordHeader {
    std::uint32_t magic{kTelemetrySpoolRecordMagic};
    std::uint16_t version{kTelemetrySpoolVersion};
    std::uint8_t stream_kind{0};
    std::uint8_t flags{0};
    std::uint64_t spool_seq{0};
    TransportHeader header{};
    std::uint32_t payload_size{0};
    std::uint32_t payload_crc32c{0};
};
static_assert(sizeof(RecordHeader) == kTelemetrySpoolRecordHeaderSize);

/// @brief Round `value` up to the 8-byte record alignment.
[[nodiscard]] constexpr std::uint64_t align8(std::uint64_t value) noexcept {
    return (value + 7U) & ~std::uint64_t{7U};
}

[[nodiscard]] bool pread_all(int fd, void* buffer, std::size_t size,
                             std::uint64_t offset) noexcept {
    auto* bytes = static_cast<std::uint8_t*>(buffer);
    std::size_t done = 0;
    while (done < size) {
        const ssize_t got =
            ::pread(fd, bytes + done, size - done, static_cast<off_t>(offset + done));
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (got == 0) {
            return false;
        }
        done += static_cast<std::size_t>(got);
    }
    return true;
}

[[nodiscard]] bool pwrite_all(int fd, const void* buffer, std::size_t size,
                              std::uint64_t offset) noexcept {
    const auto* bytes = static_cast<const std::uint8_t*>(buffer);
    std::size_t done = 0;
    while (done < size) {
        const ssize_t put =
            ::pwrite(fd, bytes + done, size - done, static_cast<off_t>(offset + done));
        if (put < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        done += static_cast<std::size_t>(put);
    }
    return true;
}

[[nodiscard]] bool known_stream_kind(TelemetryStreamKind kind) noexcept {
    switch (kind) {
        case TelemetryStreamKind::Log:
        case TelemetryStreamKind::Metric:
        case TelemetryStreamKind::Trace:  return true;
    }
    return false;
}

[[nodiscard]] std::uint64_t steady_now_ns() noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

inline constexpr std::uint64_t kHeartbeatTtlNs = 2'000'000'000ULL;

} // namespace

struct TelemetrySpool::Impl {
    std::optional<ValidatedTelemetrySpoolConfig> config{};
    int fd{-1};
    std::atomic<bool> open{false};
    std::atomic<bool> degraded{false};
    bool thread_spec_failed{false};
    std::atomic<TelemetrySpoolMode> mode{TelemetrySpoolMode::Buffering};
    std::atomic<std::uint32_t> live_publishers{0};
    std::atomic<bool> ready_hint{false};
    std::atomic<std::int64_t> ready_stamp_ns{-1};
    std::atomic<std::uint64_t> appended_count{0};
    std::atomic<std::uint64_t> replayed_count{0};
    std::atomic<std::uint64_t> dropped_count{0};
    std::atomic<std::uint64_t> skipped_count{0};
    std::atomic<std::uint64_t> buffered_count{0};

    struct ReplayCallbacks {
        TelemetrySpoolReplayCallback frame{nullptr};
        TelemetrySpoolChunkCallback chunk{nullptr};
        void* context{nullptr};
    };
    static constexpr std::size_t kMaxReplayCallbacks = 8U;
    mutable std::mutex callbacks_mutex{};
    std::array<ReplayCallbacks, kMaxReplayCallbacks> callbacks{};
    std::size_t callback_count{0};
    std::atomic<bool> has_callbacks{false};

    std::array<runtime::SpscRingBuffer<SpooledFrame, kTelemetrySpoolShardCapacity>,
               kTelemetrySpoolShards>
        shards{};
    std::atomic<std::uint32_t> next_shard{0};

    mutable std::mutex io_mutex{};
    std::uint64_t write_offset{kTelemetrySpoolHeaderSize};
    std::uint64_t oldest_offset{kTelemetrySpoolHeaderSize};
    std::uint64_t next_spool_seq{1};
    std::uint64_t persisted_dropped{0};
    std::uint64_t persisted_replayed{0};
    std::uint64_t record_count{0};
    bool has_replay_cursor{false};
    std::uint64_t replay_cursor{kTelemetrySpoolHeaderSize};

    static std::uint64_t allocate_instance_id() noexcept {
        static std::atomic<std::uint64_t> counter{1};
        return counter.fetch_add(1, std::memory_order_relaxed);
    }

    const std::uint64_t instance_id{allocate_instance_id()};

    [[nodiscard]] std::uint32_t producer_shard() noexcept {
        struct ThreadAssignment {
            std::uint64_t instance{0};
            std::uint32_t shard{0};
        };
        thread_local ThreadAssignment assignment{};
        if (assignment.instance != instance_id) {
            assignment.instance = instance_id;
            assignment.shard = next_shard.fetch_add(1, std::memory_order_relaxed) %
                               static_cast<std::uint32_t>(kTelemetrySpoolShards);
        }
        return assignment.shard;
    }

    [[nodiscard]] bool write_header_locked() noexcept {
        if (fd < 0) {
            return false;
        }
        FileHeader header{};
        header.max_bytes = config->max_bytes();
        header.write_offset = write_offset;
        header.oldest_offset = oldest_offset;
        header.next_spool_seq = next_spool_seq;
        header.dropped_total = persisted_dropped;
        header.replayed_total = persisted_replayed;
        if (!pwrite_all(fd, &header, sizeof(header), 0)) {
            degraded.store(true, std::memory_order_release);
            return false;
        }
        return true;
    }

    [[nodiscard]] bool read_record_locked(std::uint64_t offset, SpooledFrame& out,
                                          std::uint64_t& aligned_size) noexcept {
        if (fd < 0 || offset < kTelemetrySpoolHeaderSize || offset >= config->max_bytes()) {
            return false;
        }
        RecordHeader header{};
        if (!pread_all(fd, &header, sizeof(header), offset)) {
            return false;
        }
        if (header.magic != kTelemetrySpoolRecordMagic ||
            header.version != kTelemetrySpoolVersion ||
            !known_stream_kind(static_cast<TelemetryStreamKind>(header.stream_kind)) ||
            header.payload_size > kTelemetrySpoolMaxPayload) {
            return false;
        }
        const std::uint64_t total = kTelemetrySpoolRecordHeaderSize + header.payload_size;
        aligned_size = align8(total);
        if (offset + total > config->max_bytes() || offset + aligned_size > config->max_bytes()) {
            return false;
        }
        out = SpooledFrame{};
        out.kind = static_cast<TelemetryStreamKind>(header.stream_kind);
        out.header = header.header;
        out.payload_size = header.payload_size;
        if (header.payload_size > 0U) {
            if (!pread_all(fd, out.payload.data(), header.payload_size,
                           offset + kTelemetrySpoolRecordHeaderSize)) {
                return false;
            }
            const auto bytes = std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(out.payload.data()), header.payload_size);
            if (core::integrity::crc32c(bytes) != header.payload_crc32c) {
                return false;
            }
        } else if (header.payload_crc32c !=
                   core::integrity::crc32c(std::span<const std::uint8_t>{})) {
            return false;
        }
        return true;
    }

    [[nodiscard]] bool read_record_header_locked(std::uint64_t offset,
                                                 RecordHeader& header) noexcept {
        if (fd < 0 || offset < kTelemetrySpoolHeaderSize || offset >= config->max_bytes()) {
            return false;
        }
        if (!pread_all(fd, &header, sizeof(header), offset)) {
            return false;
        }
        return header.magic == kTelemetrySpoolRecordMagic &&
               header.version == kTelemetrySpoolVersion &&
               known_stream_kind(static_cast<TelemetryStreamKind>(header.stream_kind)) &&
               header.payload_size <= kTelemetrySpoolMaxPayload;
    }

    void reset_ring_locked() noexcept {
        write_offset = kTelemetrySpoolHeaderSize;
        oldest_offset = kTelemetrySpoolHeaderSize;
        record_count = 0;
        has_replay_cursor = false;
        replay_cursor = kTelemetrySpoolHeaderSize;
        buffered_count.store(0, std::memory_order_relaxed);
    }

    void evict_oldest_locked() noexcept {
        if (record_count == 0U) {
            return;
        }
        RecordHeader header{};
        if (!read_record_header_locked(oldest_offset, header)) {
            reset_ring_locked();
            ++persisted_dropped;
            dropped_count.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const std::uint64_t aligned = align8(kTelemetrySpoolRecordHeaderSize + header.payload_size);
        std::uint64_t next = oldest_offset + aligned;
        if (next >= config->max_bytes()) {
            next = kTelemetrySpoolHeaderSize;
        }
        oldest_offset = next;
        --record_count;
        if (record_count == 0U) {
            reset_ring_locked();
        }
        ++persisted_dropped;
        dropped_count.fetch_add(1, std::memory_order_relaxed);
        buffered_count.store(record_count, std::memory_order_relaxed);
    }

    [[nodiscard]] bool zero_tail_locked(std::uint64_t from) noexcept {
        if (fd < 0) {
            return false;
        }
        if (from >= config->max_bytes()) {
            return true;
        }
        std::array<std::uint8_t, 1024> zeros{};
        std::uint64_t offset = from;
        while (offset < config->max_bytes()) {
            const std::size_t take = static_cast<std::size_t>(
                std::min<std::uint64_t>(zeros.size(), config->max_bytes() - offset));
            if (!pwrite_all(fd, zeros.data(), take, offset)) {
                degraded.store(true, std::memory_order_release);
                return false;
            }
            offset += take;
        }
        return true;
    }

    [[nodiscard]] bool header_compatible_locked(const FileHeader& header) const noexcept {
        return header.magic == kTelemetrySpoolFileMagic &&
               header.version == kTelemetrySpoolVersion &&
               header.header_size == kTelemetrySpoolHeaderSize &&
               header.record_header_size == kTelemetrySpoolRecordHeaderSize &&
               header.max_bytes == config->max_bytes() &&
               header.oldest_offset >= kTelemetrySpoolHeaderSize &&
               header.oldest_offset <= config->max_bytes() &&
               header.write_offset >= kTelemetrySpoolHeaderSize &&
               header.write_offset <= config->max_bytes();
    }

    void assign_loaded_header_locked(const FileHeader& header) noexcept {
        write_offset = header.write_offset;
        oldest_offset = header.oldest_offset;
        next_spool_seq = header.next_spool_seq == 0U ? 1U : header.next_spool_seq;
        persisted_dropped = header.dropped_total;
        persisted_replayed = header.replayed_total;
        dropped_count.store(header.dropped_total, std::memory_order_relaxed);
        replayed_count.store(header.replayed_total, std::memory_order_relaxed);
    }

    [[nodiscard]] bool scan_old_segment_failure_locked(bool& in_old_segment,
                                                       std::uint64_t& cursor) noexcept {
        if (!in_old_segment) {
            const std::uint64_t old_write = write_offset;
            if (write_offset > cursor) {
                skipped_count.fetch_add(write_offset - cursor, std::memory_order_relaxed);
                write_offset = cursor;
            }
            (void)old_write;
            return false;
        }
        std::array<std::uint8_t, 8> probe{};
        const bool zeros = pread_all(fd, probe.data(), probe.size(), cursor) &&
                           std::all_of(probe.begin(), probe.end(),
                                       [](std::uint8_t b) noexcept { return b == 0U; });
        if (!zeros) {
            skipped_count.fetch_add(config->max_bytes() - cursor, std::memory_order_relaxed);
            reset_ring_locked();
            return false;
        }
        in_old_segment = false;
        cursor = kTelemetrySpoolHeaderSize;
        return cursor != write_offset;
    }

    enum class ScanAdvance { Continue, Done };

    [[nodiscard]] ScanAdvance advance_scan_after_record_locked(bool& in_old_segment,
                                                               std::uint64_t& cursor,
                                                               std::uint64_t next) noexcept {
        if (in_old_segment) {
            if (next < config->max_bytes()) {
                cursor = next;
                return ScanAdvance::Continue;
            }
            in_old_segment = false;
            cursor = kTelemetrySpoolHeaderSize;
            return cursor == write_offset ? ScanAdvance::Done : ScanAdvance::Continue;
        }
        if (next == write_offset) {
            return ScanAdvance::Done;
        }
        if (next > write_offset) {
            skipped_count.fetch_add(write_offset - cursor, std::memory_order_relaxed);
            write_offset = cursor;
            return ScanAdvance::Done;
        }
        cursor = next;
        return ScanAdvance::Continue;
    }

    void scan_ring_locked() noexcept {
        record_count = 0;
        if (write_offset == oldest_offset) {
            if (oldest_offset != kTelemetrySpoolHeaderSize) {
                reset_ring_locked();
            }
            return;
        }
        bool in_old_segment = oldest_offset > write_offset;
        std::uint64_t cursor = oldest_offset;
        for (std::uint64_t guard = 0; guard < config->max_bytes(); ++guard) {
            if (!in_old_segment && cursor == write_offset) {
                break;
            }
            if (in_old_segment && cursor == kTelemetrySpoolHeaderSize &&
                write_offset == kTelemetrySpoolHeaderSize) {
                in_old_segment = false;
                break;
            }
            SpooledFrame frame{};
            std::uint64_t aligned = 0;
            if (!read_record_locked(cursor, frame, aligned)) {
                if (!scan_old_segment_failure_locked(in_old_segment, cursor)) {
                    break;
                }
                continue;
            }
            ++record_count;
            const std::uint64_t next = cursor + aligned;
            if (advance_scan_after_record_locked(in_old_segment, cursor, next) ==
                ScanAdvance::Done) {
                break;
            }
        }
        if (record_count == 0U || write_offset == oldest_offset) {
            reset_ring_locked();
        }
    }

    [[nodiscard]] core::Status initialize_new_file_locked() noexcept {
        if (::ftruncate(fd, static_cast<off_t>(config->max_bytes())) != 0) {
            degraded.store(true, std::memory_order_release);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        reset_ring_locked();
        next_spool_seq = 1;
        persisted_dropped = 0;
        persisted_replayed = 0;
        if (!write_header_locked()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    [[nodiscard]] core::Status load_existing_file_locked(const struct stat& st) noexcept {
        if (st.st_size != static_cast<off_t>(config->max_bytes())) {
            if (::ftruncate(fd, static_cast<off_t>(config->max_bytes())) != 0) {
                degraded.store(true, std::memory_order_release);
                return std::unexpected(core::ErrorCode::SystemError);
            }
        }
        FileHeader header{};
        if (!pread_all(fd, &header, sizeof(header), 0)) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        assign_loaded_header_locked(header);
        if (write_offset == oldest_offset) {
            record_count = 0;
            if (oldest_offset != kTelemetrySpoolHeaderSize) {
                reset_ring_locked();
            }
        } else {
            scan_ring_locked();
        }
        buffered_count.store(record_count, std::memory_order_relaxed);
        static_cast<void>(write_header_locked());
        return {};
    }

    [[nodiscard]] core::Status reject_append_locked(std::size_t payload_size,
                                                    std::uint64_t aligned) noexcept {
        if (payload_size > kTelemetrySpoolMaxPayload ||
            aligned > config->max_bytes() - kTelemetrySpoolHeaderSize) {
            dropped_count.fetch_add(1, std::memory_order_relaxed);
            ++persisted_dropped;
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
        return {};
    }

    [[nodiscard]] core::Status choose_append_target_locked(std::uint64_t aligned,
                                                           std::uint64_t& target) noexcept {
        for (;;) {
            if (record_count == 0U) {
                oldest_offset = kTelemetrySpoolHeaderSize;
                write_offset = kTelemetrySpoolHeaderSize;
                target = kTelemetrySpoolHeaderSize;
                return {};
            }
            const std::uint64_t write_end = write_offset + aligned;
            if (write_end <= config->max_bytes()) {
                const bool fits = oldest_offset <= write_offset || write_end < oldest_offset;
                if (fits) {
                    target = write_offset;
                    return {};
                }
            } else if (oldest_offset > kTelemetrySpoolHeaderSize &&
                       kTelemetrySpoolHeaderSize + aligned < oldest_offset) {
                if (!zero_tail_locked(write_offset)) {
                    return std::unexpected(core::ErrorCode::SystemError);
                }
                target = kTelemetrySpoolHeaderSize;
                return {};
            }
            evict_oldest_locked();
        }
    }

    [[nodiscard]] core::Status write_record_locked(std::uint64_t target, std::uint64_t aligned,
                                                   TelemetryStreamKind kind,
                                                   const TransportHeader& transport,
                                                   std::span<const std::byte> payload) noexcept {
        RecordHeader header{};
        header.stream_kind = static_cast<std::uint8_t>(kind);
        header.spool_seq = next_spool_seq;
        header.header = transport;
        header.payload_size = static_cast<std::uint32_t>(payload.size());
        header.payload_crc32c = core::integrity::crc32c(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size()));
        if (!pwrite_all(fd, &header, sizeof(header), target)) {
            degraded.store(true, std::memory_order_release);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (!payload.empty() && !pwrite_all(fd, payload.data(), payload.size(),
                                            target + kTelemetrySpoolRecordHeaderSize)) {
            degraded.store(true, std::memory_order_release);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (record_count == 0U) {
            oldest_offset = target;
        }
        write_offset = target + aligned;
        ++record_count;
        ++next_spool_seq;
        appended_count.fetch_add(1, std::memory_order_relaxed);
        buffered_count.store(record_count, std::memory_order_relaxed);
        if (!write_header_locked()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    [[nodiscard]] core::Status append_locked(TelemetryStreamKind kind,
                                             const TransportHeader& transport,
                                             std::span<const std::byte> payload) noexcept {
        if (fd < 0 || !open.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (!known_stream_kind(kind)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const std::uint64_t aligned = align8(kTelemetrySpoolRecordHeaderSize + payload.size());
        if (const core::Status valid = reject_append_locked(payload.size(), aligned);
            !valid.has_value()) {
            return valid;
        }
        std::uint64_t target = 0;
        if (const core::Status target_status = choose_append_target_locked(aligned, target);
            !target_status.has_value()) {
            return target_status;
        }
        return write_record_locked(target, aligned, kind, transport, payload);
    }

    void drain_shards_locked() noexcept {
        for (auto& shard : shards) {
            SpooledFrame frame{};
            while (shard.try_pop(frame).has_value()) {
                const auto bytes =
                    std::span<const std::byte>(frame.payload.data(), frame.payload_size);
                const core::Status status = append_locked(frame.kind, frame.header, bytes);
                if (!status.has_value()) {
                    // Append failure (oversized/degraded) is accounted as drop.
                    if (status.error() != core::ErrorCode::NotInitialized) {
                        dropped_count.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
        }
    }

    [[nodiscard]] bool shards_empty() const noexcept {
        for (const auto& shard : shards) {
            if (!shard.is_empty()) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool ready_now() const noexcept {
        if (!ready_hint.load(std::memory_order_acquire)) {
            return false;
        }
        const std::int64_t stamp = ready_stamp_ns.load(std::memory_order_acquire);
        if (stamp < 0) {
            return false;
        }
        const std::uint64_t now = steady_now_ns();
        const std::uint64_t stamp_u = static_cast<std::uint64_t>(stamp);
        return now >= stamp_u && now - stamp_u <= kHeartbeatTtlNs;
    }

    [[nodiscard]] bool cursor_in_valid_range(std::uint64_t cursor) const noexcept {
        if (record_count == 0U) {
            return false;
        }
        if (write_offset < oldest_offset) {
            return cursor >= oldest_offset ||
                   (cursor >= kTelemetrySpoolHeaderSize && cursor < write_offset);
        }
        return cursor >= oldest_offset && cursor < write_offset;
    }

    [[nodiscard]] std::size_t snapshot_callbacks(ReplayCallbacks* out) const noexcept {
        std::lock_guard<std::mutex> lock{callbacks_mutex};
        std::size_t count = 0;
        for (std::size_t i = 0; i < callback_count && i < kMaxReplayCallbacks; ++i) {
            if (callbacks[i].frame != nullptr) {
                out[count++] = callbacks[i];
            }
        }
        return count;
    }

    [[nodiscard]] bool skip_padding_locked() noexcept {
        if (write_offset >= oldest_offset || replay_cursor < oldest_offset) {
            return false;
        }
        std::array<std::uint8_t, 8> probe{};
        const bool zeros = pread_all(fd, probe.data(), probe.size(), replay_cursor) &&
                           std::all_of(probe.begin(), probe.end(),
                                       [](std::uint8_t b) noexcept { return b == 0U; });
        if (!zeros) {
            return false;
        }
        replay_cursor = kTelemetrySpoolHeaderSize;
        return true;
    }

    void fail_replay_read_locked() noexcept {
        const std::uint64_t end = (write_offset < oldest_offset && replay_cursor >= oldest_offset)
                                      ? config->max_bytes()
                                      : write_offset;
        if (end > replay_cursor) {
            skipped_count.fetch_add(end - replay_cursor, std::memory_order_relaxed);
        }
        replay_cursor = write_offset;
    }

    void notify_replay_chunk(const std::array<ReplayCallbacks, kMaxReplayCallbacks>& active,
                             std::size_t active_count, std::size_t delivered) noexcept {
        if (delivered == 0U) {
            return;
        }
        for (std::size_t cb = 0; cb < active_count; ++cb) {
            if (active[cb].chunk != nullptr) {
                active[cb].chunk(active[cb].context);
            }
        }
        static_cast<void>(write_header_locked());
    }

    void advance_replay_cursor_locked(std::uint64_t record_start, std::uint64_t aligned) noexcept {
        const std::uint64_t end = record_start + aligned;
        if (end == write_offset) {
            replay_cursor = write_offset;
        } else if (end >= config->max_bytes()) {
            replay_cursor = kTelemetrySpoolHeaderSize;
        } else {
            replay_cursor = end;
        }
    }

    void deliver_replay_chunk_locked() noexcept {
        std::array<ReplayCallbacks, kMaxReplayCallbacks> active{};
        const std::size_t active_count = snapshot_callbacks(active.data());
        if (active_count == 0U) {
            return;
        }
        while (live_publishers.load(std::memory_order_seq_cst) != 0U) {
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
        if (!has_replay_cursor || !cursor_in_valid_range(replay_cursor)) {
            replay_cursor = oldest_offset;
            has_replay_cursor = true;
        }
        std::size_t delivered = 0;
        SpooledFrame frame{};
        while (delivered < kTelemetrySpoolReplayChunk) {
            if (record_count == 0U || replay_cursor == write_offset) {
                break;
            }
            std::uint64_t aligned = 0;
            if (!read_record_locked(replay_cursor, frame, aligned)) {
                if (skip_padding_locked()) {
                    continue;
                }
                fail_replay_read_locked();
                break;
            }
            const std::uint64_t record_start = replay_cursor;
            const auto bytes = std::span<const std::byte>(frame.payload.data(), frame.payload_size);
            const TelemetryStreamKind kind = frame.kind;
            const TransportHeader transport = frame.header;
            for (std::size_t cb = 0; cb < active_count; ++cb) {
                active[cb].frame(active[cb].context, kind, transport, bytes);
            }
            ++delivered;
            replayed_count.fetch_add(1, std::memory_order_relaxed);
            ++persisted_replayed;
            advance_replay_cursor_locked(record_start, aligned);
        }
        notify_replay_chunk(active, active_count, delivered);
        if (replay_cursor == write_offset && shards_empty()) {
            has_replay_cursor = true;
            mode.store(TelemetrySpoolMode::Live, std::memory_order_seq_cst);
        }
    }

    void service_once() noexcept {
        if (!open.load(std::memory_order_acquire) || fd < 0) {
            return;
        }
        const bool ready = ready_now();
        TelemetrySpoolMode current = mode.load(std::memory_order_acquire);
        std::lock_guard<std::mutex> lock{io_mutex};
        if (current == TelemetrySpoolMode::Live) {
            if (!ready) {
                mode.store(TelemetrySpoolMode::Buffering, std::memory_order_release);
            }
            return;
        }
        if (current == TelemetrySpoolMode::Buffering) {
            drain_shards_locked();
            if (ready) {
                if (record_count > 0U) {
                    if (!has_replay_cursor || !cursor_in_valid_range(replay_cursor)) {
                        replay_cursor = oldest_offset;
                        has_replay_cursor = true;
                    }
                    mode.store(TelemetrySpoolMode::Replaying, std::memory_order_seq_cst);
                } else if (shards_empty()) {
                    replay_cursor = write_offset;
                    has_replay_cursor = true;
                    mode.store(TelemetrySpoolMode::Live, std::memory_order_seq_cst);
                }
            }
            return;
        }
        // Replaying.
        if (!ready) {
            mode.store(TelemetrySpoolMode::Buffering, std::memory_order_release);
            return;
        }
        drain_shards_locked();
        if (!has_callbacks.load(std::memory_order_acquire)) {
            return;
        }
        deliver_replay_chunk_locked();
    }

    void run(std::stop_token token) noexcept {
        while (!token.stop_requested()) {
            service_once();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    /// @brief WorkerThread body: enter the drain/replay loop.
    struct Body {
        Impl* self{nullptr}; ///< Owning spool state.
        /// @brief Run the drain/replay loop until stop is requested.
        /// @param token Stop token supplied by `WorkerThread`.
        void run(std::stop_token token) noexcept { self->run(token); }
    };

    /// @brief Native spool writer; declared last so it joins before members die.
    nexigen::runtime::WorkerThread<Body> worker_{};
};

TelemetrySpool::TelemetrySpool() noexcept : impl_(std::make_unique<Impl>()) {}

TelemetrySpool::~TelemetrySpool() {
    close();
}

core::Status TelemetrySpool::open(const TelemetrySpoolConfig& config) noexcept {
    const core::Result<ValidatedTelemetrySpoolConfig> validated =
        make_validated_telemetry_spool_config(config);
    if (!validated.has_value()) {
        close();
        return std::unexpected(validated.error());
    }
    return open(*validated);
}

core::Status TelemetrySpool::open(const ValidatedTelemetrySpoolConfig& config) noexcept {
    Impl& p = *impl_;
    close();
    p.config = config;
    p.thread_spec_failed = false;
    p.degraded.store(false, std::memory_order_release);
    p.reset_ring_locked();
    p.next_spool_seq = 1;
    p.persisted_dropped = 0;
    p.persisted_replayed = 0;
    p.appended_count.store(0, std::memory_order_relaxed);
    p.dropped_count.store(0, std::memory_order_relaxed);
    p.replayed_count.store(0, std::memory_order_relaxed);
    p.skipped_count.store(0, std::memory_order_relaxed);

    const int fd = ::open(std::string(config.path()).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        p.degraded.store(true, std::memory_order_release);
        return std::unexpected(core::ErrorCode::SystemError);
    }
    p.fd = fd;

    struct stat st{};
    bool existing = false;
    if (::fstat(fd, &st) == 0 && st.st_size >= static_cast<off_t>(kTelemetrySpoolHeaderSize)) {
        FileHeader header{};
        existing = pread_all(fd, &header, sizeof(header), 0) && p.header_compatible_locked(header);
    }
    const core::Status loaded =
        existing ? p.load_existing_file_locked(st) : p.initialize_new_file_locked();
    if (!loaded.has_value()) {
        ::close(fd);
        p.fd = -1;
        return loaded;
    }
    p.open.store(true, std::memory_order_release);
    p.mode.store(TelemetrySpoolMode::Buffering, std::memory_order_release);
    p.ready_hint.store(false, std::memory_order_release);
    p.ready_stamp_ns.store(-1, std::memory_order_release);
    p.has_replay_cursor = false;
    const core::Status started = p.worker_.start(config.worker_thread(), Impl::Body{&p});
    if (!started.has_value()) {
        if (config.worker_thread().has_requests() &&
            config.worker_thread().apply_mode() == runtime::ThreadApplyMode::Required) {
            p.thread_spec_failed = true;
        }
        p.open.store(false, std::memory_order_release);
        std::lock_guard<std::mutex> lock{p.io_mutex};
        if (p.fd >= 0) {
            static_cast<void>(p.write_header_locked());
            ::close(p.fd);
            p.fd = -1;
        }
        return started;
    }
    while (!p.worker_.ready()) {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
    p.thread_spec_failed = p.worker_.report().failed() != 0U;
    if (p.thread_spec_failed) {
        std::fprintf(stderr,
                     "nexigen-spool: event=thread_spec_warning role=spool failed=0x%x error=%s "
                     "detail=worker_spec_best_effort\n",
                     p.worker_.report().failed(),
                     core::to_string(p.worker_.report().first_error()).data());
    }
    return {};
}

void TelemetrySpool::close() noexcept {
    Impl& p = *impl_;
    p.open.store(false, std::memory_order_release);
    p.worker_.stop();
    std::lock_guard<std::mutex> lock{p.io_mutex};
    if (p.fd >= 0) {
        static_cast<void>(p.write_header_locked());
        ::close(p.fd);
        p.fd = -1;
    }
}

bool TelemetrySpool::is_open() const noexcept {
    return impl_->open.load(std::memory_order_acquire);
}

core::Status TelemetrySpool::append_record(TelemetryStreamKind kind, const TransportHeader& header,
                                           std::span<const std::byte> payload) noexcept {
    Impl& p = *impl_;
    if (!p.open.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    std::lock_guard<std::mutex> lock{p.io_mutex};
    return p.append_locked(kind, header, payload);
}

void TelemetrySpool::observe_frame(TelemetryStreamKind kind, const TransportHeader& header,
                                   std::span<const std::byte> payload) noexcept {
    Impl& p = *impl_;
    if (!p.open.load(std::memory_order_acquire)) {
        p.dropped_count.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (p.mode.load(std::memory_order_acquire) == TelemetrySpoolMode::Live) {
        return;
    }
    if (payload.size() > kTelemetrySpoolMaxPayload) {
        p.dropped_count.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    SpooledFrame frame{};
    frame.kind = kind;
    frame.header = header;
    frame.payload_size = static_cast<std::uint32_t>(payload.size());
    if (!payload.empty()) {
        std::memcpy(frame.payload.data(), payload.data(), payload.size());
    }
    const std::uint32_t shard = p.producer_shard();
    if (!p.shards[shard].try_push(frame).has_value()) {
        p.dropped_count.fetch_add(1, std::memory_order_relaxed);
    }
}

void TelemetrySpool::set_recorder_ready(bool ready) noexcept {
    Impl& p = *impl_;
    if (ready) {
        p.ready_stamp_ns.store(static_cast<std::int64_t>(steady_now_ns()),
                               std::memory_order_release);
        p.ready_hint.store(true, std::memory_order_release);
    } else {
        p.ready_hint.store(false, std::memory_order_release);
        p.ready_stamp_ns.store(-1, std::memory_order_release);
    }
}

bool TelemetrySpool::begin_live_publish() noexcept {
    Impl& p = *impl_;
    p.live_publishers.fetch_add(1, std::memory_order_seq_cst);
    if (p.mode.load(std::memory_order_seq_cst) != TelemetrySpoolMode::Live) {
        p.live_publishers.fetch_sub(1, std::memory_order_seq_cst);
        return false;
    }
    return true;
}

void TelemetrySpool::end_live_publish() noexcept {
    impl_->live_publishers.fetch_sub(1, std::memory_order_seq_cst);
}

void TelemetrySpool::set_replay_callbacks(TelemetrySpoolReplayCallback frame_callback,
                                          TelemetrySpoolChunkCallback chunk_callback,
                                          void* context) noexcept {
    Impl& p = *impl_;
    std::lock_guard<std::mutex> lock{p.callbacks_mutex};
    p.callbacks = {};
    p.callback_count = 0;
    if (frame_callback != nullptr) {
        p.callbacks[0] = Impl::ReplayCallbacks{frame_callback, chunk_callback, context};
        p.callback_count = 1;
    }
    p.has_callbacks.store(frame_callback != nullptr, std::memory_order_release);
}

void TelemetrySpool::add_replay_callbacks(TelemetrySpoolReplayCallback frame_callback,
                                          TelemetrySpoolChunkCallback chunk_callback,
                                          void* context) noexcept {
    Impl& p = *impl_;
    if (frame_callback == nullptr) {
        set_replay_callbacks(nullptr, nullptr, nullptr);
        return;
    }
    std::lock_guard<std::mutex> lock{p.callbacks_mutex};
    for (std::size_t i = 0; i < p.callback_count; ++i) {
        if (p.callbacks[i].context == context) {
            p.callbacks[i] = Impl::ReplayCallbacks{frame_callback, chunk_callback, context};
            p.has_callbacks.store(true, std::memory_order_release);
            return;
        }
    }
    if (p.callback_count < Impl::kMaxReplayCallbacks) {
        p.callbacks[p.callback_count++] =
            Impl::ReplayCallbacks{frame_callback, chunk_callback, context};
    } else {
        p.callbacks[Impl::kMaxReplayCallbacks - 1U] =
            Impl::ReplayCallbacks{frame_callback, chunk_callback, context};
    }
    p.has_callbacks.store(true, std::memory_order_release);
}

void TelemetrySpool::remove_replay_callbacks(void* context) noexcept {
    Impl& p = *impl_;
    // Serialize with the worker's deliver_replay_chunk_locked() so no callback
    // is in flight once the removal returns.
    std::lock_guard<std::mutex> io_lock{p.io_mutex};
    std::lock_guard<std::mutex> lock{p.callbacks_mutex};
    bool removed = false;
    for (std::size_t i = 0; i < p.callback_count; ++i) {
        if (p.callbacks[i].context == context) {
            for (std::size_t j = i + 1U; j < p.callback_count; ++j) {
                p.callbacks[j - 1U] = p.callbacks[j];
            }
            --p.callback_count;
            p.callbacks[p.callback_count] = Impl::ReplayCallbacks{};
            removed = true;
            break;
        }
    }
    if (removed) {
        bool any = false;
        for (std::size_t i = 0; i < p.callback_count; ++i) {
            if (p.callbacks[i].frame != nullptr) {
                any = true;
                break;
            }
        }
        p.has_callbacks.store(any, std::memory_order_release);
    }
}

TelemetrySpoolMode TelemetrySpool::mode() const noexcept {
    return impl_->mode.load(std::memory_order_acquire);
}

std::uint64_t TelemetrySpool::appended() const noexcept {
    return impl_->appended_count.load(std::memory_order_relaxed);
}

std::uint64_t TelemetrySpool::replayed() const noexcept {
    return impl_->replayed_count.load(std::memory_order_relaxed);
}

std::uint64_t TelemetrySpool::dropped() const noexcept {
    return impl_->dropped_count.load(std::memory_order_relaxed);
}

std::uint64_t TelemetrySpool::skipped_bytes() const noexcept {
    return impl_->skipped_count.load(std::memory_order_relaxed);
}

bool TelemetrySpool::degraded() const noexcept {
    return impl_->degraded.load(std::memory_order_acquire);
}

bool TelemetrySpool::worker_spec_failed() const noexcept {
    return impl_->thread_spec_failed;
}

std::uint64_t TelemetrySpool::buffered_records() const noexcept {
    return impl_->buffered_count.load(std::memory_order_relaxed);
}

std::string TelemetrySpool::to_string() const {
    const Impl& p = *impl_;
    const TelemetrySpoolMode current = p.mode.load(std::memory_order_relaxed);
    const char* mode_text = current == TelemetrySpoolMode::Live        ? "Live"
                            : current == TelemetrySpoolMode::Buffering ? "Buffering"
                                                                       : "Replaying";
    return "TelemetrySpool(path=" +
           (p.config.has_value() ? std::string(p.config->path()) : std::string{}) +
           ", mode=" + std::string(mode_text) +
           ", appended=" + std::to_string(p.appended_count.load(std::memory_order_relaxed)) +
           ", replayed=" + std::to_string(p.replayed_count.load(std::memory_order_relaxed)) +
           ", dropped=" + std::to_string(p.dropped_count.load(std::memory_order_relaxed)) +
           ", buffered=" + std::to_string(p.buffered_count.load(std::memory_order_relaxed)) +
           ", degraded=" + (p.degraded.load(std::memory_order_relaxed) ? "true" : "false") + ")";
}

} // namespace nexigen::com
