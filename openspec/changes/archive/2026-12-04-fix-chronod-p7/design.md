# Design

## Context

See proposal.md for motivation. The provider/sink layer is the standalone clock
authority; the time-base daemon no longer constructs a provider (see
`fix-chronod-p2`), so these changes affect embedded/standalone users.

## Goals / Non-Goals

**Goals:**

- No duplicated full-write loop; no 128 ms `prepare()`; no fixed-point overflow
  on a stuck clock; a documented cadence-clock choice.

**Non-Goals:**

- No change to the time-base daemon (only the provider/sink layer).

## Decisions

**D1 — Shared full-write loop.** `ConsoleSink` delegates to
`core::sink_io::write_all` (the no-observer overload), removing a ~13-line
duplicate of the loop already used by `JsonFileSink` and `TimeBaseHistoryWriter`.

**D2 — Lazy calibration.** `prepare()` only arms the gate; `acquire()` calibrates
the claimed source on the acquiring (cold) thread, so a `MaxSources` bank no
longer pays `MaxSources` x 2 ms up front for sources never issued. Calibration
failures now surface from `acquire()`, and the spec `chrono/provider` requirement
is updated accordingly.

**D3 — Disarm on failed re-anchor.** `StampSource::reanchor` clears `calibrated_`
when `clock_gettime` fails, so `sample()` falls back to the direct clock instead
of letting `delta * scale_` overflow after hours of continuous clock failure.

**D4 — Cadence clock.** `snapshot_loop` keeps `steady_clock` because
`condition_variable::wait_until` needs a `std::chrono` clock; the NTP slew
(parts-per-billion) is negligible for the cadence and the snapshot stamp is
sampled from `CLOCK_MONOTONIC_RAW` by the provider. Documented, not changed.

## Risks / Trade-offs

- [acquire() now sleeps 2 ms] -> cold path only, and per issued source, not per bank.
- [Calibration failure surfaces on acquire, not prepare] -> captured in the spec delta.
