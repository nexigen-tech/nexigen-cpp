# Spec Delta

## MODIFIED Requirements

### Requirement: Host capacity is resolved from the host or the manifest

The platform SHALL resolve host capacity as an online CPU count and a total
memory in bytes. When no override is supplied, the capacity SHALL be queried from
the host (online CPU count and physical memory). A Machine Manifest MAY supply a
per-machine override, and a supplied value SHALL win over the host value.

#### Scenario: Host capacity is the default

- **WHEN** no machine declares a capacity override
- **THEN** the capacity equals the host's online CPU count and physical memory

#### Scenario: A manifest override wins

- **WHEN** a machine declares a CPU count and a memory size
- **THEN** those values are used instead of the host-queried values

### Requirement: Memory budgets are admitted against host memory

Before any process starts, the EM SHALL reject the manifest with
`InvalidArgument` when the sum of `memory_max_mb` over budgeted groups exceeds
the host memory.

#### Scenario: A memory budget within capacity is admitted

- **WHEN** the sum of memory budgets is below the host memory
- **THEN** validation accepts the manifest

#### Scenario: Memory budgets over capacity are rejected

- **WHEN** the sum of memory budgets exceeds the host memory
- **THEN** validation returns `InvalidArgument`
