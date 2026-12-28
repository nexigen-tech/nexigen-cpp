# Spec Delta

## MODIFIED Requirements

### Requirement: Provider construction and sink binding

A `Provider` SHALL construct from `ValidatedProviderConfig` with a bound
`concepts::Sink` type-erased via function pointers (no virtual dispatch/RTTI),
fixed preallocated storage, and no background thread; construction SHALL NOT
start a thread or deliver a snapshot, and `snapshot_now()`/UTC authority work
immediately. The sink MUST outlive it. The time-base daemon SHALL publish
through `TimeBasePublisher`; applications attach through `TimeBaseClient` and
never construct `Provider`.

#### Scenario: Construction succeeds with a valid config and sink

- **WHEN** a provider is constructed with a valid `ValidatedProviderConfig` and a healthy sink
- **THEN** construction succeeds and no thread is created

#### Scenario: Construction delivers nothing

- **WHEN** a provider is constructed and observed before any trigger
- **THEN** the sink has received no snapshot

#### Scenario: Authority is usable immediately after construction

- **WHEN** `snapshot_now()` and `utc_offset()` are called right after construction
- **THEN** the offsets are sampled and exactly one snapshot is delivered to the bound sink

#### Scenario: Only the daemon owns a provider

- **WHEN** the time-base daemon and an application client are inspected
- **THEN** the daemon publishes through `TimeBasePublisher`, the application attaches through `TimeBaseClient`, and no application path constructs `chrono::Provider`
