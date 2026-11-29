# Design

## Context

See `proposal.md` — Why. `CompositeLogger` already owns two cold control-plane
folds with identical semantics: `flush()` and `quiesce()` visit every member
without short-circuiting and return the first failure through
`core::sink_pack::combine`. The missing piece is only the meter-binding hook that
`InfrastructurePolicy` requires (`include/nexigen/app/infrastructure.hpp:96`) and
that `Infrastructure` calls once after the metric provider starts
(`include/nexigen/app/infrastructure.hpp:840`).

## Goals / Non-Goals

**Goals:**

- One additive hook that makes a composite satisfy the policy's logger contract.
- Identical failure semantics to `flush()`/`quiesce()`: visit everyone, first
  failure wins.
- Zero cost on the accepted-record path and zero new state.

**Non-Goals:**

- Adding a `CompositePolicy` or changing `Infrastructure`/`InfrastructurePolicy`.
- Binding meters automatically during member `initialize()` calls.
- Introducing per-member meter routing (one meter per leaf) in this change.

## Decisions

### D1: Implement the hook on `CompositeLogger`, not in a policy

The policy contract is written against the logger type, so the type must expose
`bind_meter`. Adding a `CompositePolicy` that reaches into `get<...>()` per member
would leave the type itself non-conforming and push the knowledge into every
future policy.

*Alternative rejected:* a policy-only workaround — it does not remove the compile
failure for `Policy::Logger = CompositeLogger<...>` and duplicates the fan-out
loop at each call site.

### D2: Forward once per member, first failure wins

The method mirrors the existing `flush()`/`quiesce()` shape exactly:

```cpp
template <class Meter> [[nodiscard]] core::Status bind_meter(Meter* meter) noexcept {
    core::Status result{};
    this->for_each([&result, meter](auto& lg) noexcept {
        result = core::sink_pack::combine(result, lg.bind_meter(meter));
    });
    return result;
}
```

Every member is visited even after a failure, so a later success cannot mask an
earlier rejection. This is the same asymmetry fix previously applied to
`CompositeLogger::flush` (first error, not last).

*Alternatives rejected:* stop at the first failure (leaves later members unbound
and makes behavior depend on pack order); return the last failure (regresses the
first-error contract that `flush()` already fixed).

### D3: Empty composite and counter-free members succeed

The fold starts from a default-constructed `core::Status`, so an empty pack returns
OK. `NullLogger` and any `core::NullMeter` instantiation already accept any meter as
a no-op, so a heterogeneous composite reports only real binding failures; the
composite adds no special case for them.

### D4: No new shared state, atomics, or layout change

`CompositeLogger` gains no member: the meter lives in each member's producer
counter table, published through the existing `bind_meter` path. There is no new
atomic, no `std::memory_order` choice to make, no `alignas(64)` cell, and no
per-thread shard sizing to revisit. The call is cold path — once per process
startup, before any consumer depends on the counters — so it performs no
allocation and never runs on a record path.

## Risks / Trade-offs

- **Meter type mismatch inside a heterogeneous composite** -> the mismatching
  member returns `InvalidArgument` through its existing `bind_meter`, the composite
  surfaces it as the first failure, and `Infrastructure` fails startup with that
  error instead of running partially instrumented.
- **Binding order dependence** -> members are visited in pack order, and the error
  reported is the first in that order; documented in the requirement so users can
  predict which member's rejection is surfaced.
- **Double binding** -> calling `bind_meter` twice republishes each member's table,
  matching the direct-logger behavior; no composite-level guard is added.

## Migration Plan

1. Add the method; no configuration, ABI, or data migration is required.
2. Rollback is deleting the method; no state or persisted data depends on it.

## Open Questions

None. Routing different meters to different leaves, and a first-class
`CompositePolicy`, remain separate changes if the need appears.
