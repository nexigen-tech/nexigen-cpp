# Design

## Context

See proposal.md — Why. Two producer-side functions hold the last two
complexity-ceiling spots in the logging subsystem:

- `nexigen::logging::detail::Producer<...>::emit<Args...>` — CCN 15
  (`include/nexigen/logging/detail/producer.hpp`), a member template of the
  internal `detail::Producer<M, ...>`.
- `nexigen::core::ShardPool<Record, ShardCapacity, MaxThreads>::claim_slot` —
  CCN 15 (`include/nexigen/core/shard_pool.hpp`), an out-of-line member of the
  `core::ShardPool` template.

`cmake/check_complexity.py` (lizard, threshold 15) scans
`include/ src/ tests/ tools/`. The gate is green today only because both
functions sit exactly on the ceiling. The refactor is behavior-preserving; the
contracts live in `openspec/specs/logging/log-record`,
`logging/multi-producer` and `core/spsc-ring-buffer` and are not changed.

## Goals / Non-Goals

**Goals:**

- Bring `emit` and `claim_slot` to CCN ≤ 10 with every extracted helper well
  under the ceiling (targeting ≤ 8 per helper).
- Preserve exact observable behavior: same drop causes, same counters (shard
  cells and published meters), same memory orders, same cache-line layout, same
  record/push ordering.
- Keep the producer hot path byte-for-byte equivalent after inlining.

**Non-Goals:**

- No change to sinks, loggers, `ShardPool` public surface, or the SPSC ring
  contract.
- No new types, no new files: helpers are `private` members of the existing
  templates.
- No spec text change (`skip_specs: true`).

## Decisions

### D1 — Decompose `emit` into two non-dependent private helpers

`emit` is a variadic member template. Only the argument-packing block depends on
`Args...`; the two decision clusters below operate on the already-assembled
concrete `Record`/`ShardPoolState`, so they extract as ordinary (non-template)
private members.

1. `account_window_budget(core::ShardPoolState& st, const chrono::Timestamp& stamp, std::size_t slot) noexcept -> bool`
   owns the `policy_.enabled` block: window transition (`window_start_ns`,
   `tokens_used`), `emit_summary_if_needed`, and the over-budget drop
   (`bump(st.rate_limited, st.rate_limited_total)` then return `false`).
   Estimated CCN 6 (transition `if`/`else if` + token check + summary guard).
2. `apply_suppression(Record& rec, core::LogLevel level, const chrono::Timestamp& stamp, std::uint32_t tid, std::size_t slot) noexcept -> bool`
   owns the anti-spam block: `spam_.check_rate_limit` (drop → `bump_meter(&Counters::suppressed_rate)`, return `false`), then the
   `repeat_suppression_enabled()` guard, FNV `message_hash`,
   `check_repeat` (drop → `bump_meter(&Counters::suppressed_repeat)`, return
   `false`), and the `previous_repeat > 1U` repeat-summary push. Estimated CCN 8.

After extraction `emit` is: level filter → `claim_slot` → `reset_adopted_state`
→ stamp → `account_window_budget` → pack → `apply_suppression` → `try_push` →
outcome counters. Estimated CCN 4–5.

*Rationale:* `apply_suppression` groups both anti-spam levels because they share
the `spam_st` shard state and the "drop → bump meter → return" shape;
`account_window_budget` groups the transition + token check. Two helpers beat
four because each maps to one verb already present in the header comment
("budget", "suppression").

*Alternatives:*

- One `guard_emission` helper for both clusters — rejected: it would keep
  window and anti-spam decisions together and hover near the ceiling again.
- Return a drop-reason enum instead of `bool` — rejected: the caller has nothing
  to do but bump and return, so an enum adds a type with no consumer.
- Where the meter bump lives: each helper increments the one published counter
  for its own drop cause — `bump_meter(&Counters::rate_limited)` inside
  `account_window_budget`, `bump_meter(&Counters::suppressed_rate)` /
  `suppressed_repeat` inside `apply_suppression` — and returns `false`, so no
  helper duplicates the `counters_` acquire-load. The shard-cell
  `bump(st.rate_limited, st.rate_limited_total)` stays inside
  `account_window_budget`. Keeping the meter bump in `emit` was considered and
  rejected: with a `bool` return the caller cannot know which meter to bump, and
  a drop-reason enum was already rejected above.

### D2 — Decompose `claim_slot` into five private helpers

`claim_slot` is a non-template member; every block extracts cleanly.

1. `lookup_cached_slot() noexcept -> std::int32_t` — the steady-path
   `thread_local ThreadCache cache[8]` scan. Returns the cached slot (≥ 0) on a
   hit; on a stale entry (`owner_ == this`, wrong `instance_id_`) clears the
   entry and returns `-1` (miss); otherwise `-1`. Estimated CCN 4.
2. `reserve_cache_entry() noexcept -> ThreadCache*` — finds a free cache entry
   (the entry cleared by (1) is found here, preserving reuse of the thread's own
   index); returns `nullptr` on overflow after
   `exhausted_.slot_exhausted.fetch_add(1, relaxed)` +
   `exhausted_.slot_exhausted_pending.fetch_add(1, relaxed)`. Estimated CCN 3.
3. `claim_free_slot() noexcept -> std::int32_t` — the `SlotState::Free →
   SlotState::Active` CAS scan over `MaxThreads`; returns the claimed slot, or
   `-1` with the same `slot_exhausted`/`slot_exhausted_pending` relaxed bumps on
   exhaustion. Estimated CCN 3.
4. `publish_active_high_water(std::int32_t claimed) noexcept` — the
   `registration_.active` release-store high-water CAS loop. Estimated CCN 3.
5. `install_registration(std::int32_t claimed, ThreadCache* target) noexcept` —
   the `thread_local ThreadRegistration registrations[8]` destructor-backed
   install plus the cache entry write. Estimated CCN 1.

After extraction `claim_slot` is: `fresh=false` → `lookup_cached_slot` (hit →
return) → `reserve_cache_entry` (null → return -1) → `claim_free_slot` (-1 →
return) → `publish_active_high_water` → `install_registration` → `fresh=true` →
return. Estimated CCN 3–4.

*Rationale:* the current header comment already enumerates "steady path",
"overflow guard", "claim", "publish", "register"; five one-verb helpers mirror
that. `lookup_cached_slot` returning `-1` for both miss and stale is safe
because the caller only ever treats `< 0` as "fall through to claim".

*Alternatives:*

- A sentinel (e.g. `-2`) to distinguish "miss" from "stale" — rejected: the
  stale case is already fully handled inside `lookup_cached_slot` by clearing the
  entry, so the caller needs no distinction.
- Free functions — rejected: they cannot reach the private `slot_states_`,
  `registration_`, `exhausted_` members without widening access.
- A single `resolve_slot` helper — rejected: it would re-bundle the three densest
  decision points (cache scan, overflow, CAS) near the ceiling.

### D3 — No change to concurrency primitives or layout

This is a pure statement re-organization; every atomic and cache-line decision
stays byte-identical:

- **Layout (unchanged):** `alignas(64)` on `ShardPool`, `ShardPoolState`
  (one cache line per shard, `static_assert(sizeof % 64 == 0)`), and the
  producer `Counters` table / `counters_` atomic. Per-thread sharding is
  unchanged: `thread_local ThreadCache cache[8]` and
  `thread_local ThreadRegistration registrations[8]`, plus
  `stamps_[MaxThreads]`.
- **Memory orders (unchanged):** slot claim
  `compare_exchange_strong(Free, Active, acq_rel, relaxed)`; high-water mark
  `compare_exchange_weak(..., release, relaxed)`; `slot_exhausted` and
  `slot_exhausted_pending` `fetch_add(..., relaxed)`; shard drop cells
  `bump(...)` `fetch_add(..., relaxed)`; published meter read
  `counters_.load(acquire)` inside `bump_meter`.

The helpers move statements, never reorder or retune them. The existing
`reset_adopted_state` helper (already extracted) is the in-repo precedent this
change follows.

## Risks / Trade-offs

- **Behavioral drift from a reordered statement** → mitigated by keeping the
  exact statement order inside each helper and running the logging + core suites
  under Debug/Release/TSan/ASan (the drop-cause tests, spam tests, and
  producer/core tests already cover every counter).
- **Over-decomposition** → two helpers for `emit` and five for `claim_slot` are
  deliberate; each helper has CCN ≤ 8 and a one-verb name. No helper is a
  one-line extract.
- **Private members in a `detail`/`core` header** → they are internal, not
  public API; the spec's "no public surface change" intent is met.
- **Template instantiation bloat** → none: the helpers are non-template (`emit`'s
  helpers take concrete types), and all are `inline`/`noexcept`, so inlining
  collapses them back to the current code shape.

## Migration Plan

None — internal refactor with no runtime, config or format change. Rollback is a
`git revert`.
