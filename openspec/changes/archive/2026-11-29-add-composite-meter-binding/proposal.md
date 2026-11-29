# Proposal

## Why

`CompositeLogger` cannot be used as an `InfrastructurePolicy::Logger`. The policy
contract (`include/nexigen/app/infrastructure.hpp:96`) requires the logger type to
expose `bind_meter(metrics::Meter*)`, and `Infrastructure` calls that hook after the
metric provider starts; every concrete logger and `NullLogger` implement it, but the
composite does not. Today the only way to bind logging self-metrics through a
composite is to reach into each member manually with `get<...>()`, so a composite
policy silently loses the logger counters (or fails the contract at compile time).

## What Changes

- Add `bind_meter(Meter*)` to `CompositeLogger`, forwarding the call to every
  member and returning the first member failure, mirroring `flush()` semantics.
- A `NullMeter` member accepts the call as a no-op; an empty composite returns
  success.
- With this hook present, a composite satisfies the logger side of
  `InfrastructurePolicy`, so a future `CompositePolicy` needs no special casing.
- Correct the logging capability inventory in `docs/architecture.md`: it lists 14
  capabilities and omits `logger-quiescence`, while the spec tree has 15.

No **BREAKING** changes: `bind_meter` is additive and nothing in `CompositeLogger`
changes shape, allocation, or dispatch.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/composite-logger`: new requirement "Meter binding fans out to every
  member" — the composite exposes the meter-binding hook, forwards it once per
  member, and reports the first failure.

## Impact

- **Code:** `include/nexigen/logging/composite_logger.hpp` gains one template
  method; `tests/logging/composite_logger_test.cpp` gains coverage; one line in
  `docs/architecture.md`.
- **Performance:** hot path unchanged — `bind_meter` is a cold-path control hook
  called once during infrastructure initialization. No allocation, no atomics, no
  new dispatch, and no measurable change to the accepted-record latency
  (current gate: accepted ≤20 ns, metered path ≤20 ns).
- **Memory:** none; the composite stores no new state, and binding state lives in
  each member's existing producer counter table.
- **APIs:** additive only. `CompositeLogger` keeps every existing member and
  satisfies `concepts::Logger` exactly as before.
- **Dependencies:** none added; the method is templated on the meter type, so the
  logging target stays free of `nexigen/metrics`.
