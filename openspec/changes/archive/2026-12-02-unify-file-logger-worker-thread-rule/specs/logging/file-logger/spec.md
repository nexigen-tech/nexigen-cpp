# Spec Delta

## ADDED Requirements

### Requirement: Legacy affinity does not implicitly pin the file writer

The library `FileLogger` SHALL map its background writer's CPU affinity only
from the canonical `worker_thread` spec. Legacy file-logger affinity inputs —
the `core_mask` key, the `flush_cpu_affinity` key, and the
`NEXIGEN_LOG_CPU_AFFINITY` environment variable — SHALL NOT implicitly pin the
file writer.

#### Scenario: Legacy affinity is ignored by the file writer

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=0,2` is set and no canonical `worker_thread`
  is configured
- **THEN** the library `FileLogger` writer starts with inherited placement and
  issues no pinning request

#### Scenario: Canonical worker spec still pins the file writer

- **WHEN** the settings carry a `worker_thread` object with an explicit `cpus`
  list
- **THEN** the library `FileLogger` writer applies that CPU set
