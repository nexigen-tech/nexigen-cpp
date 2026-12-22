// nexigen::logging — shared hot-path producer pipeline with per-thread
// multi-producer sharding (change add-serialization-and-wait-free-logging,
// design D5/D6/D9; specs logging/multi-producer, logging/log-record).
//
// The entire accepted-record path for every asynchronous logger lives here,
// in this exact order, because the ≤ 20 ns budget is spent against it:
//
//   1. level filter   : one relaxed load + compare (≈ 1 ns, short-circuit
//                       path ENDS here — no stamp, no ring, no TLS work)
//   2. shard slot     : thread_local registration lookup — a scan over ≤ 8
//                       entries on the thread's own TLS; the FIRST call per
//                       (thread, producer) additionally claims a free slot with
//                       a bounded CAS scan over the slot-state cells and
//                       publishes `active` (release). Steady state touches NO
//                       shared atomic at all. A thread-local registration
//                       destructor marks the slot Draining on thread exit.
//   3. thread id      : thread_local cached SYS_gettid, syscall on first use
//                       per thread only (D5)
//   4. stamp          : the SHARD's calibrated TSC source (design D6: one
//                       StampSource per slot keeps sampling single-writer,
//                       so re-anchoring/monotonic clamp stay race-free with
//                       no atomics)
//   5. (throttle)     : windowed budget in shard-owned plain state; enabled/
//                       policy shared, written only before the worker starts
//   6. argument pack  : fixed-offset memcpy of the compile-time pack into the
//                       record's inline blob + the type-erased render
//                       callback (NO std::format on this thread)
//   7. ring try_push  : the shard's own wait-free release store publishes
//                       the slot — the same single release as the old SPSC
//
// WAIT-FREE: no mutex, no spin, no yield, no sleep, no CAS anywhere on the
// accepted path. A full shard drops and counts on the OWNER's cache line;
// one thread's stall can never slow another thread's shard.
//
// MULTI-PRODUCER CONTRACT (spec logging/multi-producer): up to MaxThreads
// (32 by default) distinct producer threads may call emit() on ONE Producer;
// each thread owns exactly one SpscRingBuffer shard (its own SPSC pair with
// the single consumer = the logger's worker thread). Threads beyond the pool
// are dropped and counted (slot_exhausted). dropped()/ring_size() are
// relaxed cross-shard SNAPSHOTS — an observation, never synchronization —
// safe from third threads.
//
// Zero-allocation: shards, per-slot stamp sources, stats, staging — all
// inline fixed storage built with the object. initialize() calibrates the
// stamp sources (cold sleep ~2 ms each) before the first record.
//
// Result usage rule (see core/result.hpp): callers branch on has_value();
// never call .value().
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <sys/syscall.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/runtime/shard_pool.hpp>
#include <nexigen/runtime/spsc_ring_buffer.hpp>
#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/logging/arg_pack.hpp>
#include <nexigen/logging/format_param.hpp>
#include <nexigen/logging/level_control.hpp>
#include <nexigen/logging/spam_shard_state.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/dropped_stats.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/log_record.hpp>
#include <nexigen/logging/throttle_config.hpp>
#include <nexigen/core/concurrency_policy.hpp>

namespace nexigen::logging::detail {

/// @brief Resolve and cache this thread's Linux OS thread id.
///
/// The `SYS_gettid` syscall runs once per thread on first use; steady-state
/// calls read the `thread_local` value. TIDs are positive, so 0 doubles as
/// "unresolved" without a separate flag byte.
///
/// @return Positive Linux thread id for the calling thread.
/// @note Spec `logging/log-record`, requirement "Cached thread identity".
[[nodiscard]] inline std::uint32_t cached_thread_id() noexcept {
    thread_local std::uint32_t tid = 0U;
    if (tid == 0U) {
        tid = static_cast<std::uint32_t>(::syscall(SYS_gettid));
    }
    return tid;
}

// Two-level hot-path anti-spam (change rework-logging-hot-path-engine, design
// D5; spec logging/spam-protection).
//
// Level 1: repeat suppression — collapse consecutive identical messages per
// shard by comparing source_location + format pointer + arg_payload_ bytes.
// Level 2: per-shard token-bucket rate limiter with bypass_min_level.
//
// All checks are wait-free (one relaxed load + compare). No mutex, spin, or
// CAS loop on the hot path.

/// @brief Two-level anti-spam state: repeat suppression plus token-bucket limiting.
///
/// One instance is shared by every producer of one logger; the per-shard mutable
/// state lives in `SpamShardState`, so all checks here are wait-free (a relaxed
/// load plus a compare). The hot-path quota fields are per-field atomics
/// (design D5, change fix-p1-races-process-correctness): `set_config` may run
/// concurrently with producers, and every consumed field reads as a whole
/// old-or-new value (field-atomic, eventually consistent; never byte-torn) with
/// no mutex and no stall.
///
/// @note Spec `logging/spam-protection`, requirement "Dynamic quota updates are
///       race-free"; the former "wait-free reconfiguration" claim is replaced by
///       these honest per-field semantics.
class SpamProtection {
public:
    /// @brief Construct with a published quota snapshot.
    ///
    /// @param cfg Initial quotas copied field by field; the default
    ///        `SpamProtectionConfig` is the documented engine default.
    explicit SpamProtection(const SpamProtectionConfig& cfg = {}) noexcept
        : enable_repeat_suppression_(cfg.enable_repeat_suppression),
          repeat_suppression_window_ms_(cfg.repeat_suppression_window_ms),
          max_messages_per_sec_per_shard_(cfg.max_messages_per_sec_per_shard),
          bypass_min_level_(cfg.bypass_min_level) {}

    /// @brief Publish new quotas for concurrent producers (control plane).
    ///
    /// Writer side of the runtime reconfiguration: one relaxed store per field.
    /// A producer concurrently loading any single field observes a whole
    /// old-or-new value; a per-field boundary mixture within one emit call is
    /// tolerated and documented in the requirement text.
    ///
    /// @param cfg New quotas to publish field by field.
    /// @note Spec `logging/spam-protection`, requirement "Dynamic quota updates
    ///       are race-free".
    void set_config(const SpamProtectionConfig& cfg) noexcept {
        enable_repeat_suppression_.store(cfg.enable_repeat_suppression, std::memory_order_relaxed);
        repeat_suppression_window_ms_.store(cfg.repeat_suppression_window_ms,
                                            std::memory_order_relaxed);
        max_messages_per_sec_per_shard_.store(cfg.max_messages_per_sec_per_shard,
                                              std::memory_order_relaxed);
        bypass_min_level_.store(cfg.bypass_min_level, std::memory_order_relaxed);
    }

    /// @brief Test whether repeat suppression is armed.
    ///
    /// Hot-path guard: true only when repeat suppression is enabled. The
    /// producer skips the roughly 70 ns message-hash computation when this is
    /// false (the default), because `check_repeat` would short-circuit and never
    /// read the hash.
    ///
    /// @return `true` when repeat suppression is currently enabled.
    /// @note Spec `logging/spam-protection`, requirement "Repeat suppression
    ///       collapses identical messages".
    [[nodiscard]] bool repeat_suppression_enabled() const noexcept {
        return enable_repeat_suppression_.load(std::memory_order_relaxed);
    }

    /// @brief Snapshot the currently published quotas.
    ///
    /// Cold-path diagnostic: loads each field once. A concurrent `set_config`
    /// can yield a per-field valid mixture, never a torn field.
    ///
    /// @return Copy of the published quotas.
    [[nodiscard]] SpamProtectionConfig config() const noexcept {
        SpamProtectionConfig cfg{};
        cfg.enable_repeat_suppression = enable_repeat_suppression_.load(std::memory_order_relaxed);
        cfg.repeat_suppression_window_ms =
            repeat_suppression_window_ms_.load(std::memory_order_relaxed);
        cfg.max_messages_per_sec_per_shard =
            max_messages_per_sec_per_shard_.load(std::memory_order_relaxed);
        cfg.bypass_min_level = bypass_min_level_.load(std::memory_order_relaxed);
        return cfg;
    }

    /// @brief Level 1: decide whether a message is a repeat to suppress.
    ///
    /// Compares the message identity hash with the shard's previous hash and
    /// updates the shard's repeat tracking. Window expiry forces a summary
    /// emission and restarts the repeat window; a changed message resets the
    /// tracking and lets the caller emit the pending summary.
    ///
    /// @param state Shard-owned mutable anti-spam state; owner thread only.
    /// @param msg_hash Hash of source location, format pointer and packed args.
    /// @param now_ns Monotonic timestamp of the record, in nanoseconds.
    /// @return `true` when the message should be enqueued, `false` when it is a
    ///         suppressed duplicate.
    /// @warning `state` is single-writer per shard: only the shard's owner thread
    ///          may call this.
    /// @note Spec `logging/spam-protection`, requirement "Repeat suppression
    ///       collapses identical messages".
    [[nodiscard]] bool check_repeat(SpamShardState& state, std::uint64_t msg_hash,
                                    std::uint64_t now_ns) noexcept {
        if (!enable_repeat_suppression_.load(std::memory_order_relaxed)) {
            return true;
        }
        if (state.last_hash == msg_hash && state.repeat_count > 0) {
            // Window expiry: force summary and reset.
            const std::uint64_t window_ns =
                static_cast<std::uint64_t>(
                    repeat_suppression_window_ms_.load(std::memory_order_relaxed)) *
                1'000'000ULL;
            if (window_ns > 0 && now_ns - state.repeat_window_start >= window_ns) {
                state.repeat_count = 1;
                state.repeat_window_start = now_ns;
                return true; // emit summary + new message
            }
            ++state.repeat_count;
            return false; // suppressed
        }
        // Different message: reset repeat tracking.
        if (state.repeat_count > 0) {
            state.repeat_count = 0; // caller emits summary
        }
        state.last_hash = msg_hash;
        state.repeat_count = 1;
        state.repeat_window_start = now_ns;
        return true;
    }

    /// @brief Take a pending repeat summary and clear the counter.
    ///
    /// @param state Shard-owned mutable anti-spam state; owner thread only.
    /// @param count_out Receives the number of suppressed repeats on success;
    ///        untouched when no summary is pending.
    /// @return `true` when `count_out` was filled, `false` when the repeat count
    ///         is at most one.
    /// @note Spec `logging/spam-protection`, requirement "Repeat suppression
    ///       collapses identical messages"; the emitted line is
    ///       `[SUPPRESSED] Last message repeated N times`.
    [[nodiscard]] bool should_emit_summary(SpamShardState& state,
                                           std::uint32_t& count_out) noexcept {
        if (state.repeat_count > 1) {
            count_out = state.repeat_count;
            state.repeat_count = 0;
            return true;
        }
        return false;
    }

    /// @brief Level 2: per-shard token bucket, deciding whether a record passes.
    ///
    /// Records at or above `bypass_min_level` always pass; a zero quota means no
    /// limit. Otherwise a one-second window is rolled over and the record is
    /// compared against `max_messages_per_sec_per_shard`; a rejected record
    /// increments the shard's `throttled_count` and returns `false`.
    ///
    /// @param state Shard-owned mutable anti-spam state; owner thread only.
    /// @param level Severity of the record being emitted.
    /// @param now_ns Monotonic timestamp of the record, in nanoseconds.
    /// @return `true` when the record may continue through the pipeline,
    ///         `false` when it was throttled (already counted).
    /// @warning `state` is single-writer per shard: only the shard's owner thread
    ///          may call this.
    /// @note Spec `logging/spam-protection`, requirement "Per-shard token-bucket
    ///       rate limiter"; wait-free, one atomic read plus a compare.
    [[nodiscard]] bool check_rate_limit(SpamShardState& state, core::LogLevel level,
                                        std::uint64_t now_ns) noexcept {
        // bypass_min_level: always pass.
        if (level >= bypass_min_level_.load(std::memory_order_relaxed)) {
            return true;
        }
        // No limit configured.
        if (const std::uint32_t max_per_second =
                max_messages_per_sec_per_shard_.load(std::memory_order_relaxed);
            max_per_second == 0) {
            return true;
        }
        // Window rollover.
        const std::uint64_t window_ns = 1'000'000'000ULL; // 1 second
        if (state.window_start_ns == 0 || now_ns - state.window_start_ns >= window_ns) {
            state.window_start_ns = now_ns;
            state.tokens_used = 0;
        }
        if (const std::uint32_t max_per_second =
                max_messages_per_sec_per_shard_.load(std::memory_order_relaxed);
            state.tokens_used >= max_per_second) {
            state.throttled_count.fetch_add(1, std::memory_order_relaxed);
            state.throttled_total.fetch_add(1, std::memory_order_relaxed);
            return false; // throttled
        }
        ++state.tokens_used;
        return true;
    }

    /// @brief Render the quotas as a cold-path diagnostic string.
    ///
    /// @return Text of the form `SpamProtection(<quota dump>)`.
    /// @note Project mandate 9 (cold-path `to_string`); the snapshot is only
    ///       per-field consistent, never a linearized view of all quotas.
    [[nodiscard]] std::string to_string() const {
        return "SpamProtection(" + config().to_string() + ")";
    }

private:
    /// Flag read by the hot-path guard in `repeat_suppression_enabled()`.
    std::atomic<bool> enable_repeat_suppression_;
    /// Repeat window length in milliseconds; 0 disables window expiry.
    std::atomic<std::uint32_t> repeat_suppression_window_ms_;
    /// Per-shard messages allowed per second; 0 means no limit.
    std::atomic<std::uint32_t> max_messages_per_sec_per_shard_;
    /// Minimum level that always bypasses the token bucket.
    std::atomic<core::LogLevel> bypass_min_level_;
};

/// @brief Free cold-path helper mirroring the member rendering.
///
/// @param sp Anti-spam state to render.
/// @return `sp.to_string()`.
/// @note Project mandate 9 (free `to_string` beside the member).
[[nodiscard]] inline std::string to_string(const SpamProtection& sp) {
    return sp.to_string();
}

/// @brief Compute the identity hash of one message for repeat suppression.
///
/// FNV-1a over the source file, line, format string and packed argument bytes;
/// a serial dependent-multiply chain costing roughly 70 ns, which is why the
/// producer calls it only when suppression is armed. Null pointers are skipped,
/// so a synthesized record hashes deterministically from its non-null parts.
///
/// @param file Source file name from `std::source_location` (may be null).
/// @param line Source line number.
/// @param fmt Format-string pointer (may be null).
/// @param args Packed argument bytes (may be null).
/// @param args_len Number of valid bytes in `args`.
/// @return 64-bit FNV-1a hash of the identity fields.
/// @note Spec `logging/spam-protection`, requirement "Repeat suppression
///       collapses identical messages"; wait-free and allocation-free.
[[nodiscard]] inline std::uint64_t message_hash(const char* file, std::uint32_t line,
                                                const char* fmt, const char* args,
                                                std::uint16_t args_len) noexcept {
    std::uint64_t h = 14695981039346656037ULL; // FNV-1a offset
    auto mix = [&h](const char* p, std::size_t n) noexcept {
        for (std::size_t i = 0; i < n; ++i) {
            h ^= static_cast<std::uint64_t>(static_cast<unsigned char>(p[i]));
            h *= 1099511628211ULL;
        }
    };
    if (file != nullptr) {
        mix(file, std::strlen(file));
    }
    mix(reinterpret_cast<const char*>(&line), sizeof line);
    if (fmt != nullptr) {
        mix(fmt, std::strlen(fmt));
    }
    if (args != nullptr && args_len > 0) {
        mix(args, args_len);
    }
    return h;
}

/// @brief The hot-path pipeline shared by `ConsoleLogger` and `FileLogger`.
///
/// Composed (not inherited) by each concrete logger, which exposes the
/// `concepts::Logger` surface over it. Holds a fixed array of per-thread SPSC
/// shards plus all calibration, throttle, anti-spam and staging storage inline,
/// so an initialized producer never allocates.
///
/// Each producer thread owns exactly one shard slot; the single consumer (the
/// logger's worker thread) drains all shards. The first call per (thread,
/// producer) claims a free slot with a bounded CAS scan plus a release publish;
/// afterwards the `thread_local` registration resolves the slot with no shared
/// atomic touched. The registration destructor marks the slot Draining; the
/// consumer frees it after the ring is empty. Threads beyond the pool are
/// dropped and counted (`slot_exhausted`) instead of blocking. The accepted path
/// is wait-free: no mutex, spin, yield, sleep or CAS loop. A full shard drops
/// and counts on the owner's cache line, so one thread's stall never slows
/// another thread's shard.
///
/// @tparam ShardCapacity Records per shard ring; must be a positive power of
///         two (enforced by `static_assert`).
/// @tparam MessageCapacity Inline argument-blob bytes per record.
/// @tparam MaxThreads Number of registrable producer slots (at least 1).
/// @note Spec `logging/multi-producer`, requirements "Pre-allocated per-thread
///       shard array", "Thread-local slot registration", and "Sharded drop
///       accounting without contention".
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads = 32,
          core::concepts::MeterLike M = core::NullMeter>
class Producer {
    static_assert(ShardCapacity >= 1 && (ShardCapacity & (ShardCapacity - 1)) == 0,
                  "shard capacity must be a positive power of two");
    static_assert(MaxThreads >= 1, "shard pool must hold at least one slot");
    using MeterCounter = std::remove_cvref_t<
        decltype(**std::declval<M&>()
                       .template create_counter<core::ConcurrencyPolicy::MultiThreaded>("", ""))>;

    /// @brief Immutable counter table published by `bind_meter`.
    ///
    /// One instance is owned by the producer; the atomic pointer below publishes
    /// it with a release store, and the accepted path reads it with one acquire
    /// load. All fields are `MultiThreaded` counters because every producer
    /// thread records them.
    struct alignas(64) Counters {
        MeterCounter* accepted{nullptr};
        MeterCounter* rate_limited{nullptr};
        MeterCounter* buffer_full{nullptr};
        MeterCounter* slot_exhausted{nullptr};
        MeterCounter* suppressed_repeat{nullptr};
        MeterCounter* suppressed_rate{nullptr};
    };

public:
    /// @brief Create the producer's counters from the supplied meter.
    ///
    /// Cold path. Builds one immutable table, then publishes it with a release
    /// store; a failure leaves the table unpublished and returns the provider
    /// error. `core::NullMeter` instantiations compile the whole body away.
    ///
    /// @param meter Borrowed meter, or `nullptr` to leave counters unpublished.
    /// @return Empty status when every counter was created (or no meter was
    ///         supplied), otherwise the first provider error.
    /// @note Spec `logging/multi-producer`, requirement "Meter counters for
    ///       accepted and dropped records".
    /// @note One-shot in effect: re-binding a real meter creates a fresh counter
    ///       set and orphans the previous one, whose storage the metric provider
    ///       owns for its lifetime (there is no public release API).
    [[nodiscard]] core::Status bind_meter(M* meter) noexcept {
        if constexpr (std::is_same_v<M, core::NullMeter>) {
            static_cast<void>(meter);
            return {};
        } else {
            if (meter == nullptr) {
                counters_.store(nullptr, std::memory_order_release);
                return {};
            }
            Counters next{};
            const auto create = [&](MeterCounter* Counters::* slot, std::string_view name) {
                auto created =
                    meter->template create_counter<core::ConcurrencyPolicy::MultiThreaded>(name,
                                                                                           "1");
                if (!created.has_value()) {
                    return core::Status{std::unexpected(created.error())};
                }
                next.*slot = *created;
                return core::Status{};
            };
            if (const core::Status status = create(&Counters::accepted, "accepted"); !status) {
                return status;
            }
            if (const core::Status status = create(&Counters::rate_limited, "dropped.rate_limited");
                !status) {
                return status;
            }
            if (const core::Status status = create(&Counters::buffer_full, "dropped.buffer_full");
                !status) {
                return status;
            }
            if (const core::Status status =
                    create(&Counters::slot_exhausted, "dropped.slot_exhausted");
                !status) {
                return status;
            }
            if (const core::Status status =
                    create(&Counters::suppressed_repeat, "suppressed_repeat_total");
                !status) {
                return status;
            }
            if (const core::Status status =
                    create(&Counters::suppressed_rate, "suppressed_rate_total");
                !status) {
                return status;
            }
            counters_storage_ = next;
            counters_.store(&counters_storage_, std::memory_order_release);
            return {};
        }
    }

    /// @brief Record type stored in every shard and rendered by the sinks.
    using Record = LogRecord<MessageCapacity>;

    /// @brief Per-shard producer positions captured at a flush barrier.
    ///
    /// Forwarded from the shard pool so the worker can name the type without
    /// reaching into the pool template.
    using FlushTargets =
        typename nexigen::runtime::ShardPool<Record, ShardCapacity, MaxThreads>::FlushTargets;

    /// @brief Shard pool: one SPSC ring plus accounting cell per thread slot.
    ///
    /// Slot registration, exhaustion counting and the consumer drain live in
    /// `core/ShardPool` (runtime/shard_pool.hpp). Slot `s`'s producer end is
    /// touched ONLY by its owner thread; the worker consumes all shards.
    nexigen::runtime::ShardPool<Record, ShardCapacity, MaxThreads> pool_{};

    /// @brief One stamp source per slot (design D6).
    ///
    /// `sample()` writes `last_ns_` and the re-anchoring state, so single-writer
    /// per slot keeps the clock race-free with zero atomics.
    std::array<chrono::StampSource, MaxThreads> stamps_{};

    /// @brief Shared runtime level threshold (relaxed cell, own cache line).
    LevelControl level_{};

    /// @brief Shared throttle policy read by producers on the emit path.
    ///
    /// Plain fields written once by `configure_throttle()` before the worker
    /// starts; the happens-before edge is thread creation.
    struct {
        /// Accepted records per window; 0 disables the budget.
        std::uint64_t max_records_per_window{0};
        /// Window length in nanoseconds; 0 disables the budget.
        std::uint64_t window_ns{0};
        /// Whether both quotas above are non-zero and throttle is active.
        bool enabled{false};
    } policy_{};

    /// @brief Anti-spam: repeat suppression plus token-bucket rate limiting.
    ///
    /// Default: both OFF (opt-in via `set_spam_protection_config()`).
    SpamProtection spam_{SpamProtectionConfig{
        .enable_repeat_suppression = false,
        .max_messages_per_sec_per_shard = 0,
    }};
    /// Per-shard anti-spam mutable state; index-aligned with the shard slots.
    SpamShardState spam_state_[MaxThreads];

    /// @brief Build a "Dropped N record(s)" warning summary record (cold path).
    ///
    /// Shared by the owner-side summary that is pushed into its own ring and by
    /// the worker-side flush summary that is delivered straight to a sink. All
    /// four drop causes use the same text; the record renders the text verbatim
    /// from its blob (`fmt` is empty, `render` is `render_text`). Never touches a
    /// ring: ownership of the push belongs to the caller's domain.
    ///
    /// @param rl Rate-limited drops since the previous summary.
    /// @param bf Buffer-full drops since the previous summary.
    /// @param se Cumulative global slot-exhaustion drops.
    /// @param th Token-bucket throttled drops since the previous summary.
    /// @param stamp Timestamp to publish with the summary.
    /// @param rec Output record; overwritten only on success.
    /// @return `true` when the record was composed; `false` when formatting
    ///         failed (nothing synthesized, caller keeps its counters).
    /// @note Spec `logging/multi-producer`, requirement "Drop summaries are
    ///       synthesized by the worker"; automatic summaries also satisfy
    ///       `logging/file-logger`, requirement "Automatic dropped-record
    ///       summary".
    [[nodiscard]] static bool compose_summary_record(std::uint64_t rl, std::uint64_t bf,
                                                     std::uint64_t se, std::uint64_t th,
                                                     const chrono::Timestamp stamp,
                                                     Record& rec) noexcept {
        char buf[256];
        const int n = std::snprintf(
            buf, sizeof buf,
            "Dropped %llu record(s) in the last window "
            "(rate-limited: %llu, buffer-full: %llu, "
            "slot-exhausted: %llu, throttled: %llu).",
            static_cast<unsigned long long>(rl) + static_cast<unsigned long long>(bf) +
                static_cast<unsigned long long>(se) + static_cast<unsigned long long>(th),
            static_cast<unsigned long long>(rl), static_cast<unsigned long long>(bf),
            static_cast<unsigned long long>(se), static_cast<unsigned long long>(th));
        if (n <= 0) {
            return false;
        }
        rec = Record{};
        rec.stamp = stamp;
        rec.level = core::LogLevel::Warning;
        rec.file_name = "<nexigen-logging>"; // internal synthesis (spec: diagnostic line)
        rec.function_name = "throttle_summary";
        rec.line = 0;
        rec.fmt = ""; // text lives in the blob (rendered verbatim)
        rec.render = &render_text;
        const std::size_t take = static_cast<std::size_t>(n) < MessageCapacity
                                     ? static_cast<std::size_t>(n)
                                     : MessageCapacity;
        std::memcpy(rec.arg_payload_.data(), buf, take);
        rec.arg_length = static_cast<std::uint16_t>(take);
        rec.flags = static_cast<std::uint8_t>(
            n > static_cast<int>(MessageCapacity) ? flag_args_truncated : 0U);
        return true;
    }

    /// @brief Compose `[SUPPRESSED] Last message repeated N times`.
    ///
    /// Owner thread only, before the accepted replacement message is pushed.
    /// The text lives in the record blob; `fmt` is empty and `render` is
    /// `render_text`.
    ///
    /// @param count Number of suppressed occurrences in the finished run.
    /// @param stamp Timestamp to publish with the summary.
    /// @param rec Output record; overwritten only on success.
    /// @return `true` when the record was composed.
    /// @note Spec `logging/spam-protection`, requirement "Repeat suppression
    ///       collapses identical messages", scenario "Suppressed summary is
    ///       emitted on transition".
    [[nodiscard]] static bool compose_repeat_summary_record(std::uint32_t count,
                                                            const chrono::Timestamp stamp,
                                                            Record& rec) noexcept {
        char buf[128];
        const int n = std::snprintf(buf, sizeof buf, "[SUPPRESSED] Last message repeated %u times",
                                    static_cast<unsigned>(count));
        if (n <= 0) {
            return false;
        }
        rec = Record{};
        rec.stamp = stamp;
        rec.level = core::LogLevel::Warning;
        rec.file_name = "<nexigen-logging>";
        rec.function_name = "repeat_summary";
        rec.line = 0;
        rec.fmt = "";
        rec.render = &render_text;
        const std::size_t take = static_cast<std::size_t>(n) < MessageCapacity
                                     ? static_cast<std::size_t>(n)
                                     : MessageCapacity;
        std::memcpy(rec.arg_payload_.data(), buf, take);
        rec.arg_length = static_cast<std::uint16_t>(take);
        rec.flags = static_cast<std::uint8_t>(
            n > static_cast<int>(MessageCapacity) ? flag_args_truncated : 0U);
        return true;
    }

    /// @brief Claim every pending count from one dropper cell.
    ///
    /// An atomic exchange takes the current count and leaves the cell zero, so
    /// exactly one concurrent summary owns it. An increment committed after
    /// the exchange stays pending for the next summary; no increment is lost.
    ///
    /// @param cell Per-shard pending drop cell.
    /// @return Count claimed by this summary.
    static std::uint64_t claim_reported(std::atomic<std::uint64_t>& cell) noexcept {
        return cell.exchange(0U, std::memory_order_relaxed);
    }

    /// @brief Return a claimed count to its pending cell after a failed summary.
    ///
    /// @param cell Per-shard pending drop cell.
    /// @param count Count claimed whose summary was not committed.
    static void restore_reported(std::atomic<std::uint64_t>& cell, std::uint64_t count) noexcept {
        if (count != 0U) {
            cell.fetch_add(count, std::memory_order_relaxed);
        }
    }

    /// @brief Return the pending counts a failed summary carried for one shard.
    ///
    /// Cumulative totals and the global slot-exhaustion total stay untouched.
    ///
    /// @param slot Shard slot whose summary failed.
    /// @param rl Claimed rate-limited count.
    /// @param bf Claimed buffer-full count.
    /// @param th Claimed throttled count.
    /// @note Spec `logging/multi-producer`, requirement "Reported drop cells
    ///       reset after synthesis".
    void restore_summary_cells(std::size_t slot, std::uint64_t rl, std::uint64_t bf,
                               std::uint64_t th) noexcept {
        nexigen::runtime::ShardPoolState& st = pool_.state(slot);
        restore_reported(st.rate_limited, rl);
        restore_reported(st.buffer_full, bf);
        restore_reported(spam_state_[slot].throttled_count, th);
    }

    /// @brief Push a drop summary into the owner's own ring when drops pend.
    ///
    /// Owner thread only (its own slot). Claims the shard's pending counts with
    /// atomic exchanges (so a concurrent worker flush cannot report the same
    /// drops), composes the summary record and `try_push`-es it into the
    /// OWNER'S OWN ring. A failed compose or push restores every claim, so the
    /// next summary reports the counts exactly once.
    ///
    /// @param slot Caller's own shard slot.
    /// @param stamp Timestamp to publish with the summary.
    /// @warning Never call on a shard this thread does not own: an SPSC ring slot
    ///          may be pushed only by its owner.
    /// @note Spec `logging/multi-producer`, requirement "Reported drop cells
    ///       reset after synthesis" (the failed-push retry scenario) and "Drop
    ///       summaries are synthesized by the worker" for the flush path.
    void emit_summary_if_needed(std::size_t slot, const chrono::Timestamp stamp) noexcept {
        nexigen::runtime::ShardPoolState& st = pool_.state(slot);
        const std::uint64_t rl = claim_reported(st.rate_limited);
        const std::uint64_t bf = claim_reported(st.buffer_full);
        const std::uint64_t th = claim_reported(spam_state_[slot].throttled_count);
        const std::uint64_t se = pool_.take_slot_exhausted_pending();
        if ((rl | bf | se | th) == 0ULL) {
            return;
        }
        Record rec{};
        if (!compose_summary_record(rl, bf, se, th, stamp, rec)) {
            restore_summary_cells(slot, rl, bf, th);
            pool_.restore_slot_exhausted(se);
            return;
        }
        rec.thread_id = cached_thread_id();
        if (!pool_.ring(slot).try_push(rec)) {
            // On failure: per-shard pending cells and the global claim are
            // restored so the next attempt reports them exactly once.
            restore_summary_cells(slot, rl, bf, th);
            pool_.restore_slot_exhausted(se);
        }
    }

    /// @brief Commit one drop on the shard's own counter (owner only).
    ///
    /// One relaxed atomic increment on the shard's own cache line. `fetch_add`
    /// rather than `store(load + 1)`: the consumer may reset a reported cell
    /// (flush-time drop summary), so every increment must survive as an atomic
    /// RMW.
    ///
    /// @param pending Per-shard pending drop cell owned by the calling thread.
    /// @param total Per-shard cumulative drop cell owned by the calling thread.
    /// @note Spec `logging/multi-producer`, requirement "Sharded drop accounting
    ///       without contention".
    static void bump(std::atomic<std::uint64_t>& pending,
                     std::atomic<std::uint64_t>& total) noexcept {
        pending.fetch_add(1U, std::memory_order_relaxed);
        total.fetch_add(1U, std::memory_order_relaxed);
    }

public:
    /// @brief Worker's own fresh monotonic stamp for synthesized summaries.
    ///
    /// The worker NEVER calls a per-slot `StampSource::sample()`: every
    /// `stamps_[i]` is producer-owned single-writer state (see stamp_source.hpp
    /// lines "written exclusively by the producer thread"), and a foreign
    /// `sample()` races the owner's `last_ns_` clamp — TSan reports exactly that
    /// on the multithreaded flush race test. The flush answer is a cold path:
    /// one `clock_gettime(CLOCK_MONOTONIC_RAW)` read (the same clock domain as
    /// the producer stamps, so the summary stays in the same timeline). A clock
    /// failure degrades to a zero stamp.
    ///
    /// @return Fresh monotonic timestamp, or a zero stamp on clock failure.
    /// @note Spec `logging/log-record`, requirement "Monotonic nanosecond
    ///       stamping"; used by "Drop summaries are synthesized by the worker".
    [[nodiscard]] static chrono::Timestamp worker_stamp() noexcept {
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        return now ? *now : chrono::Timestamp{};
    }

    /// @brief Consumer-only flush-time drop summary.
    ///
    /// Scans all shards with relaxed loads; on the first shard (or the global
    /// slot-exhaustion counter) with pending drops, builds the same summary
    /// record the owner would push — stamped worker-side via `worker_stamp()` —
    /// and resets exactly the cells it reported (rate-limited, buffer-full,
    /// throttled; the global slot-exhaustion counter stays cumulative). NEVER
    /// pushes into any ring: a shard ring is `try_push`-ed only by its owner
    /// (SPSC invariant), so the caller delivers `out` directly to its sink. One
    /// summary per flush answer is enough; a later flush reports fresh drops
    /// only.
    ///
    /// @param out Output record; filled only when a summary was synthesized.
    /// @return `true` when `out` holds a summary; `false` when nothing was
    ///         pending or composing the text failed.
    /// @note Spec `logging/multi-producer`, requirement "Drop summaries are
    ///       synthesized by the worker"; reset semantics are "Reported drop
    ///       cells reset after synthesis".
    [[nodiscard]] bool synthesize_flush_summary(Record& out) noexcept {
        const std::uint64_t global_se = pool_.take_slot_exhausted_pending();
        for (std::size_t i = 0; i < MaxThreads; ++i) {
            nexigen::runtime::ShardPoolState& st = pool_.state(i);
            const std::uint64_t rl = claim_reported(st.rate_limited);
            const std::uint64_t bf = claim_reported(st.buffer_full);
            const std::uint64_t th = claim_reported(spam_state_[i].throttled_count);
            if ((rl | bf | th | global_se) != 0ULL) {
                Record rec{};
                if (!compose_summary_record(rl, bf, global_se, th, worker_stamp(), rec)) {
                    restore_summary_cells(i, rl, bf, th);
                    pool_.restore_slot_exhausted(global_se);
                    return false;
                }
                rec.thread_id = cached_thread_id();
                out = rec;
                return true; // one summary per flush is enough
            }
        }
        pool_.restore_slot_exhausted(global_se);
        return false;
    }
    /// @brief Record type consumed by the `detail::AsyncWorker`/Sink APIs.
    using record_type = Record; ///< consumed by detail::AsyncWorker/Sink APIs

    /// @brief Default-construct all inline shard and calibration storage.
    Producer() noexcept = default;
    /// @brief Copying is deleted: shard state is thread-owned and non-copyable.
    Producer(const Producer&) = delete;
    /// @brief Copy assignment is deleted: shard state is thread-owned.
    Producer& operator=(const Producer&) = delete;
    /// @brief Moving is deleted: thread-local slot caches key on this address.
    Producer(Producer&&) = delete;
    /// @brief Move assignment is deleted: thread-local slot caches key on this address.
    Producer& operator=(Producer&&) = delete;

    /// @brief Records per shard ring.
    ///
    /// @return `ShardCapacity`.
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return ShardCapacity; }
    /// @brief Number of registrable producer shard slots.
    ///
    /// @return `MaxThreads`.
    [[nodiscard]] static constexpr std::size_t max_threads() noexcept { return MaxThreads; }
    /// @brief Inline argument-blob bytes per record.
    ///
    /// @return `MessageCapacity`.
    [[nodiscard]] static constexpr std::size_t message_capacity() noexcept {
        return MessageCapacity;
    }

    /// @brief Cold-path diagnostic accessor for one shard ring.
    ///
    /// The live engine's overflow policy is fixed (`DropNewest`, counted
    /// per-cause in `ShardPoolState`); a per-shard overwrite-oldest mode does not
    /// exist (the unwired duplicate `logging::detail::SpscShardRing` was
    /// deleted). Out-of-range indices fall back to slot 0 so tests cannot read
    /// out of bounds.
    ///
    /// @param index Shard slot index.
    /// @return Mutable ring for `index`.
    /// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
    ///       shard array".
    [[nodiscard]] nexigen::runtime::SpscRingBuffer<Record, ShardCapacity>&
    shard(std::size_t index) noexcept {
        return pool_.shard(index);
    }
    /// @brief Const cold-path accessor for one shard ring.
    ///
    /// @param index Shard slot index; values at or above `MaxThreads` map to 0.
    /// @return Const ring for `index`.
    [[nodiscard]] const nexigen::runtime::SpscRingBuffer<Record, ShardCapacity>&
    shard(std::size_t index) const noexcept {
        return pool_.ring(index < MaxThreads ? index : 0U);
    }

    /// @brief Cold path (logger initialize): calibrate the per-slot stamps.
    ///
    /// Any clock failure aborts initialization exactly like the old
    /// single-source contract; uncalibrated slots would still work through the
    /// `clock_gettime` fallback, just slower.
    ///
    /// @return OK when every slot's stamp source calibrated; the first
    ///         calibration error otherwise.
    /// @note Spec `logging/log-record`, requirement "Monotonic nanosecond
    ///       stamping" (calibrated cycle-counter fast path).
    [[nodiscard]] core::Status initialize() noexcept {
        for (auto& stamp : stamps_) {
            const core::Status calibrated = stamp.calibrate();
            if (!calibrated) {
                return calibrated;
            }
        }
        return {};
    }

    /// @brief Cold path (before the worker starts): install the throttle policy.
    ///
    /// Copies the public `ThrottleConfig` as-is and enables the budget only when
    /// both the maximum and the window are non-zero. Mirrors
    /// `nexigen::logging::ThrottleConfig` (throttle_config.hpp), which owns the
    /// public spelling of these parameters.
    ///
    /// @param cfg Windowed record budget; zero fields disable the throttle.
    /// @note Spec `logging/file-logger`, requirement "Hot-path rate limiting".
    void configure_throttle(const ThrottleConfig& cfg) noexcept {
        policy_.enabled =
            cfg.enabled && cfg.max_records_per_window != 0ULL && cfg.window_ns != 0ULL;
        policy_.max_records_per_window = cfg.max_records_per_window;
        policy_.window_ns = cfg.window_ns;
    }

    /// @brief Field-atomic runtime reconfiguration of anti-spam quotas.
    ///
    /// Relaxed stores only, so the hot path stays lock-free and producers never
    /// block (see SpamProtection above; design D5 of change
    /// fix-p1-races-process-correctness).
    ///
    /// @param cfg New quotas published field by field.
    /// @note Spec `logging/spam-protection`, requirement "Dynamic quota updates
    ///       are race-free".
    void set_spam_protection_config(const SpamProtectionConfig& cfg) noexcept {
        spam_.set_config(cfg);
    }

    /// @brief Publish a new level threshold through the shared relaxed cell.
    ///
    /// @param new_level New minimum level for accepted records.
    /// @note Spec `logging/logger-options`, requirement "Runtime reconfiguration
    ///       is wait-free".
    void set_level(core::LogLevel new_level) noexcept { level_.set_level(new_level); }
    /// @brief Read the published level threshold.
    ///
    /// @return Current minimum accepted level.
    [[nodiscard]] core::LogLevel level() const noexcept { return level_.level(); }

    /// @brief The hot path: filter, pack and enqueue one record.
    ///
    /// Order is fixed by the latency budget: one relaxed level load, thread-local
    /// shard resolution, cached thread id, shard-owned stamp, optional windowed
    /// throttle, fixed-offset argument packing plus the type-erased render
    /// callback, anti-spam checks, then a wait-free `try_push` on the caller's
    /// ring. Nothing formats on this thread.
    ///
    /// Returns void: every outcome (accepted, filtered, dropped) completes in
    /// bounded steps. Drops are counted per-cause in the shard's own state and
    /// surfaced through `dropped()`.
    ///
    /// @tparam Args Argument types; all must satisfy `Packable`. The pack size is
    ///         `static_assert`-checked against `MessageCapacity` at compile time.
    /// @param level Severity of the record.
    /// @param fmt Type-checked format string (`std::format_string`), carrying the
    ///        source location; only its program-static pointer is stored.
    /// @param args Values serialized into the record's inline blob. String views
    ///        are copied (safely truncated) at emit time, never referenced.
    /// @note Spec `logging/log-record`, requirements "Wait-free producer enqueue",
    ///       "Hot-path latency budget", "Zero runtime allocation in record
    ///       handling", and "Deferred type-erased argument formatting";
    ///       `logging/multi-producer`, requirements "Thread-local slot
    ///       registration" and "Slot exhaustion drops instead of blocking".
    template <class... Args>
        requires(Packable<std::remove_cvref_t<Args>> && ...)
    void emit(core::LogLevel level, detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        const core::LogLevel active = level_.level();
        if (active == core::LogLevel::Off || level < active) {
            return; // short-circuit: nothing else on this path (spec log-level)
        }

        bool fresh = false;
        const std::int32_t slot = pool_.claim_slot(&fresh);
        if (slot < 0) {
            bump_meter(&Counters::slot_exhausted);
            return; // slot-exhausted drop already counted (never blocks)
        }

        const std::size_t slot_index = static_cast<std::size_t>(slot);
        nexigen::runtime::ShardPoolState& st = pool_.state(slot_index);
        reset_adopted_state(slot_index, fresh);

        const std::uint32_t tid = cached_thread_id();
        const chrono::Timestamp stamp = stamps_[slot_index].sample();
        if (!account_window_budget(st, stamp, slot_index)) {
            return; // rate-limited drop already counted
        }

        // Fixed-offset argument pack (design D5): compile-time layout, one
        // bounded memcpy per slot, no formatting, no allocation.
        [[maybe_unused]] constexpr auto offsets =
            arg_offsets<MessageCapacity, std::remove_cvref_t<Args>...>(); // empty pack has none
        constexpr std::size_t total = arg_total<MessageCapacity, std::remove_cvref_t<Args>...>();
        [[maybe_unused]] constexpr std::size_t string_payload =
            arg_string_payload<MessageCapacity, Args...>();
        static_assert(total <= MessageCapacity,
                      "format pack does not fit the inline blob: raise MessageCapacity");

        Record rec{};
        rec.level = level;
        rec.stamp = stamp;
        rec.thread_id = tid;
        rec.file_name = fmt.loc.file_name();
        rec.function_name = fmt.loc.function_name();
        rec.line = fmt.loc.line();
        rec.fmt = fmt.fmt.get().data(); // literal-backed NTBS (char[N] only)
        rec.render = &render_impl<MessageCapacity, std::remove_cvref_t<Args>...>;
        std::size_t index = 0;
        std::uint8_t flags = 0;
        ((pack_one<MessageCapacity>(rec.arg_payload_.data(), offsets[index++], args, flags,
                                    string_payload)),
         ...);
        rec.arg_length = static_cast<std::uint16_t>(total);
        rec.flags = flags;

        if (!apply_suppression(rec, level, stamp, tid, slot_index)) {
            return; // suppressed (rate or repeat) drop already counted
        }

        const core::Status pushed = pool_.ring(slot_index).try_push(rec);
        if (!pushed) {
            bump(st.buffer_full, st.buffer_full_total);
            bump_meter(&Counters::buffer_full);
        } else {
            bump_meter(&Counters::accepted);
        }
    }

    /// @brief Consumer end: dequeue one record from the round-robin drain.
    ///
    /// Delegates to the pool's round-robin drain, which takes at most a bounded
    /// slice per shard per sweep so no shard can be starved.
    ///
    /// @param out Output record; filled only when a record was popped.
    /// @return OK when a record was popped; `ErrorCode::BufferEmpty` when every
    ///         registered shard is momentarily empty. Never returns a
    ///         partially filled record.
    /// @note Spec `logging/multi-producer`, requirement "Consumer drains every
    ///       active shard".
    [[nodiscard]] core::Status pop(Record& out) noexcept { return pool_.pop(out); }

    /// @brief Third-thread cumulative snapshot of per-cause drop totals.
    ///
    /// Relaxed aggregate over all shards plus the shared exhaustion counter. This
    /// is an observation, never synchronization: values may mix epochs, but each
    /// counter is a valid whole value. Summary resets never decrease these
    /// totals.
    ///
    /// @return Aggregated rate-limited, buffer-full, slot-exhausted and
    ///         throttled cumulative counts.
    /// @note Spec `logging/multi-producer`, requirement "Sharded drop accounting
    ///       without contention"; project mandate 9 for the `DroppedStats`
    ///       diagnostic surface.
    [[nodiscard]] DroppedStats dropped() const noexcept {
        DroppedStats agg{};
        agg.rate_limited = pool_.rate_limited_cumulative_total();
        agg.buffer_full = pool_.buffer_full_cumulative_total();
        agg.slot_exhausted = pool_.slot_exhausted();
        for (const SpamShardState& state : spam_state_) {
            agg.throttled += state.throttled_total.load(std::memory_order_relaxed);
        }
        return agg;
    }
    /// @brief Cold-path snapshot of drops not yet carried by a summary.
    ///
    /// Uses the primary per-shard cells that summaries reset, unlike the
    /// monotonic `dropped()` totals. Test and diagnostic surface only.
    ///
    /// @return Pending rate-limited, buffer-full, slot-exhausted and throttled
    ///         counts at the moment of the call.
    [[nodiscard]] DroppedStats pending_dropped() const noexcept {
        DroppedStats agg{};
        agg.rate_limited = pool_.rate_limited_total();
        agg.buffer_full = pool_.buffer_full_total();
        agg.slot_exhausted = pool_.slot_exhausted_pending();
        for (const SpamShardState& state : spam_state_) {
            agg.throttled += state.throttled_count.load(std::memory_order_relaxed);
        }
        return agg;
    }
    /// @brief Relaxed snapshot of all pending records across shards.
    ///
    /// @return Sum of the shard ring sizes at observation time.
    /// @note Spec `logging/multi-producer`, requirement "Sharded drop accounting
    ///       without contention" (snapshot semantics).
    [[nodiscard]] std::size_t ring_size() const noexcept { return pool_.ring_size(); }
    /// @brief Relaxed snapshot: is every shard ring empty right now?
    ///
    /// @return `true` when no shard holds a pending record.
    [[nodiscard]] bool ring_empty() const noexcept { return pool_.ring_empty(); }

    /// @brief Capture the flush barrier target (cold control plane).
    ///
    /// Forwards to the shard pool: one relaxed producer position per shard.
    /// Used by `detail::AsyncWorker` when it accepts a flush barrier.
    ///
    /// @return Snapshot of every shard's accepted sequence.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    [[nodiscard]] FlushTargets capture_flush_targets() const noexcept {
        return pool_.capture_flush_targets();
    }

    /// @brief Whether every shard consumed at least a captured target (cold).
    ///
    /// @param targets Snapshot previously returned by `capture_flush_targets()`.
    /// @return `true` when every shard's consumer head reached its target.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    [[nodiscard]] bool drained_to(const FlushTargets& targets) const noexcept {
        return pool_.drained_to(targets);
    }

private:
    /// @brief Reset owner state when a slot is adopted by a new thread.
    ///
    /// Pending drop cells and cumulative totals survive adoption so unreported
    /// drops reach the next summary; only the throttle window, token window and
    /// repeat-suppression state start clean. Stamps_ stay untouched because the
    /// TSC anchor is process-global and last_ns_ is forward-only.
    ///
    /// @param slot Adopted shard slot.
    /// @param fresh Whether this call is the first after a claim.
    void reset_adopted_state(std::size_t slot, bool fresh) noexcept {
        if (!fresh) {
            return;
        }
        nexigen::runtime::ShardPoolState& st = pool_.state(slot);
        st.window_start_ns = 0U;
        st.tokens_used = 0U;
        SpamShardState& adopted = spam_state_[slot];
        adopted.last_hash = 0U;
        adopted.repeat_count = 0U;
        adopted.repeat_window_start = 0U;
        adopted.tokens_used = 0U;
        adopted.window_start_ns = 0U;
        // Drop cells (pending throttled_count and all totals) intentionally
        // survive adoption: an unreported drop must reach the next summary.
    }

    /// @brief Advance one published meter counter, if a meter is bound.
    ///
    /// One acquire load of the immutable table; a `NullMeter` instantiation
    /// compiles the load and the increment away entirely.
    ///
    /// @param slot Pointer-to-member selecting the counter to advance.
    void bump_meter(MeterCounter* Counters::* slot) noexcept {
        if constexpr (!std::is_same_v<M, core::NullMeter>) {
            const Counters* published = counters_.load(std::memory_order_acquire);
            if (published != nullptr) {
                (published->*slot)->add(1U);
            }
        } else {
            static_cast<void>(slot);
        }
    }

    /// @brief Account the windowed throttle budget (phase helper, design D1).
    ///
    /// Advances the window, resets tokens and synthesizes the drop summary on a
    /// boundary, then rejects the record (both rate-limited counters bumped)
    /// when the window is exhausted. Returns `true` to continue emission.
    ///
    /// @param st Shard-owned accounting state.
    /// @param stamp This record's shard stamp.
    /// @param slot_index This producer's slot.
    /// @return `false` when the record must be dropped as rate-limited.
    bool account_window_budget(nexigen::runtime::ShardPoolState& st, const chrono::Timestamp& stamp,
                               std::size_t slot_index) noexcept {
        if (!policy_.enabled) {
            return true;
        }
        // Windowed budget (design D9): shard-owned plain state, one unsigned
        // compare per steady call; transitions (rare) catch up with one integer
        // division and may synthesize the drop summary.
        const std::uint64_t ns = stamp.nanoseconds();
        if (st.window_start_ns != 0ULL && ns - st.window_start_ns >= policy_.window_ns) {
            const std::uint64_t skipped = (ns - st.window_start_ns) / policy_.window_ns;
            st.window_start_ns += skipped * policy_.window_ns;
            st.tokens_used = 0;
            emit_summary_if_needed(slot_index, stamp);
        } else if (st.window_start_ns == 0ULL) {
            st.window_start_ns = ns; // first call opens window 0
        }
        if (st.tokens_used >= policy_.max_records_per_window) {
            bump(st.rate_limited, st.rate_limited_total);
            bump_meter(&Counters::rate_limited);
            return false;
        }
        ++st.tokens_used;
        return true;
    }

    /// @brief Apply anti-spam rate limiting and repeat suppression (design D1).
    ///
    /// Returns `false` (after bumping the matching suppressed counter) when the
    /// record must be dropped. Synthesizes the repeat summary when a burst ends.
    ///
    /// @param rec The fully packed record (filename/line/fmt/args already set).
    /// @param level Severity of the record.
    /// @param stamp This record's shard stamp.
    /// @param tid Cached producer thread id, reused for the repeat summary.
    /// @param slot_index This producer's slot.
    /// @return `false` when the record must be dropped as suppressed.
    bool apply_suppression(Record& rec, core::LogLevel level, const chrono::Timestamp& stamp,
                           std::uint32_t tid, std::size_t slot_index) noexcept {
        // Anti-spam Level 2: token-bucket rate limiter (wait-free).
        SpamShardState& spam_st = spam_state_[slot_index];
        if (!spam_.check_rate_limit(spam_st, level, stamp.nanoseconds())) {
            bump_meter(&Counters::suppressed_rate);
            return false; // throttled
        }

        // Anti-spam Level 1: repeat suppression (hash includes packed args).
        // The FNV hash costs ~70 ns (serial dependent-multiply chain), so it is
        // computed ONLY when suppression is armed. The default is off, and a
        // disabled suppression never reads the hash (check_repeat short-circuits
        // on the same flag), so the hot path must not pay for it.
        if (spam_.repeat_suppression_enabled()) {
            const std::uint64_t msg_hash = message_hash(rec.file_name, rec.line, rec.fmt,
                                                        rec.arg_payload_.data(), rec.arg_length);
            const std::uint32_t previous_repeat = spam_st.repeat_count;
            if (!spam_.check_repeat(spam_st, msg_hash, stamp.nanoseconds())) {
                bump_meter(&Counters::suppressed_repeat);
                return false; // suppressed duplicate
            }
            if (previous_repeat > 1U) {
                Record summary{};
                if (compose_repeat_summary_record(previous_repeat, stamp, summary)) {
                    summary.thread_id = tid;
                    static_cast<void>(pool_.ring(slot_index).try_push(summary));
                }
            }
        }
        return true;
    }

    /// @brief Immutable table constructed by `bind_meter` before publication.
    Counters counters_storage_{};
    /// @brief Published table; null until `bind_meter` succeeds.
    alignas(64) std::atomic<const Counters*> counters_{nullptr};
};

} // namespace nexigen::logging::detail
