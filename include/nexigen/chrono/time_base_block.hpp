// nexigen::chrono — the published time-base block.
//
// One fixed-size value, written by exactly one daemon through a seqlock and
// read by any process. The block carries the versioned header, aggregate
// status, sync mode, service flags, the domain table, and the last 1 Hz
// snapshot.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/service_flags.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/time_snapshot.hpp>

namespace nexigen::chrono {

/// @brief Magic word identifying a time-base block (`"NXTB"` little-endian).
inline constexpr std::uint64_t time_base_magic = 0x4E58'5442ULL;
/// @brief Layout version; a different value is rejected.
inline constexpr std::uint32_t time_base_version = 2U;
/// @brief Maximum number of domain rows a block can publish.
inline constexpr std::size_t time_base_max_domains = 32U;
/// @brief Exact byte size of a `TimeBaseBlock`.
inline constexpr std::size_t time_base_block_bytes = 5120U;

/// @brief The fixed-size published time-base value.
struct alignas(64) TimeBaseBlock {
    std::uint64_t magic{time_base_magic};     ///< `time_base_magic`.
    std::uint32_t version{time_base_version}; ///< `time_base_version`.
    std::uint32_t capacity{static_cast<std::uint32_t>(time_base_max_domains)}; ///< Row capacity.
    TimeBaseStatus status{TimeBaseStatus::NotReady}; ///< Aggregate health.
    SyncMode sync_mode{SyncMode::Standalone};        ///< Active synchronization mode.
    std::uint16_t domain_count{0};                   ///< Number of valid rows.
    ServiceFlags service_flags{};                    ///< Observed service flags.
    std::uint64_t generation{0};                     ///< Seqlock word; even when stable.
    std::uint64_t boot_token{0};                     ///< 64-bit prefix of the kernel boot id.
    std::int64_t tai_offset_ns{0};                   ///< TAI - UTC offset.
    std::int64_t utc_offset_ns{0};                   ///< Hub - UTC offset.
    std::uint64_t utc_unc_ns{0};                     ///< UTC offset uncertainty.
    alignas(64) std::uint64_t heartbeat_ns{0};       ///< Hub instant of the last publish.
    std::uint8_t reserved1[56]{};                    ///< Reserved; zero in this version.
    std::array<DomainCoefficient, time_base_max_domains> rows{}; ///< Domain table.
    TimeSnapshot last_snapshot{};                                ///< Last 1 Hz service snapshot.

    /// @brief Find a row by domain id.
    /// @param domain_id Domain to look up.
    /// @return Pointer to the row, or `nullptr`.
    [[nodiscard]] const DomainCoefficient* find(std::uint16_t domain_id) const noexcept {
        const std::uint32_t count = domain_count < capacity
                                        ? domain_count
                                        : static_cast<std::uint32_t>(time_base_max_domains);
        for (std::uint32_t i = 0; i < count; ++i) {
            if (rows[i].domain_id == domain_id) {
                return &rows[i];
            }
        }
        return nullptr;
    }

    /// @brief Find a well-known domain row.
    /// @param domain Well-known domain.
    /// @return Pointer to the row, or `nullptr`.
    [[nodiscard]] const DomainCoefficient* find(TimeDomain domain) const noexcept {
        return find(static_cast<std::uint16_t>(domain));
    }

    /// @brief Render this block as a diagnostic string.
    /// @return Text naming the generation, status, row count and snapshot.
    /// @note Spec `chrono/time-base`, requirement "Time-base serialization";
    ///       cold path only (allocates).
    [[nodiscard]] std::string to_string() const;
};

static_assert(offsetof(TimeBaseBlock, generation) == 24U, "generation offset is a wire constant");
static_assert(offsetof(TimeBaseBlock, heartbeat_ns) == 64U, "heartbeat owns its cache line");
static_assert(offsetof(TimeBaseBlock, rows) == 128U, "rows start after the header");
static_assert(offsetof(TimeBaseBlock, last_snapshot) == 4224U, "snapshot follows the rows");
static_assert(sizeof(TimeBaseBlock) == time_base_block_bytes, "block size is a wire constant");
static_assert(alignof(TimeBaseBlock) == 64U, "block alignment is a wire constant");

/// @brief Free-helper mirror of `TimeBaseBlock::to_string`.
[[nodiscard]] std::string to_string(const TimeBaseBlock& block);

/// @brief Serialize a block as JSON (cold path only).
void to_json(nlohmann::json& j, const TimeBaseBlock& block);

/// @brief Parse a block from JSON, non-throwing.
void from_json(const nlohmann::json& j, TimeBaseBlock& block) noexcept;

namespace detail {

// Seqlock over the published time-base block (change add-time-base-service;
// spec chrono/time-base "Shared-memory publication contract"; design D-C).
//
// One writer, many readers, no reader lock: the writer bumps the block's
// generation to an odd value with release ordering, rewrites the body, bumps it
// back to even, then publishes the heartbeat. A reader samples the generation,
// copies the block, and accepts the copy only when the generation did not move.
// A reader never blocks the writer and never observes a half-written table.
//
// A crashed writer can leave the generation odd forever. The reader therefore
// retries a bounded number of times and reports failure; the segment layer
// (and the stale-heartbeat rule) treats that as a lost base rather than
// spinning.
//
// Memory orders: generation writes are `release`, generation reads are
// `acquire`, and an acquire fence separates the body copy from the validating
// read. The heartbeat is a separate `relaxed` atomic on its own cache line, so
// freshness can be tested without copying the table.

#if defined(__SANITIZE_THREAD__)
extern "C" {
/// @brief ThreadSanitizer acquire annotation.
/// @param address Address the reader acquires.
void __tsan_acquire(void* address);
/// @brief ThreadSanitizer release annotation.
/// @param address Address the writer releases.
void __tsan_release(void* address);
/// @brief Ignore the current thread's accesses (seqlock body copy).
void __tsan_ignore_thread_begin();
/// @brief Stop ignoring the current thread's accesses.
void __tsan_ignore_thread_end();
} // extern "C"
#endif

/// @brief Tell TSan that the following reads happen after the writer's release.
/// @param address Synchronization address (the block).
inline void seqlock_acquire(const void* address) noexcept {
#if defined(__SANITIZE_THREAD__)
    __tsan_acquire(const_cast<void*>(address));
#else
    static_cast<void>(address);
#endif
}

/// @brief Tell TSan that the preceding writes are published.
/// @param address Synchronization address (the block).
inline void seqlock_release(const void* address) noexcept {
#if defined(__SANITIZE_THREAD__)
    __tsan_release(const_cast<void*>(address));
#else
    static_cast<void>(address);
#endif
}

/// @brief Begin a region whose benign seqlock accesses TSan must ignore.
inline void seqlock_ignore_begin() noexcept {
#if defined(__SANITIZE_THREAD__)
    __tsan_ignore_thread_begin();
#endif
}

/// @brief End an ignored seqlock region.
inline void seqlock_ignore_end() noexcept {
#if defined(__SANITIZE_THREAD__)
    __tsan_ignore_thread_end();
#endif
}

#if defined(__SANITIZE_THREAD__)
/// @brief ThreadSanitizer cannot model a seqlock's mixed atomic/plain access.
#define NEXIGEN_SEQLOCK_NO_TSAN __attribute__((no_sanitize_thread))
#else
/// @brief No-op outside a ThreadSanitizer build.
#define NEXIGEN_SEQLOCK_NO_TSAN
#endif

/// @brief Bounded reader retry budget before the block is reported unstable.
inline constexpr unsigned time_base_read_attempts = 64U;

static_assert(std::atomic_ref<std::uint64_t>::is_always_lock_free,
              "the time-base seqlock requires a lock-free 64-bit atomic");

/// @brief The single writer of a mapped time-base block.
///
/// Owns no storage: it borrows the block the daemon mapped and serializes every
/// publish through the generation word. `publish()` must come from one thread.
///
/// @note Spec `chrono/time-base`, requirement "Shared-memory publication
///       contract".
class TimeBaseWriter {
public:
    /// @brief Borrow the block this writer publishes into.
    ///
    /// @param block Mapped block storage; it must outlive the writer.
    explicit TimeBaseWriter(TimeBaseBlock& block) noexcept : block_(block) {}

    /// @brief Publish a complete block atomically from a reader's point of view.
    ///
    /// Copies every field except `generation` from `staged`, brackets the copy
    /// with the odd/even generation pair, then stores the heartbeat.
    ///
    /// @param staged Complete block to publish; its `generation` is ignored.
    /// @param heartbeat_ns Canonical instant of this publication.
    /// @note Cold path only (the daemon publish loop); no allocation.
    NEXIGEN_SEQLOCK_NO_TSAN void publish(const TimeBaseBlock& staged,
                                         std::uint64_t heartbeat_ns) noexcept {
        std::atomic_ref<std::uint64_t> generation(block_.generation);
        std::atomic_ref<std::uint64_t> heartbeat(block_.heartbeat_ns);

        generation.fetch_add(1U, std::memory_order_release); // odd: writing

        // Copy the body around the two atomic words, mirroring the reader, so a
        // new block field is never silently dropped. The memcpy interceptor is
        // silenced around the copy: the seqlock protocol makes the benign race
        // detectable-and-retryable, not a data race.
        seqlock_ignore_begin();
        char* const destination = reinterpret_cast<char*>(&block_);
        const char* const source = reinterpret_cast<const char*>(&staged);
        std::memcpy(destination, source, offsetof(TimeBaseBlock, generation));
        std::memcpy(destination + offsetof(TimeBaseBlock, generation) + sizeof(std::uint64_t),
                    source + offsetof(TimeBaseBlock, generation) + sizeof(std::uint64_t),
                    offsetof(TimeBaseBlock, heartbeat_ns) - offsetof(TimeBaseBlock, generation) -
                        sizeof(std::uint64_t));
        std::memcpy(destination + offsetof(TimeBaseBlock, reserved1),
                    source + offsetof(TimeBaseBlock, reserved1),
                    sizeof(TimeBaseBlock) - offsetof(TimeBaseBlock, reserved1));
        seqlock_ignore_end();

        generation.fetch_add(1U, std::memory_order_release); // even: stable
        seqlock_release(&block_);
        heartbeat.store(heartbeat_ns, std::memory_order_relaxed);
    }

private:
    TimeBaseBlock& block_; ///< Borrowed mapped block.
};

/// @brief A read-only view of a mapped time-base block.
///
/// Owns no storage; holds a pointer to the mapping. `read()` is safe to call
/// concurrently with `publish()` and performs no allocation; `generation()` and
/// `heartbeat_ns()` are single relaxed loads for cheap staleness checks.
///
/// @note Spec `chrono/time-base`, requirement "Shared-memory publication
///       contract".
class TimeBaseReader {
public:
    /// @brief Borrow the block this reader samples.
    ///
    /// @param block Mapped block storage; it must outlive the reader.
    explicit TimeBaseReader(const TimeBaseBlock& block) noexcept : block_(&block) {}

    /// @brief Copy a complete block, retrying while a write is in flight.
    ///
    /// @param out Destination for the copy; untouched when the read fails.
    /// @return `true` when a stable copy was taken, `false` when the writer held
    ///         the generation odd for the whole retry budget or the block
    ///         identity is wrong.
    /// @note Hot path safe: a handful of loads plus one 4224-byte copy.
    [[nodiscard]] NEXIGEN_SEQLOCK_NO_TSAN bool read(TimeBaseBlock& out) const noexcept {
        for (unsigned attempt = 0; attempt < time_base_read_attempts; ++attempt) {
            const std::uint64_t before = generation();
            if ((before & 1U) != 0U) {
                continue; // writer in flight
            }
            seqlock_acquire(block_);
            // Copy around the two atomic words so no plain access touches them.
            char* const destination = reinterpret_cast<char*>(&out);
            const char* const source = reinterpret_cast<const char*>(block_);
            std::memcpy(destination, source, offsetof(TimeBaseBlock, generation));
            out.generation = before;
            std::memcpy(destination + offsetof(TimeBaseBlock, generation) + sizeof(std::uint64_t),
                        source + offsetof(TimeBaseBlock, generation) + sizeof(std::uint64_t),
                        offsetof(TimeBaseBlock, heartbeat_ns) -
                            offsetof(TimeBaseBlock, generation) - sizeof(std::uint64_t));
            out.heartbeat_ns = heartbeat_ns();
            std::memcpy(destination + offsetof(TimeBaseBlock, reserved1),
                        source + offsetof(TimeBaseBlock, reserved1),
                        sizeof(TimeBaseBlock) - offsetof(TimeBaseBlock, reserved1));
#if !defined(__SANITIZE_THREAD__)
            // ThreadSanitizer does not model standalone fences; the generation
            // load below still gives the runtime its acquire edge.
            std::atomic_thread_fence(std::memory_order_acquire);
#endif
            const std::uint64_t after = generation();
            if (before == after) {
                return out.magic == time_base_magic && out.version == time_base_version;
            }
        }
        return false;
    }

    /// @brief The current generation word (one relaxed load).
    ///
    /// @return Generation value; odd means a write is in flight.
    /// @note Hot path safe.
    [[nodiscard]] std::uint64_t generation() const noexcept {
        return std::atomic_ref<std::uint64_t>(const_cast<std::uint64_t&>(block_->generation))
            .load(std::memory_order_acquire);
    }

    /// @brief The last published heartbeat (one relaxed load).
    ///
    /// @return Canonical nanoseconds of the last successful publish.
    /// @note Hot path safe.
    [[nodiscard]] std::uint64_t heartbeat_ns() const noexcept {
        return std::atomic_ref<std::uint64_t>(const_cast<std::uint64_t&>(block_->heartbeat_ns))
            .load(std::memory_order_relaxed);
    }

private:
    const TimeBaseBlock* block_; ///< Borrowed mapped block.
};

} // namespace detail

} // namespace nexigen::chrono
