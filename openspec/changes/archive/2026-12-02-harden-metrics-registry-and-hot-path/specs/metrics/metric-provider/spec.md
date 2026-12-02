# Spec Delta

## MODIFIED Requirements

### Requirement: Pre-allocated aligned metric registry

`MetricProvider` SHALL own fixed-capacity, `alignas(64)`-aligned storage for instrument objects, meter identities, and metric names, reserved during initialization. Creating a meter or instrument and harvesting SHALL perform zero dynamic heap allocations, and registry traversal SHALL be contiguous in memory.

#### Scenario: No allocation during creation or harvest

- **WHEN** a test allocation arena is armed and the full registry capacity of instruments is created and harvested repeatedly
- **THEN** no `operator new`, `delete`, `malloc`, `free`, or container growth is observed

#### Scenario: Storage is cache-line aligned

- **WHEN** the registry base address and each instrument slot are inspected
- **THEN** their addresses are multiples of 64 bytes

#### Scenario: Capacity exhaustion is reported

- **WHEN** instrument or meter creation is attempted after the configured capacity for that kind is exhausted
- **THEN** the creation call returns `core::ErrorCode::BufferFull` and does not corrupt existing instruments

#### Scenario: Invalid names are rejected

- **WHEN** a meter or instrument is requested with an empty name, a name longer than 63 characters, or a duplicate instrument name within the same meter
- **THEN** the call returns `core::ErrorCode::InvalidArgument` and consumes no registry slot

#### Scenario: Configured capacity is honored for every kind

- **WHEN** the registry is created with explicit per-kind capacities and meters plus one count of every instrument kind are created up to their configured limits
- **THEN** exactly those limits are admitted and the next creation of each kind returns `core::ErrorCode::BufferFull`

## ADDED Requirements

### Requirement: Provider configuration is validated before allocation

`MetricProviderConfig` SHALL expose a validation step that rejects capacity sets whose record-count total overflows, whose registry allocation arithmetic overflows, or that exceed a documented maximum. A provider SHALL reject an invalid configuration before reserving memory. Validation SHALL leave a valid configuration unchanged.

#### Scenario: Overflowing capacities are rejected

- **WHEN** the configured capacities make the record-count total or the registry allocation arithmetic overflow
- **THEN** validation fails with `core::ErrorCode::InvalidArgument` and no registry block is allocated

#### Scenario: Valid capacities are accepted

- **WHEN** every capacity is a value whose total fits the record-count and allocation limits
- **THEN** validation succeeds and the provider uses exactly those capacities

### Requirement: Harvest delivery does not hold the registry lock

The provider SHALL snapshot harvested records while holding the registry lock and SHALL hand the immutable batch to the sink only after releasing it. Meter and instrument creation SHALL NOT wait for sink I/O, and the batch buffer SHALL remain valid until the delivery call returns.

#### Scenario: Creation proceeds during sink delivery

- **WHEN** a sink blocks inside `on_event` while another thread creates a meter or instrument
- **THEN** the creation completes without waiting for the sink, and the delivered batch still contains the records snapshotted before the delivery

#### Scenario: Overlapping collections keep both batches intact

- **WHEN** two collection triggers overlap
- **THEN** each batch is delivered over a buffer that is not being refilled, and no record is lost or duplicated
