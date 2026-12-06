# Spec Delta

## ADDED Requirements

### Requirement: Background core pool is declared per suite and per application

The suite manifest SHALL accept an optional `background_cpu_affinity` (`core::CpuSet`) naming the suite-wide background core pool, and each application SHALL accept an optional per-application override of the same type. An absent application value SHALL inherit the suite value; an absent or empty suite value SHALL mean no background pinning is requested.

#### Scenario: Suite pool is inherited by every application

- **WHEN** the manifest declares a non-empty suite `background_cpu_affinity` and an application omits its own
- **THEN** the resolved background pool for that application equals the suite pool

#### Scenario: Per-application override wins

- **WHEN** an application declares its own non-empty `background_cpu_affinity`
- **THEN** the resolved background pool for that application equals the application value rather than the suite value

#### Scenario: Background pool round-trips through the manifest

- **WHEN** a manifest with a suite `background_cpu_affinity` and a per-app override is serialized and parsed back
- **THEN** both CPU sets are preserved and `to_string()` names them

#### Scenario: Absent field means no background pinning

- **WHEN** neither the suite nor any application declares `background_cpu_affinity`
- **THEN** the manifest stays valid and no background pool is imposed

### Requirement: Background core pool is validated against the application CPUs

The execution manager SHALL resolve the background core pool for each application and SHALL reject the manifest with `InvalidArgument` when a background CPU is not a member of that application's allowed CPU set (`cpus`, or the `resource_group` CPUs when the application joins one). Validation SHALL complete before any process starts.

#### Scenario: Background pool outside the application CPUs is rejected

- **WHEN** an application's resolved background pool names a CPU outside its `cpus`
- **THEN** manifest validation returns `InvalidArgument` and starts nothing

#### Scenario: Background pool within the application CPUs is accepted

- **WHEN** every CPU of the resolved background pool is a member of the application's `cpus`
- **THEN** manifest validation accepts the suite

#### Scenario: Background pool is a subset of a resource-group CPU set

- **WHEN** an application joins a resource group and its resolved background pool is within that group's `cpus`
- **THEN** manifest validation accepts the suite and the pool is applied within the group
