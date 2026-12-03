# ADR 0008 — Hardware domain access seam

- **Status:** Accepted
- **Date:** 2026-12-03
- **Scope:** `nexigen::chrono`
- **Change:** `openspec/changes/archive/2026-11-20-add-chrono-service-contract`

## Context

The daemon must support several hardware time sources — PTP hardware clocks,
firmware latched register blocks, and legacy modules without a latch — without
the publisher ever touching a device register or an ioctl, and it must be
exercisable in tests and CI where no hardware exists. Those two pressures shape
a single abstraction: one correlation pair.

## Decision

1. **The daemon only ever reads a correlation pair.** A backend returns
   `(native_ticks, canonical_ns)` plus a one-sided uncertainty and a latency
   flag; how the pair is obtained is the backend's business. The publisher and
   estimator know nothing about registers, ioctls, or device drivers.

2. **Backends are type-erased function pointers, no RTTI.** `TimeBaseDeviceBackend`
   holds a `void*` and a `DeviceReadPair` thunk, matching the `-fno-rtti` build
   and the project's plain-function-pointer type-erasure style. The caller owns
   the borrowed state and must keep it alive for the backend's lifetime.

3. **Three access modes cover the field.** `PhcCrossTimestamp` reads a PTP
   hardware clock through `PTP_SYS_OFFSET_PRECISE`/`_EXTENDED`; `RegisterPair`
   reads the firmware D1-D3 latched block under a sequence/CRC acceptance
   protocol; `ManualPair` reads the counter and `CLOCK_MONOTONIC_RAW` in
   software and publishes the read window as the pair's latency and uncertainty.

4. **Torn or stale pairs are discarded, never averaged.** `RegisterPairDevice`
   reads the block twice and accepts a pair only when `pair_sequence` did not
   move between the reads and `pair_crc` covers the D1/D2 bytes, rejecting an
   already-seen sequence. This is deliberate lock-in on the firmware register
   contract (`docs/firmware-time-base-register-map.md`).

5. **The same seam runs in simulation.** `SimulatedTimeBaseDevice`,
   `SimulatedPhcDevice`, and `ManualPairDevice` implement the three modes
   in-process so the estimator and publication path are tested without hardware.

## Consequences

**Positive**

- The daemon is device-agnostic: a new hardware source is a new backend, with
  no change to the publisher or estimator.
- The full path is testable in CI through the simulated devices.
- Type erasure stays RTTI-free and allocation-free.

**Negative / accepted**

- Lock-in on the D1-D3 firmware register contract: the acceptance protocol and
  register map are part of the platform boundary, not a local detail.
- Function-pointer backends push lifetime responsibility onto the caller; a
  dangling `void*` is a silent corruption risk with no compile-time guard.
- A backend is an opaque one-function seam, so its failure surface is only as
  visible as the status it reports.

## Alternatives considered

- **A virtual interface per device.** Rejected: RTTI is disabled project-wide,
  and plain function pointers are the established type-erasure style.
- **Read registers/ioctls directly in the publisher.** Rejected: it couples the
  publisher to hardware, blocks simulation, and spreads device knowledge across
  the publication path.
- **Average the two reads instead of the sequence/CRC protocol.** Rejected: it
  hides a torn read inside an "average"; discarding and re-reading keeps the
  pair truthful.

## References

- `include/nexigen/chrono/time_base_device.hpp`,
  `include/nexigen/chrono/phc_cross_timestamp.hpp`,
  `src/chrono/phc_cross_timestamp.cpp`.
- `docs/firmware-time-base-register-map.md` — the D1-D3 register contract.
- `openspec/specs/chrono/time-base/spec.md` — "Hardware domain access modes".
