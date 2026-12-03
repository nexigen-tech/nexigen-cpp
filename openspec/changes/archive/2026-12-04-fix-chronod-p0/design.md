# Design

## Context

`nexigen-chronod` samples the system clocks every publication interval and feeds
three two-state Kalman filters (`Kalman2`, integer fixed-point Q12/Q20) with the
measured `MONOTONIC/TAI/REALTIME - hub` offsets. See proposal.md for motivation.
Constraints: the publish loop is cold (10 Hz), must stay allocation-free and
soft-float-free, and `Timestamp::now()` (the hub read) is an un-instrumented hot
path per `fault_injection.hpp` policy.

## Goals / Non-Goals

**Goals:**

- Remove signed-shift overflow UB from the Kalman gain computation.
- Never publish a fabricated instant on a clock-read failure.
- Publish `utc_unc_ns` in the units its name promises (nanoseconds).

**Non-Goals:**

- No change to the Kalman filter's converged numeric behavior on normal inputs.
- No spec-level requirement changes (`skip_specs: true`).
- No fault-injection seam on `Timestamp::now()` (violates the no-hot-path
  instrumentation policy).

## Decisions

**D1 — 128-bit gain division (`mul_div_shift`).**
`k = (value * 2^20) / s` was written `(value << 20) / s`, undefined behavior when
the shifted product does not fit in 64 bits. The numerator is now widened through
the existing `core::detail::multiply_u64` + `divide_u128_u64`, the sign applied to
the magnitude, and the quotient clamped to `int64`.
Alternative: `__int128` — rejected (no compiler extensions in portable code).

**D2 — Saturating doubled term.**
`2 * mul_shift(dt, p01, 12)` could overflow when `mul_shift` had already saturated
to `INT64_MAX`. Replaced with `add_sat(x, x)`, reusing the existing helper.

**D3 — Skip-on-clock-failure.**
On a failed `Timestamp::now()`, `publish_once` returns without publishing. The
heartbeat is not refreshed, so clients observe staleness and transition
holdover -> lost on their own.
Alternative: publish a `Lost` status — rejected because a broken hub clock makes
even the heartbeat meaningless; a stale heartbeat is the honest signal.

**D4 — Integer square root for the uncertainty.**
`utc_unc_ns` must hold a standard deviation (ns), not a variance (ns^2). `Kalman2`
gains `offset_sigma_ns() = floor(sqrt(p00 >> 12))` via a Newton `isqrt_u64` (no
soft-float). The publisher compares and writes sigma directly; it only ever
widens the field.
Alternative: rename the field to a variance — rejected (wire-format change for a
diagnostic field).

## Risks / Trade-offs

- [Integer sqrt uses ~63 divisions worst case] -> cold 10 Hz loop; negligible.
- [Clock-failure skip is not unit-tested] -> no hot-path instrumentation by
  policy; the normal path is smoke-tested and the failure path is a trivial skip.
- [Sigma slightly underestimates (floor of sqrt)] -> acceptable for a diagnostic
  bound; it only widens `utc_unc_ns`, never narrows it.
