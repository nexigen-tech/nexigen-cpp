# Spec Delta

## MODIFIED Requirements

### Requirement: Memory locking

When `lock_memory` is enabled (default `true`), the SM SHALL call `mlockall(MCL_CURRENT | MCL_FUTURE)` at initialization to pin its pages in RAM, and SHALL perform no heap allocation in the arbitration loop after initialization. When `lock_memory` is `false`, the SM SHALL skip the call and report `mlock_applied=false`; a failed call SHALL be a non-fatal `event=mlockall_failed` warning.

#### Scenario: Pages are locked, loop is allocation-free

- **WHEN** initialization completes with `lock_memory` enabled
- **THEN** the SM's pages are locked in RAM and the arbitration cycle allocates nothing

#### Scenario: Disabled memory locking skips mlockall

- **WHEN** the manifest sets `lock_memory: false`
- **THEN** no `mlockall` call is made and startup continues without a lock failure warning

### Requirement: Thread affinity

The arbitration thread SHALL follow `main_thread`: pin to `main_thread.cpus` when non-empty and otherwise keep inherited affinity. Infrastructure flusher, telemetry, and audit threads SHALL follow the effective background placement (`audit_thread` over `bg_thread`, then `bg_thread.cpus`, exported `NEXIGEN_BACKGROUND_CPUS`, or inherited baseline excluding `main_thread.cpus`), so application computation cannot delay a `SafeState` switch and workers never inherit the RT core unintentionally.

#### Scenario: Threads pin to their cores

- **WHEN** the SM starts with `main_thread.cpus` and a background CPU pool configured
- **THEN** the arbitration thread's affinity equals the `main_thread` CPU set and the flusher and audit threads' affinity equals the resolved background pool

#### Scenario: Inherited main affinity is preserved

- **WHEN** `main_thread.cpus` is empty and no legacy RT mask is configured
- **THEN** the arbitration thread keeps its inherited process affinity

#### Scenario: Workers do not inherit the RT core

- **WHEN** the SM starts with `main_thread.cpus` naming a core and no explicit background pool
- **THEN** worker placement excludes `main_thread.cpus` and the arbitration thread does not move the already-started workers

### Requirement: Scheduler priorities

The arbitration thread SHALL apply `main_thread` policy and priority: by default `SCHED_FIFO` at priority 85 with `best_effort` mode, configurable to `other`, `fifo`, or `rr` with valid priorities (0 for `other`, 1..99 for real-time) and `best_effort` or `required`. Infrastructure flusher and audit threads SHALL run under `SCHED_OTHER` at priority 0 by default through the resolved background spec.

#### Scenario: Arbitration thread runs FIFO

- **WHEN** the SM starts with the default or configured FIFO `main_thread`
- **THEN** the arbitration thread's scheduler is `SCHED_FIFO` with the configured priority (default 85), and the flusher threads run under `SCHED_OTHER` priority 0 unless a background policy is explicitly configured

#### Scenario: Main-thread policy and priority are configurable

- **WHEN** `main_thread` selects `rr` or `other` with a valid priority
- **THEN** the arbitration thread applies that policy and priority while flusher threads keep their background placement
