# Spec Delta

## MODIFIED Requirements

### Requirement: Provider and tracer factory hierarchy

`TracerProvider` SHALL be the only source of `Tracer` instances:
`get_tracer(scope_name)` returns the existing tracer for a repeated name and a distinct
tracer for a new name; tracers come from a pre-allocated config-sized pool, exhaustion
returning `BufferFull`; tracer/span construction outside the hierarchy SHALL fail at
compile time; handles stay memory-safe until provider destruction; once quiesced,
`get_tracer` and span starts report `NotInitialized`.

#### Scenario: Repeated scope names return the same tracer

- **WHEN** `get_tracer("engine")` is called twice on one provider
- **THEN** both calls return the same tracer, whose diagnostic `to_string()` renders the scope name

#### Scenario: Distinct scope names return distinct tracers

- **WHEN** `get_tracer` is called with two different names
- **THEN** two distinct tracers are returned, each rendering its own scope name, and spans start through both concurrently

#### Scenario: Pool exhaustion is surfaced

- **WHEN** more distinct scope names are requested than the configured tracer pool holds
- **THEN** the excess request returns `BufferFull` and previously created tracers remain usable

#### Scenario: Factory-only construction is pinned at compile time

- **WHEN** a translation unit attempts to construct a `Tracer` or a `ScopedSpan` directly
- **THEN** compilation fails — only the provider hierarchy can create them

#### Scenario: Quiesced hierarchy is closed

- **WHEN** `get_tracer()` is called on a quiesced provider
- **THEN** it returns `ErrorCode::NotInitialized` and no tracer slot is claimed

### Requirement: CPU-pinned background consumer

`TracerProvider` runs its background consumer (`std::jthread`) with `ThreadSpec` instead
of a uint64 mask. The consumer self-applies it before `binding_.start` and first
delivery, supporting CPUs above 63, naming and Other/FIFO/RR scheduling; zero/empty
inherits OS placement. It drains shards round-robin in bounded slices while producers
never wait. Best-effort failures stay visible; required failures SHALL fail
`initialize()` and join the worker before its drain loop.

#### Scenario: Worker affinity matches the configured mask

- **WHEN** a provider has valid worker attributes and its consumer delivers a span
- **THEN** the requested name, affinity, policy, and priority were applied before that delivery and are reflected in the startup report

#### Scenario: CPU above 63 is supported

- **WHEN** the worker spec contains a permitted CPU above 63
- **THEN** the consumer uses it without truncating to the compatibility mask

#### Scenario: Pin failures are visible without stopping the pipeline

- **WHEN** an affinity or scheduler request fails under `BestEffort`
- **THEN** the startup snapshot reports the failure, the consumer still runs with any applied attributes, and spans drain

#### Scenario: Required failure rolls back initialization

- **WHEN** an attribute request fails under `Required`
- **THEN** `initialize()` returns `SystemError`, the sink is not started, the worker does not enter its drain loop, and destruction is safe

#### Scenario: Idle consumer wake-ups are bounded by the ceiling

- **WHEN** a provider runs idle with the default ceiling
- **THEN** its consumer thread performs on the order of one wake-up per ceiling interval (≈1 ms), not one per 200 µs, and a raised ceiling reduces the rate proportionally

#### Scenario: Per-shard FIFO and fair drain hold

- **WHEN** multiple producer threads record spans concurrently and the sink drains them
- **THEN** each thread's spans drain in that thread's start order, and no shard is starved by a flooded sibling

#### Scenario: Producers never wait on the worker

- **WHEN** the worker is momentarily delayed and producers keep ending spans
- **THEN** every producer operation completes in bounded time — delays surface only as counted drops, never as blocking

### Requirement: Shutdown drain and flush barrier

`TracerProvider` destruction SHALL stop the worker and drain every accepted record to
the sink; a quiesced provider SHALL NOT drain or touch its sink again. `flush()` SHALL
return only after every span accepted before the call is sink-durable. If the consumer
stopped, `flush()` SHALL fail promptly. Repeated `initialize()` after consumer exit
SHALL report `SystemError`; handle operations after destruction/quiescence SHALL fail
with `NotInitialized`.

#### Scenario: Destruction does not lose accepted records

- **WHEN** producers end spans and the provider is destroyed immediately after
- **THEN** every span accepted before destruction is delivered to the sink before the destructor returns

#### Scenario: Flush waits for durability

- **WHEN** spans are ended and `flush()` is called
- **THEN** the call returns only after those spans have drained and the sink's flush has completed, surfacing sink errors

#### Scenario: Flush fails fast after the consumer stops

- **WHEN** `flush()` is called while or after the consumer has stopped
- **THEN** it returns `SystemError` promptly instead of sleeping for the full timeout

#### Scenario: Repeated initialization notices a dead consumer

- **WHEN** `initialize()` is called again after the consumer exited without quiescence
- **THEN** it returns `SystemError` and does not report a healthy initialized provider

#### Scenario: Dead handles report NotInitialized

- **WHEN** a tracer handle outlives its provider and starts a span
- **THEN** the operation fails with `NotInitialized` and no memory error or sanitizer diagnostic occurs

#### Scenario: Quiesced provider is not drained again

- **WHEN** a provider that has already been quiesced is destroyed
- **THEN** the destructor performs no drain, no sink flush, and no sink stop, and no duplicate record reaches the sink

### Requirement: Provider diagnostics binding

`TracerProvider` exposes `bind_diagnostics(DiagnosticBinding) noexcept -> core::Status`
with templated logger convenience and `delivery_status() const noexcept -> core::Status`
reporting last delivery and flush result. The binding SHALL install only in
configuration mode — before `initialize()` or while not running/unsealed; attempts while
running/sealed SHALL return `ErrorCode::Conflict` leaving the prior binding. Status is
readable without draining, flushing or contacting the sink.

#### Scenario: Configuration binding succeeds

- **WHEN** a binding is installed before `initialize()`
- **THEN** it returns success and later transitions reach the callback

#### Scenario: Live rebinding is rejected

- **WHEN** `bind_diagnostics` is called while the consumer is running
- **THEN** it returns `ErrorCode::Conflict`, the previous binding stays installed, and the worker never observes a torn 16-byte binding

#### Scenario: Sealed provider rejects binding

- **WHEN** `bind_diagnostics` is called after quiescence
- **THEN** it returns `ErrorCode::Conflict` and no event is emitted

#### Scenario: A bound callback receives provider events

- **WHEN** a provider with a bound callback reports a transition
- **THEN** the callback receives exactly one event and the provider retains no ownership of the logger

#### Scenario: Unbound provider stays silent

- **WHEN** no binding is installed and delivery fails
- **THEN** no callback is invoked and `delivery_status()` still exposes the failure

#### Scenario: Status is pollable without I/O

- **WHEN** `delivery_status()` is read between spans
- **THEN** it returns the last result without draining, flushing, or contacting the sink
