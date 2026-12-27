// nexigen::tracing — trace/span identifiers and the propagable context
// (design D6; spec tracing/span-context).
//
// TraceId and SpanId are strong trivially copyable wrappers over uint64_t:
// the all-zero value is the "unset" sentinel (default), explicit values are
// preserved, and ordering/equality compare the underlying counts. Both render
// as zero-padded 16-character lowercase hex (std::to_chars, base 16) in
// to_string/JSON — the W3C-compatible textual shape.
//
// SpanContext is the cross-thread propagation unit: {trace_id, span_id,
// sampled} — trivially copyable, ≤ 24 bytes, small enough to be pushed
// through bounded queues between threads to link parent-child spans across
// thread boundaries (within one process; no wire formats — design non-goal).
//
// The serialization trio (mandates 9–11) is declared here; the allocating
// cold bodies live in src/tracing/record_format.cpp (design D2) so the hot
// headers never pull std::string/nlohmann machinery.
#pragma once

#include <atomic>
#include <compare>
#include <cstdint>
#include <format>
#include <string>
#include <type_traits>

#include <sys/syscall.h>
#include <unistd.h>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/tracing/sampling_decision.hpp>
#include <nexigen/tracing/span_kind.hpp>
#include <nexigen/tracing/span_status.hpp>

namespace nexigen::tracing::detail {

/// @brief Per-thread cached Linux thread id.
///
/// The `SYS_gettid` syscall runs once per thread on first use; steady-state
/// calls only read the `thread_local`. Same contract as the logging and
/// metrics helpers (module-independence rule). TIDs are positive, so `0`
/// doubles as "unresolved" and no separate flag byte is needed.
///
/// @return The calling thread's kernel thread id, never `0` in practice.
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation". Cold path: one syscall per thread, then a `thread_local`
///       load.
[[nodiscard]] inline std::uint32_t cached_thread_id() noexcept {
    thread_local std::uint32_t tid = 0U;
    if (tid == 0U) {
        tid = static_cast<std::uint32_t>(::syscall(SYS_gettid));
    }
    return tid;
}

/// @brief splitmix64 finalizer.
///
/// Decorrelates the seed inputs (thread id, process counter, golden-ratio
/// constant) into a well-distributed xorshift state. A bijection on 64-bit
/// values, so disjoint inputs stay disjoint.
///
/// @param x Seed input to mix.
/// @return The mixed 64-bit value.
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation"; design D6.
[[nodiscard]] constexpr std::uint64_t splitmix64(std::uint64_t x) noexcept {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

/// @brief Process-wide seeding counter.
///
/// Distinct threads seeding concurrently get distinct mixes. Relaxed only: it
/// exists to diversify seeds and never to synchronize; the single
/// `fetch_add` per thread seeding is a cold path.
///
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation"; design D6.
inline std::atomic<std::uint64_t> seed_counter{0};

/// @brief Build a distinct seed input for one thread's first use.
///
/// Combines `cached_thread_id()` and the seeding counter injectively before
/// mixing: the tid occupies the high 32 bits (a positive `uint32`) and the
/// counter the low 32 (a process would need `2^32` thread creations to wrap).
/// A plain XOR of tid and counter would collide whenever `tid1 ^ tid2 ==
/// c1 ^ c2`, which happens constantly with consecutive tids; the packed
/// pairing guarantees disjoint inputs. splitmix64 then keeps mixed seeds
/// disjoint, so distinctness across threads follows from disjoint seeds.
///
/// @return Mixed, per-use-distinct 64-bit seed input.
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation"; design D6. Contains the only relaxed atomic on the
///       seeding path.
[[nodiscard]] inline std::uint64_t seed_input() noexcept {
    const std::uint64_t tid = static_cast<std::uint64_t>(cached_thread_id()) << 32U;
    const std::uint64_t count = seed_counter.fetch_add(1U, std::memory_order_relaxed);
    return (tid | (count & 0xFFFF'FFFFULL)) ^ 0x9E3779B97F4A7C15ULL;
}

/// @brief Non-zero wait-free identifier source.
///
/// Holds one `thread_local` xorshift64* state, seeded once per thread on first
/// use. Generation is a single xorshift64* round: register work only, with no
/// lock, allocation, or cross-thread atomic. Distinctness within a thread
/// follows from the xorshift period (`2^64 - 1`); the all-zero value stays
/// reserved as the "unset" sentinel and is unreachable because the forced-odd
/// state and the invertible transform never produce it.
///
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation"; design D6.
class IdGenerator {
public:
    /// @brief Seed this thread's generator.
    ///
    /// Runs on first use only (cold): packs the injective `(tid, counter)`
    /// pair through splitmix64 and forces the state odd, which also makes it
    /// non-zero.
    IdGenerator() noexcept {
        // Seed once per thread on first use (cold): the injective (tid,
        // counter) pairing through splitmix64, forced odd (nonzero).
        state_ = splitmix64(seed_input()) | 1ULL;
    }

    /// @brief Produce the next identifier.
    ///
    /// One round of xorshift64*: no lock, no allocation, no cross-thread
    /// atomic, bounded steps.
    ///
    /// @return A non-zero 64-bit value; the all-zero "unset" sentinel is never
    ///         produced.
    /// @note Spec `tracing/span-context`, requirement "Trace and span
    ///       identifier generation"; design D6.
    [[nodiscard]] std::uint64_t next() noexcept {
        std::uint64_t x = state_;
        x ^= x >> 12U;
        x ^= x << 25U;
        x ^= x >> 27U;
        state_ = x;
        return x * 0x2545F4914F6CDD1DULL;
    }

private:
    std::uint64_t state_{1}; ///< xorshift64* state; forced odd and non-zero.
};

/// @brief The calling thread's own generator.
///
/// Created on first use and alive for the thread; the seed is never shared
/// with another thread.
///
/// @return A fresh non-zero identifier from the calling thread's generator.
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation"; design D6.
[[nodiscard]] inline std::uint64_t next_id() noexcept {
    thread_local IdGenerator generator{};
    return generator.next();
}

} // namespace nexigen::tracing::detail

namespace nexigen::tracing {

/// @brief Strong trace identifier: the process-wide causal group of a span tree.
///
/// A trivially copyable wrapper over one 64-bit count (`sizeof == 8`). The
/// all-zero value is the "unset" sentinel, explicit values are preserved, and
/// ordering/equality compare the underlying counts. Generation runs on the
/// calling thread through the thread-local `detail::next_id()` source, so
/// creating an id never allocates, never locks, never blocks and never yields
/// zero; ids from different threads are distinct with overwhelming probability.
///
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation".
class TraceId {
public:
    /// @brief Construct the unset (all-zero) sentinel.
    constexpr TraceId() noexcept = default;

    /// @brief Wrap an explicit 64-bit value.
    ///
    /// Unit-bearing: `value` is the raw count, never parsed text.
    ///
    /// @param value Count to store; `0` selects the unset sentinel.
    explicit constexpr TraceId(std::uint64_t value) noexcept : value_{value} {}

    /// @brief Generate the next identifier on the calling thread.
    ///
    /// @return A non-zero id from the thread-local generator.
    /// @note Spec `tracing/span-context`, requirement "Trace and span identifier
    ///       generation": wait-free and allocation-free, never zero.
    [[nodiscard]] static TraceId generate() noexcept { return TraceId{detail::next_id()}; }

    /// @brief The raw 64-bit count.
    /// @return Stored count; `0` means unset.
    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return value_; }

    /// @brief Whether the id is the zero "unset" sentinel.
    /// @return `true` when no id has been assigned.
    [[nodiscard]] constexpr bool is_unset() const noexcept { return value_ == 0ULL; }

    /// @brief Total ordering and equality over the underlying count.
    /// @return Strong comparison result of the two counts.
    [[nodiscard]] constexpr auto operator<=>(const TraceId&) const = default;

    /// @brief Cold-path diagnostic render: zero-padded 16-character lowercase hex.
    ///
    /// @return W3C-shaped textual id, e.g. `"00000000001a2b3c"`.
    /// @note Spec `tracing/record-format`, requirement "Identifier hex format is
    ///       fixed and round-trips".
    /// @note Mandate 9: allocates a `std::string` and is diagnostics/config/test
    ///       only — never a hot-path call. Body in `src/tracing/record_format.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief The raw count backing the id; `0` is unset.
    std::uint64_t value_{};
};

/// @brief Strong span identifier: one node inside the trace's span tree.
///
/// The same 8-byte trivially copyable value shape as `TraceId`: the all-zero
/// value is the unset sentinel (zero is also the "no parent" marker in
/// `SpanRecord::parent_span_id`), and generation is thread-local, wait-free and
/// allocation-free.
///
/// @note Spec `tracing/span-context`, requirement "Trace and span identifier
///       generation".
class SpanId {
public:
    /// @brief Construct the unset (all-zero) sentinel.
    constexpr SpanId() noexcept = default;

    /// @brief Wrap an explicit 64-bit value.
    ///
    /// Unit-bearing: `value` is the raw count, never parsed text.
    ///
    /// @param value Count to store; `0` selects the unset sentinel.
    explicit constexpr SpanId(std::uint64_t value) noexcept : value_{value} {}

    /// @brief Generate the next identifier on the calling thread.
    ///
    /// @return A non-zero id from the thread-local generator.
    /// @note Spec `tracing/span-context`, requirement "Trace and span identifier
    ///       generation": wait-free and allocation-free, never zero.
    [[nodiscard]] static SpanId generate() noexcept { return SpanId{detail::next_id()}; }

    /// @brief The raw 64-bit count.
    /// @return Stored count; `0` means unset.
    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return value_; }

    /// @brief Whether the id is the zero "unset" sentinel (root parent marker).
    /// @return `true` when no id has been assigned.
    [[nodiscard]] constexpr bool is_unset() const noexcept { return value_ == 0ULL; }

    /// @brief Total ordering and equality over the underlying count.
    /// @return Strong comparison result of the two counts.
    [[nodiscard]] constexpr auto operator<=>(const SpanId&) const = default;

    /// @brief Cold-path diagnostic render: zero-padded 16-character lowercase hex.
    ///
    /// @return W3C-shaped textual id, e.g. `"00000000001a2b3c"`.
    /// @note Spec `tracing/record-format`, requirement "Identifier hex format is
    ///       fixed and round-trips".
    /// @note Mandate 9: allocates a `std::string`; diagnostics only. Body in
    ///       `src/tracing/record_format.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief The raw count backing the id; `0` is unset.
    std::uint64_t value_{};
};

static_assert(sizeof(TraceId) == 8 && std::is_trivially_copyable_v<TraceId>);
static_assert(sizeof(SpanId) == 8 && std::is_trivially_copyable_v<SpanId>);

/// @brief The propagable unit: enough state to link a child span to a live parent
///        across a thread or queue boundary.
///
/// Trivially copyable and ≤ 24 bytes, so a context fits bounded inter-thread
/// queues without allocation. `ScopedSpan::context()` mints one; the optional
/// first parameter of `Tracer::start_span` consumes one to override the
/// thread-local active span.
///
/// @note Spec `tracing/span-context`, requirement "Propagable span context".
struct SpanContext {
    TraceId trace_id{};                               ///< Causal group of the parent span.
    SpanId span_id{};                                 ///< The parent span itself (zero = unset).
    SamplingDecision sampled{SamplingDecision::Drop}; ///< Decision made at the parent's start.

    /// @brief Total ordering over the three fields, equality included.
    ///
    /// Field order is `trace_id`, then `span_id`, then `sampled`; a copied
    /// context compares equal to its original, which is the propagation
    /// contract.
    ///
    /// @return Strong comparison result of the three fields.
    [[nodiscard]] constexpr auto operator<=>(const SpanContext&) const = default;

    /// @brief Cold-path diagnostic render: both ids in hex plus the sampling decision.
    ///
    /// @return Human-readable context text for logs, config dumps and tests.
    /// @note Mandate 9: allocates; never called from the span hot path. Body in
    ///       `src/tracing/record_format.cpp`.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(SpanContext) <= 24, "context must stay queue-friendly");
static_assert(std::is_trivially_copyable_v<SpanContext>);

/// @brief Free helper (mandate 9): mirrors `TraceId::to_string`.
///
/// @param id Identifier to render.
/// @return The same 16-character lowercase hex text as the member.
[[nodiscard]] std::string to_string(const TraceId& id);

/// @brief Free helper (mandate 9): mirrors `SpanId::to_string`.
///
/// @param id Identifier to render.
/// @return The same 16-character lowercase hex text as the member.
[[nodiscard]] std::string to_string(const SpanId& id);

/// @brief Free helper (mandate 9): mirrors `SpanContext::to_string`.
///
/// @param context Context to render.
/// @return The same diagnostic text as the member.
[[nodiscard]] std::string to_string(const SpanContext& context);

/// @brief JSON writer: the id as a zero-padded 16-character lowercase hex string.
///
/// @param j Destination document or field to overwrite.
/// @param id Identifier to serialize.
/// @note Spec `tracing/record-format`, requirement "Identifier hex format is
///       fixed and round-trips". Cold path only.
void to_json(nlohmann::json& j, const TraceId& id);

/// @brief Non-throwing JSON reader: accepts 1..16 hex digits of any case.
///
/// @param j JSON value to read.
/// @param out Destination; malformed or non-string input leaves it unchanged.
/// @note Spec `tracing/record-format`, requirement "Identifier hex format is
///       fixed and round-trips".
void from_json(const nlohmann::json& j, TraceId& out) noexcept;

/// @brief JSON writer: the id as a zero-padded 16-character lowercase hex string.
///
/// @param j Destination document or field to overwrite.
/// @param id Identifier to serialize.
/// @note Spec `tracing/record-format`, requirement "Identifier hex format is
///       fixed and round-trips". Cold path only.
void to_json(nlohmann::json& j, const SpanId& id);

/// @brief Non-throwing JSON reader: accepts 1..16 hex digits of any case.
///
/// @param j JSON value to read.
/// @param out Destination; malformed or non-string input leaves it unchanged.
/// @note Spec `tracing/record-format`, requirement "Identifier hex format is
///       fixed and round-trips".
void from_json(const nlohmann::json& j, SpanId& out) noexcept;

/// @brief JSON writer: the context as an object of its three fields.
///
/// `trace_id` and `span_id` render as hex strings, `sampled` as its canonical
/// decision name.
///
/// @param j Destination document or field to overwrite.
/// @param context Context to serialize.
/// @note Spec `tracing/record-format`, requirement "SpanContext JSON is
///       non-throwing and partial-field safe". Cold path only.
void to_json(nlohmann::json& j, const SpanContext& context);

/// @brief Non-throwing JSON reader with partial-field safety.
///
/// @param j JSON value to read.
/// @param out Destination; missing or wrong-typed fields keep their previous
///        values, and other fields are still updated.
/// @note Spec `tracing/record-format`, requirement "SpanContext JSON is
///       non-throwing and partial-field safe".
void from_json(const nlohmann::json& j, SpanContext& out) noexcept;

} // namespace nexigen::tracing

/// The identifier types format as their 16-char hex text (mandate 11);
/// contexts format as their to_string() text. Templated contexts (libstdc++
/// 15 substituted-formattability evaluation, same note as ErrorCode).
