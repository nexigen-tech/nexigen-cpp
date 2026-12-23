# Spec Delta

## ADDED Requirements

### Requirement: Execution manager exports background CPUs to RootFG

For every RootFG application, the execution manager SHALL resolve the background CPU pool from `AppSpec.background_cpu_affinity`, falling back to `SuiteManifest.background_cpu_affinity`, and export it as `NEXIGEN_BACKGROUND_CPUS` using the canonical `CpuSet` JSON array encoding. A non-empty pool SHALL override inherited or manifest environment entries; an empty pool SHALL leave the variable absent. Existing CPU-subset validation and `allow_rt_priority` semantics SHALL remain unchanged.

#### Scenario: Per-application background override wins

- **WHEN** a RootFG application declares `background_cpu_affinity: [0,2]` while the suite declares `[1]`
- **THEN** the child environment contains `NEXIGEN_BACKGROUND_CPUS=[0,2]` canonicalized as a sorted CPU-id JSON array

#### Scenario: Suite background pool is inherited

- **WHEN** a RootFG application omits `background_cpu_affinity` and the suite declares `background_cpu_affinity: [2,3]`
- **THEN** the child environment contains `NEXIGEN_BACKGROUND_CPUS=[2,3]`

#### Scenario: Empty background pool leaves the variable absent

- **WHEN** neither the application nor the suite declares a background CPU pool, or the inherited environment sets `NEXIGEN_BACKGROUND_CPUS`
- **THEN** the RootFG child environment has no `NEXIGEN_BACKGROUND_CPUS` entry

#### Scenario: RootFG environment value overrides manifest env

- **WHEN** a RootFG application's `startup_configs[].env` also declares `NEXIGEN_BACKGROUND_CPUS` while the resolved pool is non-empty
- **THEN** the execution-manager-generated pool value wins in the child

#### Scenario: Background pool outside application CPUs is rejected

- **WHEN** a RootFG application's resolved background pool contains a CPU outside its effective `cpus` or `resource_group.cpus`
- **THEN** suite validation fails with `InvalidArgument` before any process starts

#### Scenario: Non-RootFG and RT-priority behavior is unchanged

- **WHEN** a non-RootFG application launches, or a RootFG application sets `allow_rt_priority: true` with a non-root `uid`
- **THEN** the existing `application.json` background snapshot path and the existing `allow_rt_priority`/`uid` validation behavior remain unchanged
