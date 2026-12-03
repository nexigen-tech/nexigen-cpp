# Proposal

## Why

`nexigen-chronod` and its Kalman filter carry three latent correctness defects:
the gain computation can overflow (`int64` signed shift) when the covariance
grows, the daemon fabricates a synthetic instant when its clock read fails, and
the published UTC uncertainty field `utc_unc_ns` is written with a variance
(ns^2) instead of the standard deviation (ns) its name documents. Each fix
restores intended behavior; none changes the service contract.

## What Changes

- `Kalman2` gain computation becomes overflow-safe: `(value * 2^shift) / divisor`
  is computed in 128 bits instead of a signed `value << shift`, and a doubled
  covariance term uses saturating addition instead of `2 * x`.
- `nexigen-chronod` skips a publication tick when `Timestamp::now()` fails,
  instead of publishing a fabricated `generation * 1e9` instant, so the
  heartbeat goes stale and clients fail over to holdover/lost honestly.
- `Kalman2` gains `offset_sigma_ns()` (integer square root of the offset
  variance), and the publisher widens `utc_unc_ns` with that standard deviation
  (nanoseconds) rather than a raw variance (ns^2).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are correctness fixes that restore documented behavior; no
spec-level requirement changes (`skip_specs: true`).

## Impact

- `include/nexigen/chrono/detail/kalman2.hpp`, `src/chrono/kalman2.cpp` — new
  `offset_sigma_ns()` accessor and overflow-safe gain arithmetic.
- `src/chrono/time_base_publisher.cpp` — `feed_system_filters` writes
  `utc_unc_ns` in nanoseconds.
- `tools/nexigen-chronod/main.cpp` — publication skips on clock-read failure.
- `tests/chrono/time_base_test.cpp` — new `kalman2_overflow_safety` and
  `kalman2_sigma` suites.

Performance and allocation: no hot path is touched. The affected code runs only
in the daemon's cold 10 Hz publish loop, remains allocation-free and
soft-float-free (integer fixed point), and adds a bounded integer square root
(Newton, ~63 divisions worst case, 10 Hz).
