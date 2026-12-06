# Spec Delta

## ADDED Requirements

### Requirement: Application configures its background threads from the pool

`Application` SHALL apply `background_cpus` from the merged settings to every
background thread it owns — the logger writer, the metrics harvester (when a
collect interval is configured), the tracing worker, and the signal watcher —
before `run`. Each background thread SHALL apply the affinity on its own thread
through `WorkerThread`; no background thread SHALL receive a scheduler policy or
priority from this setting. The caller's `run`/tick thread SHALL NOT be pinned by
this setting.

#### Scenario: Every background thread inherits the pool

- **WHEN** `background_cpus` names a non-empty CPU set and the application
  initializes
- **THEN** the logger writer, metrics harvester, tracing worker, and signal
  watcher threads each run with that affinity

#### Scenario: The run thread is unaffected

- **WHEN** `background_cpus` names a non-empty CPU set and the application
  initializes
- **THEN** the caller's `run` thread keeps its inherited placement

#### Scenario: Empty pool requests no placement

- **WHEN** `background_cpus` is empty
- **THEN** every background thread keeps inherited placement and no affinity call
  is requested for them

#### Scenario: Background threads stay on the time-sharing scheduler

- **WHEN** `background_cpus` names a CPU set and the application initializes
- **THEN** the background threads apply affinity without changing their scheduler
  policy or priority
