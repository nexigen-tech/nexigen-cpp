# ADR 0007 — Two estimation regimes for domain coefficients

- **Status:** Accepted
- **Date:** 2026-12-03
- **Scope:** `nexigen::chrono`
- **Change:** `openspec/changes/archive/2026-11-19-add-time-base-service`

## Context

The daemon publishes, for every time domain, a coefficient row that maps that
domain to and from canonical nanoseconds. Two very different kinds of numbers
feed those rows: hardware device counters sampled as `(native ticks, canonical
ns)` correlation pairs, and host system clocks sampled as offsets
(`MONOTONIC − hub`, `TAI − hub`, `REALTIME − hub`). A reader looking at the
code expects one filter to fit both, but there are deliberately two.

## Decision

1. **Device rows use a fixed-window endpoint fit.** `TimeBaseEstimator` keeps
   the last 64 correlation pairs, derives the scale from the window endpoints
   (min/max native counter and their canonical instants), and anchors the map at
   the sample with the *smallest residual*, reporting the residual spread as
   uncertainty. Rationale: PCIe/device read latency is one-sided — it can only
   add delay to the canonical side — so the minimum-residual sample is the
   truest anchor, and the endpoint scale minimizes the influence of any single
   delayed sample.

2. **System offsets use a Kalman filter.** `detail::Kalman2` tracks the offset
   and its drift for each of `MONOTONIC`, `TAI`, and `REALTIME` against the hub.
   Rationale: these are slowly drifting offsets with read noise on every sample,
   not one-sided-latency pairs; a Kalman smooths the noise and predicts the
   drift, where an endpoint fit would over-fit the most recent reads and jitter.

3. **Both regimes are fixed-storage and allocation-free.** The estimator is a
   64-entry ring; each Kalman holds constant state. Both run cold-path in the
   daemon only, never on a producer path.

## Consequences

**Positive**

- Each regime matches the noise structure of its source: one-sided latency for
  device pairs, symmetric read noise around slow drift for system offsets.
- No unbounded storage: a rolling 64-sample window and constant-state filters
  track slow drift forever.

**Negative / accepted**

- Two mechanisms to understand and maintain instead of one; a contributor must
  learn both.
- The split is only correct because device latency is one-sided. A future
  source with symmetric latency would sit badly in either regime and would need
  a third.

## Alternatives considered

- **One Kalman for everything.** Rejected: a Kalman assumes roughly symmetric
  noise; hardware correlation pairs have one-sided latency and would bias the
  estimate.
- **One endpoint fit for everything.** Rejected: system offsets are noisy
  around a slow drift, and endpoints amplify the read noise into jittery rows.
- **Least-squares over the whole window.** Rejected: more arithmetic for no
  gain — the minimum-residual anchor already exploits the one-sided latency
  shape, and the endpoint scale is cheaper and robust to the single worst
  delayed sample.

## References

- `include/nexigen/chrono/time_base_estimator.hpp` — fixed-window endpoint fit.
- `include/nexigen/chrono/detail/kalman2.hpp` — the system-offset filter.
- `include/nexigen/chrono/time_base_publisher.hpp` — where the three Kalman
  filters are owned and fed.
- `openspec/specs/chrono/time-base/spec.md` — "Domain coefficient row" and
  "Coefficient history".
