# ADR 0011 — `com` branch coverage starts at the measured baseline

- **Status:** Accepted
- **Date:** 2026-12-08
- **Scope:** `quality/ratchet.tsv` (`coverage.branch`, scope `com`)
- **Change:** `openspec/changes/quality-9-5`

## Context

The release bar declares branch coverage of at least 85 % for `core`, `chrono`
and `com`. `core` and `chrono` reach it with ordinary unit tests (87.7–88.0 %
and 85.2 % respectively). `com` does not: after the error-mapping table, the
hostile JSON matrix and the consumer-wait tests, the measured value is **77.0 %**
(908 of 1 179 branch outcomes).

The remaining 94 outcomes are not ordinary behaviour. They are the failure arms
of the transport wrappers:

- `event_consumer.hpp`: `Subscriber::create`, `EventListener::create` and
  meter-counter creation failures; `receive()`/`try_wait()` errors; the loss
  callback when no counters are bound;
- `event_consumer_set.hpp`: an invalid `status_`, `WaitSet` attach/run errors,
  failed activation consumption and failed drain inside the callback;
- `variable_publisher`/`variable_subscriber`, `publisher`, `waitset`, `field`:
  create/open/loan/send/notify error arms and optional-meter branches.

Only `EventProducer` exposes test-only fault injection
(`EventProducerFaults`). The other wrappers have no seam, so normal operation
cannot enter those arms, and no amount of black-box test writing changes the
number.

## Decision

Record the honest measured value instead of claiming 85 %:

- `coverage.branch com` floor = **77.0** (measured, rounded down to 0.1);
- target = **85.0** by **2027-03-31**;
- this ADR is named in the row, so the gap is dated and attributable.

`core` and `chrono` branch floors are raised to 85.0 immediately. `com` may only
rise from here; reaching 85 % requires a test-only fault seam in the consumer,
set, publisher and waitset wrappers (comparable to `EventProducerFaults`) or a
spec change that scopes the target differently. That work is deliberately not
smuggled into this change.

## Consequences

- A regression below 77.0 % fails the coverage gate with the module named.
- The target date is machine-readable and reviewed with the ratchet; the gap
  cannot disappear silently.
- The aggregate and the module floors stay honest: no threshold is lowered, and
  the only deferred item is recorded as a dated target rather than an exception.
- A future change that adds the fault seam raises the floor to 85 % and retires
  this ADR's target.
