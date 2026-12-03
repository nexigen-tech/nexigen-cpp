# Design

## Context

See proposal.md for motivation. The publisher's UTC-offset fields and the
seqlock copy are cold paths; the convert and adjtimex changes are correctness
and testability fixes with zero behavior change on the happy path.

## Goals / Non-Goals

**Goals:**

- One writer for `utc_offset_ns`; no discarded validity horizon.
- Same-domain conversion respects validity; `adjtimex` flags are testable.
- The seqlock copy cannot silently drop a new field.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No change to the published values on the happy path.

## Decisions

**D1 — Single-writer UTC offset.** `sample_system_domains` already publishes
`utc_offset_ns = realtime - hub` from the Realtime row; the daemon's separate
`sample_utc_offset` value was overwritten in `publish()` and only survived
(stale) in `mark_lost()`. It is removed, and `mark_lost()` derives the offset
from the Realtime row's anchor pair exactly as `publish()` does. The uncertainty
baseline is a `kUtcUncertaintyBaselineNs` constant (1 ms) widened by the
realtime filter.

**D2 — Same-domain convert validity.** The `from == to` branch now also checks
`contains_native`, matching `hub_from_instant`, so an out-of-window native value
no longer round-trips.

**D3 — Pure adjtimex verdict.** `adjtimex_verdict(AdjtimexStatus)` returns a
plain `AdjtimexVerdict` (`clear_ptp_stack_ready`, `slew_active`,
`step_detected`); `apply_adjtimex_flags` just applies it. No clock access in the
verdict, so it is unit-tested deterministically.

**D4 — memcpy block copy with TSan ignore.** The writer mirrors the reader's
memcpy around the two atomic words, so a new `TimeBaseBlock` field is always
copied. The benign seqlock race is silenced with `__tsan_ignore_thread_begin/end`
(the memcpy interceptor is not suppressed by `no_sanitize_thread`).

## Risks / Trade-offs

- [memcpy is intercepted by TSan] -> wrapped in `__tsan_ignore_thread_begin/end`.
- [Same-domain convert now rejects out-of-window values] -> intended; matches the
  non-same-domain path and the "invalid interval is unresolved" scenario.
