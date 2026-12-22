# Spec Delta

## MODIFIED Requirements

### Requirement: Provider construction and sink binding

A `Provider` SHALL construct from `ProviderConfig` with a bound `concepts::Sink`
type-erased via function pointers (no virtual dispatch/RTTI), fixed preallocated
storage, and no background thread; construction SHALL NOT start a thread or deliver a
snapshot, and `snapshot_now()` and UTC authority methods work immediately. The sink MUST
outlive the provider. The platform SHALL construct exactly one provider in the time-base
daemon; applications attach to the published time base instead.

#### Scenario: Construction succeeds with a valid config and sink

- **WHEN** a provider is constructed with a valid `ProviderConfig` and a healthy sink
- **THEN** construction succeeds and no thread is created

#### Scenario: Construction delivers nothing

- **WHEN** a provider is constructed and observed before any trigger
- **THEN** the sink has received no snapshot

#### Scenario: Authority is usable immediately after construction

- **WHEN** `snapshot_now()` and `utc_offset()` are called right after construction
- **THEN** the offsets are sampled and exactly one snapshot is delivered to the bound sink

#### Scenario: Only the daemon owns a provider

- **WHEN** the platform is running with the time-base daemon active
- **THEN** exactly one provider instance exists, in the daemon process, and application processes hold no provider of their own
