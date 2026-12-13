# Design

## Context

See `proposal.md` for the measured feasibility. The simulation is a graph result: it says which
include edges must disappear for the count to fall. The design turns each edge into a real
edit and records the fallback for the cases where the type must stay complete.

Constraints:

- No hot-path change: the logger producer path and the CAN receive path are real-time adjacent.
  The allocation trap and the latency gates are the guard.
- `Settings` is used by value throughout the app/exec code; whatever the opaque member is, the
  aggregate must stay copyable and keep its serialization.
- `Settings` is described member by member in `app/settings`; the tracing member becomes an
  accessor (spec delta above).
- `Iceoryx2Logger` and `FileLogger` derive from `detail::LoggerCore<...>`; the base must be
  complete for inheritance, which is the whole reason the header is wide.

## Goals / Non-Goals

**Goals:**

- 22 → 16 by mechanical include removal (group A).
- 16 → **13** by the implementable structural edits (group B: the CAN pair and the settings
  accessor), with the logger cut blocked and deferred to a redesign.
- No behavior change; the settings aggregate, logger output and CAN transfer behavior stay
  identical.

**Non-Goals:**

- `logging/iceoryx2_logger.hpp` (64): composition of `detail::LoggerCore` needs the complete
  core type for every template instantiation; reaching below 50 there is a redesigned,
  non-template logging core (runtime capacities or a pimpl transport), not header hygiene.
- The remaining 13 wide headers (policies 5, `telemetry_core` 125, `synchro` 3, `can_client` 70,
  `virtual_can_driver` 60, `application_events` 57). Pushing below 13 is a separate redesign
  programme: policies compose logger/meter/sink objects, `synchro` holds a consumer by value, and
  `telemetry_core` holds every subsystem.
- Any change to the JSON program or the public surface count.

## Decisions

### D1. Group A: forward declarations and redundant includes

| Header | Change | Why it is safe |
|---|---|---|
| `app/command_line.hpp` | drop `app/app_settings.hpp`, forward-declare `struct Settings;` | the header takes `Settings&` parameters only |
| `app/telemetry_layout.hpp` | drop `app/app_settings.hpp`; the settings overload moves to `telemetry_layout.cpp` | the header only names `metrics::Settings`/`tracing::Settings` as reference parameters, so forward declarations suffice |
| `metrics/metrics_settings.hpp` | include `metric_provider_config.hpp` instead of `metric_provider.hpp` | the member's type lives in the config header |
| `logging/file_logger.hpp` | drop `concepts/logger_concept.hpp`; the header-level `concepts::Logger` assert moves to the logging suite | the base class does **not** provide the concept (measured correction): `tests/logging/null_logger_test.cpp` already pins `FileLogger<>` and `FileLogger<64, 128>` (ADR 0036) |

Each is verified by compiling the header alone and by the closure count.

### D2. Group B: the CAN adapters forward-declare the producer

`can_receiver`/`can_transmitter` already hold `com::EventProducer<T>*` members; the include of
`event_producer.hpp` only supplied the template head. The header replaces it with a forward
declaration of the same constrained template
(`template <com::concepts::EventPayload T, core::concepts::MeterLike M> class EventProducer;`)
plus the concept and default-meter headers, and spells `EventProducer<T, core::NullMeter>` at the
use sites because a class-template declaration may not repeat the default argument. The
implementations include `event_producer.hpp` where the producer is complete.

### D3. Group B: the Iceoryx2 logger keeps inheritance (measured blocker)

The design's first choice was composition of `detail::LoggerCore<...>`. It is not implementable:

- `Iceoryx2Logger<ShardCapacity, MessageCapacity, MaxThreads, M>` is a header-only class
  template. The core type is a different type per instantiation, and both constructing it and
  calling `log()`/`flush()`/diagnostics need the complete type inside the template.
- Out-of-line definitions would need explicit instantiation of a public template with an open
  parameter set; the tree alone uses five combinations.
- A type-erased core would put a virtual dispatch on the producer hot path, which the wait-free
  mandate and the producer latency gate forbid.

The recorded fallback (narrow `logger_core.hpp`) does not reach 50 either: the core's `Producer`
and `Worker` members are the heavy types and must stay complete for the derived class. The
logger therefore keeps inheritance and stays at 64; the cut moves to a redesigned, non-template
logging core in a separate programme. No producer-path code changes, so the allocation trap and
the latency gate are unaffected by this change.

### D4. Group B: tracing settings behind an accessor

`Settings` holds `std::shared_ptr<const tracing::Settings>` (shared, so the aggregate stays
copyable and copies share the immutable settings) and exposes
`const tracing::Settings& tracing() const`; empty storage returns the built-in defaults.
`void set_tracing(tracing::Settings)` publishes a merged value copy-on-write (cold path), because
the loader, the execution manager's stream-path rewrite and the tests still mutate tracing after
the aggregate exists. The accessor, the setter, the parser and the serializer live in
`app/app_settings.cpp`; `app/telemetry_core.hpp` also includes
`tracing/tracing_settings.hpp` where it reads `tracing().options`. Those are the only places
that need the complete type. Callers change
`settings.tracing.x` to `settings.tracing().x`; the change record lists the sites.

*Alternative:* `unique_ptr` + a copy constructor that deep-copies. Rejected: the aggregate is
copied in hot setup paths and the deep copy would add allocations for no benefit.

### D5. Scope stops at 13

The dated target is re-scoped to the achieved **13** (from 12): the measured blocker in D3 is
the difference. The remaining clusters need object graphs to change (policies hold
logger/meter/sink instances, `synchro` holds a consumer, `telemetry_core` holds every subsystem).
That is a separate programme with its own risk profile; this change records the list and stops
where the metric is measured.

### D6. Measurement and verification

- After group A: closure count 16; the ceiling stays 22 until the final measurement, per the
  budget's shrink-only rule.
- After group B: 13; lower the ceiling and the target to 13 in the same change.
- Allocation trap (`tools/` and telemetry producers), TSC/producer latency gates, app settings
  tests (aggregate, worst status, serialization), logger tests, CAN e2e, packaging consumer.

## Risks / Trade-offs

- **[Composition is not implementable for the logger template]** → measured and recorded in D3;
  the cut is deferred and the target re-scoped to 13.
- **[`Settings` copy semantics change]** → shared immutable tracing storage keeps the aggregate
  copyable; the settings tests cover copying and the loaded values.
- **[A caller uses `settings.tracing` as a member]** → the compiler finds every site; the change
  record lists them; no release exists.
- **[The graph simulation is optimistic]** → it was: the logger edge is not removable, so the
  measured value (13) replaces the projected 12.

## Migration Plan

1. Record the baseline (22 wide, the simulation table) and the caller list for `settings.tracing`.
2. Group A: four commits, each removing one include and running the module suite.
3. Group B: CAN adapters, then the settings accessor; record the logger blocker.
4. Measure; lower the ceiling and the target to the achieved value (13).
5. Docs, ADR, changelog, validation.
6. Rollback: each edit is independent; the settings accessor revert restores the member and the
   spec revert restores the requirement.

## Open Questions

- Whether the logger should be redesigned as a non-template core (runtime capacities or a pimpl
  transport) in a follow-up programme. Recorded, not planned here.
- Whether the remaining 13 should be attacked by a follow-up `narrow-policies-and-synchro`
  programme. Recorded, not planned here.
