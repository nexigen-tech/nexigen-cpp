# Spec Delta

## MODIFIED Requirements

### Requirement: Composite log mirror is suspended across fork

Before every `fork`, the suite supervisor SHALL suspend both the durable `FileLogger` and the live `ComLogger` mirror, stopping and joining their workers and releasing transport handles without losing accepted records. In the parent it SHALL recreate/resume both workers with the original configuration; no logger worker thread SHALL be inherited by a child.

#### Scenario: Restart suspends both mirror workers

- **WHEN** the supervisor restarts an application or the whole suite while the mirror is active
- **THEN** both logger workers are stopped and joined and the transport handles are released before `fork`, and both workers are active again in the parent afterwards

#### Scenario: Accepted records survive suspension

- **WHEN** records are accepted before suspension and then the supervisor forks
- **THEN** those records are durable in `execution_manager.jsonl` and, when replay/live is active, handled without loss by the mirror lifecycle

#### Scenario: Child inherits no logger thread

- **WHEN** a restarted child process starts
- **THEN** it has no inherited logger worker or transport handle from the parent
