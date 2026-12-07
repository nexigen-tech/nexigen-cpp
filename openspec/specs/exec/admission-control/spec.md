# exec/admission-control Specification

## Purpose
The platform refuses to launch a suite whose declared resource budgets exceed the machine's capacity, so an unsatisfiable suite fails at validation instead of starving or over-committing at runtime.

## Requirements

### Requirement: Machine capacity is resolved from the host or the manifest

The platform SHALL resolve machine capacity as an online CPU count and a total
memory in bytes. When no override is supplied, the capacity SHALL be queried from
the host (online CPU count and physical memory). A Machine Manifest MAY supply a
per-machine override, and a supplied value SHALL win over the host value.

#### Scenario: Host capacity is the default

- **WHEN** no machine declares a capacity override
- **THEN** the capacity equals the host's online CPU count and physical memory

#### Scenario: A manifest override wins

- **WHEN** a machine declares a CPU count and a memory size
- **THEN** those values are used instead of the host-queried values

### Requirement: CPU budgets are admitted per CPU

Before any process starts, the EM SHALL reject the manifest with
`InvalidArgument` when the declared CPU bandwidth cannot be admitted: for any CPU
index, the sum of `cpu_quota_us / cpu_period_us` over budgeted groups whose CPU
set is empty or contains that CPU SHALL NOT exceed `1.0`.

#### Scenario: A single budget within capacity is admitted

- **WHEN** one group declares `cpu_quota_us` equal to `cpu_period_us` on a
  single-CPU machine
- **THEN** validation accepts the manifest

#### Scenario: Two full budgets on one CPU are rejected

- **WHEN** two groups each declare `cpu_quota_us` equal to `cpu_period_us` on a
  single-CPU machine
- **THEN** validation returns `InvalidArgument`

#### Scenario: Disjoint CPU pins are admitted

- **WHEN** two groups each declare a full-CPU budget and are pinned to disjoint
  CPUs on a two-CPU machine
- **THEN** validation accepts the manifest

#### Scenario: Overlapping CPU pins are rejected

- **WHEN** two groups each declare a full-CPU budget and are both pinned to the
  same CPU on a two-CPU machine
- **THEN** validation returns `InvalidArgument`

#### Scenario: An unpinned group is charged to every CPU

- **WHEN** a group declares a budget with an empty CPU set
- **THEN** its bandwidth counts against every CPU index

### Requirement: Memory budgets are admitted against machine memory

Before any process starts, the EM SHALL reject the manifest with
`InvalidArgument` when the sum of `memory_max_mb` over budgeted groups exceeds
the machine memory.

#### Scenario: A memory budget within capacity is admitted

- **WHEN** the sum of memory budgets is below the machine memory
- **THEN** validation accepts the manifest

#### Scenario: Memory budgets over capacity are rejected

- **WHEN** the sum of memory budgets exceeds the machine memory
- **THEN** validation returns `InvalidArgument`

### Requirement: Admission is a cold-path validation gate

Admission SHALL run at manifest validation, before any process starts, and SHALL
NOT allocate or block on any producer or worker hot path.

#### Scenario: Rejection starts nothing

- **WHEN** admission rejects a manifest
- **THEN** no process is launched and no `resource.json` is published
