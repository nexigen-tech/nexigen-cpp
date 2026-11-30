# Design

## Context

See `proposal.md` - Why. The current packer (`detail/arg_pack.hpp`) has one
`std::string_view` branch and an 8-byte catch-all slot; `Packable` names
`const char*` but the packer stores only the pointer. `slot_size()` returns 8
for every non-string type, so `long double` overflows. `MessageCapacity/2` is
reserved for every string argument, so two `std::string_view`s need 132 bytes
of a 128-byte blob.

Drop cells live in `core::ShardPoolState` (two pending atomics),
`detail::SpamShardState` (pending `throttled_count`) and
`core::ShardPool::ExhaustedCell` (one global cumulative counter). Summaries mix
pending cells with the global counter, and `reset_adopted_state` clears the
pending throttled cell. `dropped()` returns the pending cells, so it is not
monotonic and cannot feed a reliable frame delta.

All changes are cold-path except the producer pack and the drop increments.
The accepted path must remain allocation-free, wait-free and within the
20 ns latency gate.

## Goals / Non-Goals

**Goals:**

- Make every supported string-like argument copy its bytes, never a pointer.
- Support `long double` and other wide scalars without slot overflow.
- Let multiple string arguments fit the default blob.
- Make `dropped()` a monotonic cumulative snapshot over four causes.
- Report each drop exactly once in the in-stream summary, including
  `slot_exhausted`.
- Preserve unreported drop counts across slot adoption.

**Non-Goals:**

- `nexigen-logd` JSON escaping/rotation, settings capacity flags, double
  `initialize()` protection, file-sink batching, and composite aggregates
  (separate changes).
- Changing the default `MessageCapacity`, `ShardCapacity` or `MaxThreads`.
- Adding `std::string` or `std::span` arguments; callers use
  `std::string_view` (or a C string, which is now copied).

## Decisions

### D1: Normalize string-like arguments before layout and packing

`arg_pack.hpp` gains:

```cpp
template <class T> inline constexpr bool is_string_like_v = ...;
// std::string_view, const char*, char*, char[N], const char[N]

template <class T> struct pack_type { using type = T; };
template <class T> using pack_type_t = typename pack_type<T>::type;
// string-like -> std::string_view; everything else unchanged
```

`Producer::emit` computes its offsets, total and render callback over
`pack_type_t<std::remove_cvref_t<Args>>...`, not over the raw argument types.
`pack_one` receives the pack type:

- `std::string_view`: existing two-byte length + bounded copy;
- `const char*` / `char*`: `strnlen(value, payload_capacity + 1)`; null becomes
  an empty view; copy at most `payload_capacity`, set `flag_args_truncated`
  when the length exceeds it;
- `char[N]` / `const char[N]`: `strnlen(value, N)` first (never reads past the
  array), then the same bounded copy;
- all other types: `memcpy` of exactly `sizeof(T)`.

`unpack_one` always materializes a `std::string_view` for string-like slots, so
the consumer never dereferences a producer pointer. The format string is still
checked against the original `Args...` by `FormatWithLocation`; a literal
argument now deduces to `const char(&)[N]`, is accepted by `Packable`, and is
normalized to `string_view` for rendering.

### D2: Compile-time slot layout

A single layout helper owns offsets and total:

```cpp
template <std::size_t MessageCapacity, class... Pack>
struct ArgLayout {
    static constexpr std::size_t string_count = (is_string_like_v<Pack> + ... + 0);
    static constexpr std::size_t scalar_bytes =
        (scalar_slot<Pack>() + ... + 0);           // non-string slots
    static constexpr std::size_t string_payload =
        string_count == 0 ? 0
        : (MessageCapacity - scalar_bytes - 2 * string_count) / string_count;
    static constexpr std::size_t string_slot = 2 + string_payload;
    static constexpr std::size_t total = scalar_bytes + string_count * string_slot;
    static_assert(scalar_bytes + 2 * string_count <= MessageCapacity);
    static_assert(total <= MessageCapacity);
    static constexpr std::array<std::size_t, sizeof...(Pack)> offsets = ...;
};

constexpr std::size_t scalar_slot() {
    constexpr std::size_t width = sizeof(T) < 8 ? 8 : sizeof(T);
    return (width + 7) & ~std::size_t{7};           // align_up(..., 8)
}
```

Consequences at `MessageCapacity = 128`:

```text
one string_view:     payload 126, slot 128, total 128
two string_views:    payload  62, slot  64, total 128
three string_views:  payload  40, slot  42, total 126
long double + u64:   16 + 8 = 24 bytes
```

`arg_offsets<MessageCapacity, Pack...>()` and
`arg_total<MessageCapacity, Pack...>()` keep their signatures and return the
layout values. `slot_size()` is replaced by `scalar_slot()` plus the layout
string slot; no remaining caller computes a string slot from
`MessageCapacity/2`.

Alternative rejected: keep 8-byte scalars and reject `long double`. Rejecting a
type that `std::format` supports is a worse API and leaves the overflow class
for any future wide type. Alternative rejected: variable-length serialization
with a runtime offset table; it adds a parse on the consumer and costs more
than the compile-time layout.

### D3: Pending cells and cumulative totals

Counters are split by purpose:

```text
ShardPoolState (alignas(64), currently 64 bytes):
  atomic<u64> rate_limited              pending, summary resets
  atomic<u64> buffer_full               pending, summary resets
  u64         window_start_ns           owner-only
  u64         tokens_used               owner-only
  atomic<u64> rate_limited_total        cumulative, never reset   (new)
  atomic<u64> buffer_full_total         cumulative, never reset   (new)
  u8          pad_[16]                  keeps sizeof == 64

SpamShardState (alignas(64), currently 64 bytes):
  ... existing fields ...
  atomic<u64> throttled_count           pending, summary resets
  atomic<u64> throttled_total           cumulative, never reset   (new)
  u8          pad_[8]                   keeps sizeof == 64

ExhaustedCell (alignas(64), currently 64 bytes):
  atomic<u64> slot_exhausted            cumulative, never reset   (existing)
  atomic<u64> slot_exhausted_pending    pending, summary claim   (new)
  u8          pad_[48]
```

The existing padding absorbs the new cells, so per-shard memory does not grow.
`DroppedStats` grows by the 8-byte `throttled` field (32 bytes total).

`bump(counter, total)` performs two relaxed `fetch_add`s on the shard's own
cache line. `claim_slot()` exhaustion performs
`slot_exhausted.fetch_add(1, relaxed)` and
`slot_exhausted_pending.fetch_add(1, relaxed)`. The accepted path is untouched.
All new counter operations use `std::memory_order_relaxed`: the counters are
arithmetic observations, they publish no referenced data, and the existing
consumer reads are already relaxed. No lock, CAS loop or fence is introduced on
the producer path.

`ShardPool::rate_limited_total()` and `buffer_full_total()` keep their current
meaning (sum of the primary per-shard cells) because `nexigen::tracing` uses
them and never resets those cells. Logging adds
`rate_limited_cumulative_total()` and `buffer_full_cumulative_total()` for its
monotonic `dropped()`; `slot_exhausted()` stays the cumulative global total and
a new `slot_exhausted_pending()` exposes the claimable cell.

### D4: Summary claim and reset

`ShardPool` gains:

```cpp
[[nodiscard]] std::uint64_t take_slot_exhausted_pending() noexcept {
    std::uint64_t expected = exhausted_.slot_exhausted_pending.load(relaxed);
    while (expected != 0 &&
           !exhausted_.slot_exhausted_pending.compare_exchange_weak(
               expected, 0, relaxed, relaxed)) {
    }
    return expected;
}
void restore_slot_exhausted(std::uint64_t count) noexcept {
    exhausted_.slot_exhausted_pending.fetch_add(count, relaxed);
}
```

Owner summary (`emit_summary_if_needed`):

1. Claim `rate_limited`, `buffer_full` and `throttled_count` with
   `claim_reported()` (relaxed exchange to zero).
2. `se = take_slot_exhausted_pending()`.
3. If all four are zero, return.
4. Compose the same text (it already accepts four counts). If composing fails,
   restore the per-shard claim and `se` and return.
5. `try_push`; on failure restore the per-shard claim and `se`; on success the
   claims are already consumed.

Worker summary (`synthesize_flush_summary`):

1. `se = take_slot_exhausted_pending()` once per flush.
2. Scan shards; for each, claim `rate_limited`, `buffer_full` and
   `throttled_count`.
3. If all claimed counts and `se` are zero, restore `se` (no-op) and return
   false.
4. Compose with the claimed counts and `se`; on failure restore the shard claim
   and `se`; on success return true.

Each summary claims the per-shard pending cells with a relaxed `exchange(0)`
before composing: exactly one concurrent owner/worker summary owns a count, and
an increment committed after the exchange stays pending for the next summary.
If composing or the owner's `try_push` fails, `restore_summary_cells(slot, rl,
bf, th)` adds every claimed count back. Cumulative totals are never touched.
`reset_adopted_state` resets `window_start_ns`, `tokens_used`, `last_hash`,
`repeat_count`, `repeat_window_start`, and the token window; it does **not**
touch `throttled_count` or any total.

### D5: `DroppedStats` is cumulative and self-describing

`DroppedStats` adds `std::uint64_t throttled{}`; `total()` sums all four.
`Producer::dropped()` uses the new `*_cumulative_total()` accessors for every
shard plus the global slot-exhaustion total; it is monotonic. A separate
`Producer::pending_dropped()` (cold, test/diagnostic) uses the existing
primary-cell accessors so tests can still assert reset semantics without making
the public snapshot non-monotonic.

`DroppedStats` gains:

- `to_string()` (updated field list);
- `std::formatter<DroppedStats>` delegating to `to_string()`;
- `to_json`/`from_json` declared in `dropped_stats.hpp` (via
  `nlohmann/json_fwd.hpp` where possible) and defined in
  `src/logging/dropped_stats.cpp`; `from_json` is hostile-input safe and
  `noexcept` under `JSON_NOEXCEPTION=1`.

`Iceoryx2Sink::dropped_delta()` keeps its saturating subtraction but now reads a
monotonic total, so a summary reset no longer causes under-reporting.

### D6: Tests pin the contracts

- `log_record_test`: `const char*` and `char[N]` copy content; source dies
  before rendering; ASan clean; `long double` followed by `uint64_t`; two
  `string_view`s; truncation flag.
- `producer_test`/`async_worker_test`: repeated flush after one
  `slot_exhausted` produces one summary; `dropped()` cumulative does not
  decrease; `pending_dropped()` resets; slot adoption preserves
  `throttled_count` and totals; a failed owner summary push retries; a
  multi-shard snapshot sums both shards; concurrent owner/worker summaries
  report every drop exactly once; TSan on the claim/restore path.
- `logger_counters_test`: `throttled` meter remains separate from
  `rate_limited`.
- `json_format_test`: `DroppedStats` JSON round-trip and `std::format`.

## Risks / Trade-offs

- **`strnlen` on `const char*`** -> the producer reads up to the string-slot
  payload capacity; this is bounded and only paid when such an argument is
  used. A null pointer is treated as empty.
- **Proportional string slots** -> with many string arguments each gets fewer
  bytes; this is explicit and preferable to a compile failure. A string longer
  than its share sets the truncation flag.
- **Wide scalars** -> a call that previously compiled and silently corrupted
  memory may now fail `arg_total <= MessageCapacity` if it genuinely does not
  fit; the error is compile-time and correct.
- **`dropped()` semantics change** -> existing tests that expected pending
  counts after a summary must use `pending_dropped()`; the public API becomes
  monotonic, which is the documented contract.
- **`DroppedStats` ABI** -> additive field and JSON/formatter surface; source
  compatible, binary layout changes. The project rebuilds all consumers.
- **Extra relaxed operations on the drop path** -> only drops pay them; the
  accepted path and latency gates are unaffected.

## Migration Plan

1. Add `pack_type_t`/layout and rewrite `pack_one`/`unpack_one`; update
   `emit`; run `log_record_test` and the ASan probe.
2. Add cumulative cells and the `slot_exhausted` pending claim; update
   `dropped()`/summaries/adoption; update tests.
3. Add `DroppedStats` field and formatting/JSON; run the logging suite.
4. Full matrix (Debug, Release-LTO, TSan, ASan), latency gates,
   `clang-format`/`clang-tidy`, `openspec validate --strict`.

Rollback is a revert; no persisted data or on-disk format changes.

## Open Questions

None.
