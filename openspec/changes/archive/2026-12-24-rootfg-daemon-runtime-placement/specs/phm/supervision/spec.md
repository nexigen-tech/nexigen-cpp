# Spec Delta

## MODIFIED Requirements

### Requirement: Core isolation

The daemon's monitoring thread SHALL follow `main_thread`: it SHALL pin itself to the configured `main_thread.cpus` CPU set when non-empty and otherwise keep its inherited affinity, and SHALL apply the configured `main_thread` policy and priority. The default SHALL remain `SCHED_FIFO` at priority 80 with `best_effort` mode, configurable to `other`, `fifo`, or `rr` with valid priorities so no other process competes for its execution.

#### Scenario: Daemon pins to the service core

- **WHEN** the daemon starts with a configured `main_thread` core mask and priority
- **THEN** its monitoring thread's affinity and scheduler class match the configured `main_thread`

#### Scenario: Daemon follows a configurable policy

- **WHEN** `main_thread` selects `rr` or `other` with a valid priority
- **THEN** the monitoring thread applies that scheduler policy and priority

#### Scenario: Required main-thread failure aborts startup

- **WHEN** `main_thread` has `mode: required` and any requested placement attribute cannot be applied
- **THEN** the daemon fails startup and never publishes readiness
