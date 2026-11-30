# Proposal

## Why

The argument packer has three defects on the hottest public surface:

- `const char*` is accepted by `Packable` but packed as an 8-byte pointer, not
  as string content. A caller passing `path.c_str()` from a temporary gets a
  dangling read on the worker thread, violating `logging/log-record`
  ("`const char*` ... are memcpy-copied into `arg_payload_` at pack time").
- A string literal used as an argument does not compile at all:
  `Args` deduces to `const char(&)[N]`, `remove_cvref_t` leaves `const char[N]`,
  and `Packable` only names `const char*`.
- Any scalar wider than 8 bytes is accepted while its slot is 8 bytes. A
  `long double` (16 bytes) overwrites the following slot or the record tail;
  `arg_total` still reports 8 bytes, so the static capacity check cannot catch
  it.

The fixed string slot (`2 + MessageCapacity/2`) also makes two `std::string_view`
arguments overflow the default 128-byte blob (2 x 66 = 132), so a natural
`logger.info("{} -> {}", from, to)` fails to compile.

Drop accounting has two related defects:

- `slot_exhausted` is a global cumulative counter that is never reset, but
  summaries include it in their "any pending drops" condition. After one slot
  exhaustion, every later `flush()` (and every throttle-window transition)
  synthesizes the same summary again, violating "a summary SHALL NOT repeat
  counts already carried by an earlier summary".
- `reset_adopted_state` clears `spam_state_[slot].throttled_count` when a new
  thread adopts a slot, so token-bucket drops from the previous owner can
  disappear before any flush summary reports them. Drop counters are required
  to persist between flush barriers.

`dropped()` is also non-monotonic (summary resets zero the per-shard cells) and
does not expose token-bucket throttled drops at all, which makes the
`Iceoryx2Sink::dropped_delta()` under-report after a summary.

## What Changes

- Normalize string-like arguments at the pack boundary: `std::string_view`,
  `const char*`, `char*`, `char[N]` and `const char[N]` all copy bounded bytes
  into the record blob and set the truncation flag; no pointer is retained.
- Size scalar slots by `align_up(max(8, sizeof(T)), 8)`, so `long double` and
  other wide scalars are packed and rendered correctly instead of overflowing.
- Size string slots proportionally to the number of string-like arguments and
  the scalar bytes already reserved, so any number of string arguments that
  fits the blob compiles and renders; `arg_total <= MessageCapacity` remains a
  compile-time assertion.
- Split drop accounting into pending cells (consumed by summaries) and
  cumulative totals (returned by `dropped()`); `slot_exhausted` gets separate
  pending/total cells.
- Claim pending `slot_exhausted` with an atomic exchange/CAS so exactly one
  summary reports it; restore the claim if the owner's summary push fails.
- Preserve pending drop cells and cumulative totals when a slot is adopted;
  reset only the throttle window, token window and repeat-suppression state.
- Add `DroppedStats::throttled` (cumulative) and the standard
  `to_string()`/`std::formatter`/`to_json`/`from_json` surface for the modified
  snapshot type.
- Tests: `const char*` source-lifetime case under ASan, string literal
  argument, `long double` followed by another argument, two `string_view`
  arguments, truncation flags, repeated flushes after `slot_exhausted`, slot
  reuse preserving throttled counts, and monotonic `dropped()`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/log-record`: argument normalization, wide-scalar slot sizing,
  proportional string slots, and the copied-string contract.
- `logging/multi-producer`: pending-vs-cumulative drop accounting, the fourth
  (`throttled`) cause, no duplicate `slot_exhausted` summaries, and
  drop-counter preservation across slot adoption.
- `logging/spam-protection`: `throttled_count_` is a pending cell that
  persists across slot adoption until a summary reports it.
- `logging/logger-concept`: `dropped()` is a monotonic cumulative snapshot over
  all four causes.

## Impact

- **Code:** `include/nexigen/logging/detail/arg_pack.hpp`,
  `include/nexigen/logging/detail/producer.hpp`,
  `include/nexigen/logging/detail/spam_protection.hpp`,
  `include/nexigen/core/shard_pool.hpp`,
  `include/nexigen/logging/dropped_stats.hpp`,
  `include/nexigen/logging/detail/iceoryx2_sink.hpp` (delta consumer), and the
  logging tests.
- **Performance:** the accepted path is unchanged. A string-like argument pays
  one bounded `strnlen` at pack time (only when that argument is used); the
  slot math is compile-time. The drop path pays one extra relaxed `fetch_add`
  for the cumulative total. The summary path pays one CAS only when pending
  `slot_exhausted` exists. Latency gates (accepted <= 20 ns, metered <= 20 ns)
  must stay green.
- **Memory:** the new per-shard/per-pool cells fit the existing 64-byte
  padding, so `ShardPoolState`, `SpamShardState` and `ExhaustedCell` keep their
  current sizes; only `DroppedStats` grows by 8 bytes. No new allocation.
- **APIs:** `DroppedStats` gains an additive `throttled` field and the standard
  formatting/JSON surface. `dropped()` becomes monotonic. No other signature
  changes.
- **Dependencies:** none.
- **Docs:** Doxygen on the touched headers, `docs/articles/logging.md` (pack
  rules and drop accounting), and `docs/architecture.md` only if the telemetry
  path description changes.
