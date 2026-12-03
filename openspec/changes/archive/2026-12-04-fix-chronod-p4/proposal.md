# Proposal

## Why

Two structural cleanups remain in `nexigen-chronod`'s engine: `publish()` is an
~88-line function whose history-append block (gap, changed, removed) obscures
the publication flow, and the Kalman filter carries a private `mul_shift` that
duplicates `core::detail::mul_shift_i64` for a signed second operand. Extracting
the history step and centralizing the fixed-point helper improve readability and
remove a drift-prone duplicate.

## What Changes

- Extract `TimeBasePublisher::record_history_changes()` (gap, changed, removed)
  from `publish()`, which now only orchestrates staging, publication and state
  updates.
- Add `core::detail::mul_shift_i64_signed(lhs, rhs, shift)` (signed x signed,
  128-bit, clamped) and drop the Kalman filter's local `mul_shift`, calling the
  shared helper via a `using` alias.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are pure refactors with no spec-level behavior change
(`skip_specs: true`).

## Impact

- `include/nexigen/chrono/time_base_publisher.hpp`,
  `src/chrono/time_base_publisher.cpp` — new `record_history_changes` method.
- `include/nexigen/core/detail/int128.hpp` — new `mul_shift_i64_signed` helper.
- `src/chrono/kalman2.cpp` — local `mul_shift` removed in favor of the core helper.

Performance and allocation: none; both changes are behavior-preserving moves.
