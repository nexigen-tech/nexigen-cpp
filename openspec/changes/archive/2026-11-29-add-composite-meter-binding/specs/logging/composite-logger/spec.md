# Spec Delta

## ADDED Requirements

### Requirement: Meter binding fans out to every member

`CompositeLogger<Loggers...>` SHALL expose `bind_meter(Meter*) noexcept ->
core::Status` and forward the borrowed meter to every member exactly once in pack
order. An empty composite SHALL report success. The composite SHALL add no member
state, allocation, virtual dispatch, or atomic traffic, so it stays usable as the
logger type of an `InfrastructurePolicy`.

#### Scenario: Every member receives the meter

- **WHEN** `bind_meter(&meter)` is called on a composite whose members are async
  loggers instantiated with that meter type, and the composite then logs and flushes
- **THEN** every member's counters observe the accepted record, so the composite
  path and the direct-member path produce the same counter totals

#### Scenario: Counter-free members accept the binding

- **WHEN** the composite contains `NullLogger` or a logger instantiated with
  `core::NullMeter` alongside metered members
- **THEN** the call succeeds and only the metered members publish counters

#### Scenario: Empty composite succeeds

- **WHEN** `CompositeLogger<>` is bound and then flushed
- **THEN** both calls report success and nothing is emitted anywhere

#### Scenario: Diagnostics survive binding

- **WHEN** `to_string()` is called on a composite after a successful binding
- **THEN** the tree dump still names the composite level, the member count, and
  each member's own diagnostic text, and a nested `CompositeLogger` still recurses

### Requirement: Meter binding keeps the first member failure

`bind_meter` SHALL visit every member even after a rejection and SHALL return the
first member failure, mirroring `flush()` and `quiesce()`, so a later member's
success never masks an earlier failure. The binding SHALL remain a cold
control-plane call that performs no record-path work.

#### Scenario: First failure wins

- **WHEN** one member rejects the binding (for example a member instantiated with a
  different meter type) and a later member accepts it
- **THEN** every member is still visited and `bind_meter` returns the first
  member's failure, never the later success

#### Scenario: Rejection surfaces at startup

- **WHEN** an `InfrastructurePolicy` logger is a composite whose member rejects the
  meter binding
- **THEN** the composite propagates that failure to `Infrastructure`, which fails
  initialization instead of running partially instrumented
