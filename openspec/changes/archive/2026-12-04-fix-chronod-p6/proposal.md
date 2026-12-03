# Proposal

## Why

Four remaining defects round out the `nexigen-chronod` hardening: the daemon
still ran a dead `sample_utc_offset` -> `set_utc_calibration` path whose value
was overwritten (and whose validity horizon was discarded), the same-domain
`convert` bypassed its validity window, the `adjtimex` flag mapping was untestable
against the live kernel, and the seqlock writer copied the block field-by-field so
a new field could be silently dropped. Each fix removes dead code or a latent
correctness/maintainability hazard.

## What Changes

- Remove `set_utc_calibration` (and the daemon's `sample_utc_offset` call);
  `utc_offset_ns` is derived from the Realtime row in both `publish()` and
  `mark_lost()`, and the uncertainty baseline becomes a constant.
- `TimeBaseClient::convert` with `from == to` now checks `contains_native`.
- Extract the pure `adjtimex_verdict` so `apply_adjtimex_flags` is testable.
- The seqlock writer copies the block body via `memcpy` (mirroring the reader),
  silenced for ThreadSanitizer with `__tsan_ignore_thread_begin/end`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are dead-code removals and correctness/maintainability fixes with no
spec-level behavior change (`skip_specs: true`).

## Impact

- `include/nexigen/chrono/time_base_publisher.hpp`,
  `src/chrono/time_base_publisher.cpp` — single-writer UTC offset, `adjtimex_verdict`.
- `include/nexigen/chrono/adjtimex_status.hpp` — new `AdjtimexVerdict` + `adjtimex_verdict`.
- `include/nexigen/chrono/detail/time_base_seqlock.hpp` — memcpy body copy + TSan ignore.
- `src/chrono/time_base_client.cpp` — same-domain validity check.
- `tools/nexigen-chronod/main.cpp` — drop `sample_utc_offset`/`set_utc_calibration`.
- `tests/chrono/time_base_test.cpp` — new `adjtimex_verdict` suite and validity assertions.

Performance and allocation: no hot path touched; the UTC offset is now computed
once (by `sample_system_domains`) instead of twice.
