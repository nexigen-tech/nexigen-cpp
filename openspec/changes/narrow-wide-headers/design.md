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
- 16 → **12** by four structural edits (group B), meeting the target.
- No behavior change; the settings aggregate, logger output and CAN transfer behavior stay
  identical.

**Non-Goals:**

- The remaining 12 wide headers (policies 5, `telemetry_core` 125, `synchro` 3, `can_client` 70,
  `virtual_can_driver` 60, `application_events` 57). Pushing below 12 is a separate redesign
  program: policies compose logger/meter/sink objects, `synchro` holds a consumer by value, and
  `telemetry_core` holds every subsystem.
- Any change to the JSON program or the public surface count.

## Decisions

### D1. Group A: forward declarations and redundant includes

| Header | Change | Why it is safe |
|---|---|---|
| `app/command_line.hpp` | drop `app/app_settings.hpp`, forward-declare `struct Settings;` | the header takes `Settings&` parameters only |
| `app/telemetry_layout.hpp` | same | it reads `metrics::Settings`/`tracing::Settings` through references |
| `metrics/metrics_settings.hpp` | include `metric_provider_config.hpp` instead of `metric_provider.hpp` | the member's type lives in the config header |
| `logging/file_logger.hpp` | drop `concepts/logger_concept.hpp` | the base class header provides it |

Each is verified by compiling the header alone and by the closure count.

### D2. Group B: opaque producer members in the CAN adapters

`can_receiver`/`can_transmitter` hold `std::optional<com::EventProducer<T>>` by value. The member
becomes `std::unique_ptr<com::EventProducer<T>>` with the destructor defined out of line (where
the producer is complete), or `std::shared_ptr` if the adapter must stay copyable. The header
forward-declares `template <class T> class EventProducer;`. The producer is created during
attach, so the allocation is cold.

### D3. Group B: the Iceoryx2 logger composes its core

`Iceoryx2Logger` stops deriving from `detail::LoggerCore<...>` and holds
`std::unique_ptr<detail::LoggerCore<...>>`, forwarding the public methods. The public API
(`log`, `flush`, diagnostics accessors) is unchanged. The producer path gains one indirection per
emitted record; the allocation trap and the latency gate measure it. If the indirection shows in
the latency budget, the fallback is to narrow `logger_core.hpp` itself (move its heavy cold part
to a detail header) and keep inheritance — recorded as an alternative, not taken by default
because it moves code rather than removing the dependency.

### D4. Group B: tracing settings behind an accessor

`Settings` holds `std::shared_ptr<const tracing::Settings>` (shared, so the aggregate stays
copyable and copies share the immutable settings) and exposes
`const tracing::Settings& tracing() const`. The constructor, the parser and the serializer are
the only places that need the complete type; they live in `app/app_settings.cpp`. Callers change
`settings.tracing.x` to `settings.tracing().x`; the change record lists the sites.

*Alternative:* `unique_ptr` + a copy constructor that deep-copies. Rejected: the aggregate is
copied in hot setup paths and the deep copy would add allocations for no benefit.

### D5. Scope stops at 12

The target is "at most 12 public headers above 50". The four remaining clusters need object
graphs to change (policies hold logger/meter/sink instances, `synchro` holds a consumer,
`telemetry_core` holds every subsystem). That is a separate programme with its own risk profile;
this change records the list and stops where the metric is met.

### D6. Measurement and verification

- After group A: closure count 16; commit lowers the ceiling not yet (target is 12) — the
  ceiling stays 22 until the target is reached, per the budget's shrink-only rule.
- After group B: 12; lower the ceiling to 12, keep the dated target.
- Allocation trap (`tools/` and telemetry producers), TSC/producer latency gates, app settings
  tests (aggregate, worst status, serialization), logger tests, CAN e2e, packaging consumer.

## Risks / Trade-offs

- **[The logger indirection shows in the latency budget]** → measure; fallback in D3.
- **[`Settings` copy semantics change]** → shared immutable tracing storage keeps the aggregate
  copyable; the settings tests cover copying and equality of loaded values.
- **[A caller uses `settings.tracing` as a member]** → the compiler finds every site; the change
  record lists them; no release exists.
- **[The CAN adapters stop being copyable]** → they already own resources; if they must stay
  copyable, use `shared_ptr` for the producer as in D2.
- **[The graph simulation is optimistic]** → each group is measured; if group B does not reach
  12, the ADR records the achieved value and the target is re-scoped rather than force-fitted.

## Migration Plan

1. Record the baseline (22 wide, the simulation table) and the caller list for `settings.tracing`.
2. Group A: four commits, each removing one include and running the module suite.
3. Group B: CAN adapters, then the logger composition, then the settings accessor.
4. Measure; lower the ceiling to the achieved value; if it is 12, the target is met.
5. Docs, ADR, changelog, validation.
6. Rollback: each edit is independent; the settings accessor revert restores the member and the
   spec revert restores the requirement.

## Open Questions

- Whether the logger composition should also absorb `FileLogger` in the same change (it has the
  same base). The measurement decides: `file_logger` is already below 50 after group A.
- Whether the remaining 12 should be attacked by a follow-up `narrow-policies-and-synchro`
  programme. Recorded, not planned here.
