# Spec Delta

## MODIFIED Requirements

### Requirement: CPU core affinity

`MetricProviderConfig` SHALL carry a harvest-worker `ThreadSpec` instead of a uint64
core mask. The worker SHALL apply it before delivering any batch, supporting CPUs above
63, naming, and Other/FIFO/RR scheduling. An empty CPU set leaves affinity unchanged.
Best-effort failures report without stopping collection; `Required` failures SHALL
prevent the loop and publish failed `startup_status()` without leaking a worker. A zero
interval SHALL create no worker and apply no attributes.

#### Scenario: Harvester affinity is applied

- **WHEN** the provider starts with valid worker attributes and the test queries them on the worker
- **THEN** the name, affinity, policy, and priority are applied and every background sink callback runs on that worker

#### Scenario: Invalid mask is visible

- **WHEN** a requested affinity or scheduler operation fails under `BestEffort`
- **THEN** `startup_status()`/the thread report exposes the failure and batches continue with any successfully applied attributes

#### Scenario: Required failure prevents harvesting

- **WHEN** a requested attribute fails under `Required`
- **THEN** no harvest loop runs, `startup_status()` is an error, and provider destruction is safe without a live worker

#### Scenario: CPU above 63 is supported

- **WHEN** the worker spec contains a permitted CPU above 63
- **THEN** the harvester uses it without a uint64 mask conversion

#### Scenario: Zero mask leaves affinity alone

- **WHEN** the worker CPU set is empty
- **THEN** the worker inherits the process affinity and no pinning call is required to succeed

#### Scenario: Disabled harvesting applies nothing

- **WHEN** `collect_interval` is zero
- **THEN** no worker is created and no thread-attribute system call is made

### Requirement: Provider control plane

The provider SHALL expose `collect_now() noexcept -> core::Status`, `flush() noexcept ->
core::Status`, `startup_status() const noexcept -> core::Status`, `harvest_status()
const noexcept -> core::Status`. Harvest/sink failures SHALL propagate through these
returns, and the provider SHALL stay usable after failed collection. After quiescence,
`collect_now()` and `flush()` SHALL return `NotInitialized` while `startup_status()`,
`harvest_status()` and read-only diagnostics remain available.

#### Scenario: Flush failure is propagated

- **WHEN** the bound sink reports an I/O failure from `flush()`
- **THEN** `MetricProvider::flush()` returns that failure as a `core::Status` error arm

#### Scenario: Collection errors do not crash

- **WHEN** the sink rejects a batch or an internal harvest operation fails
- **THEN** `collect_now()` reports the failure through its `core::Status` and the provider remains usable

#### Scenario: Startup status reports success by default

- **WHEN** the provider starts with an empty worker CPU set and a healthy sink
- **THEN** `startup_status()` returns success

#### Scenario: Harvest status reflects the last collection

- **WHEN** a background collection fails and `harvest_status()` is read
- **THEN** it returns that failure without performing another collection

#### Scenario: Control plane closes after quiescence

- **WHEN** `collect_now()` or `flush()` is called on a quiesced provider
- **THEN** each returns `ErrorCode::NotInitialized` and no sink I/O occurs

### Requirement: Provider diagnostics binding

`MetricProvider` SHALL expose `bind_diagnostics(DiagnosticBinding) noexcept ->
core::Status` with templated logger convenience and `harvest_status() const noexcept ->
core::Status` reporting last collection and sink-flush result. The binding SHALL install
only in configuration mode (harvester stopped, provider unsealed); an attempt when
running or sealed SHALL return `ErrorCode::Conflict` leaving the prior binding. Status
SHALL be readable without collecting, flushing or contacting the sink.

#### Scenario: Configuration binding succeeds

- **WHEN** a binding is installed before the harvester starts (or on a worker-less provider)
- **THEN** it returns success and later transitions reach the callback

#### Scenario: Live rebinding is rejected

- **WHEN** `bind_diagnostics` is called while the harvester is running
- **THEN** it returns `ErrorCode::Conflict`, the previous binding stays installed, and the worker never observes a torn 16-byte binding

#### Scenario: Sealed provider rejects binding

- **WHEN** `bind_diagnostics` is called after quiescence
- **THEN** it returns `ErrorCode::Conflict` and no event is emitted

#### Scenario: A bound callback receives provider events

- **WHEN** a provider with a bound callback reports a transition
- **THEN** the callback receives exactly one event and the provider retains no ownership of the logger

#### Scenario: Unbound provider stays silent

- **WHEN** no binding is installed and collections fail
- **THEN** no callback is invoked and `harvest_status()` still exposes the failure

#### Scenario: Status is pollable without I/O

- **WHEN** `harvest_status()` is read between collections
- **THEN** it returns the last result without collecting, flushing, or contacting the sink
