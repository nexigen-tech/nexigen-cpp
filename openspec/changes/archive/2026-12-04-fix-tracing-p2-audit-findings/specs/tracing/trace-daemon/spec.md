# Spec Delta

## MODIFIED Requirements

### Requirement: Snapshot retention is bounded

The daemon SHALL create the dump directory when missing, name snapshots `incident_trace_<UTC>.nxtr` with a sortable UTC stamp, and retain at most `max_dump_files` files, deleting the oldest. It SHALL reject an absolute dump path containing a parent-directory (`..`) component before creating anything. Collision suffixes SHALL be ordered numerically, so `-2` is older than `-10`. A failed write SHALL leave no partial file, SHALL not terminate the daemon, and SHALL be counted in diagnostics.

#### Scenario: Old snapshots are pruned

- **WHEN** a new snapshot would exceed `max_dump_files`
- **THEN** the oldest snapshot is deleted and exactly the configured number remain

#### Scenario: Collision suffixes sort numerically

- **WHEN** snapshots share a UTC stamp and use collision suffixes `-2` and `-10`, with `max_dump_files` set to one
- **THEN** `-2` is removed and `-10` is retained

#### Scenario: Parent traversal is rejected

- **WHEN** the configured dump path contains a `..` component
- **THEN** directory creation fails with `InvalidArgument` and no directory is created

#### Scenario: A failed write is contained

- **WHEN** the dump directory is not writable or the write fails midway
- **THEN** no partial snapshot remains, the daemon keeps draining, and the failure is visible in its diagnostics

### Requirement: Lifecycle and steady-state I/O

The daemon SHALL report `Running` through the application state reporter after its ports are open, apply the configured thread affinity, attempt `mlockall` best-effort without failing startup, and exit cleanly on `SIGTERM` or `SIGINT` without writing a snapshot. If a later startup step fails after memory locking succeeded, the session SHALL release that lock during rollback. In steady state it SHALL perform no disk I/O.

#### Scenario: Readiness is reported after initialization

- **WHEN** the daemon finishes opening its subscriber, listener, and ring
- **THEN** a `Running` notification appears on its application state channel before the drain loop starts

#### Scenario: Graceful stop does not write a snapshot

- **WHEN** the daemon receives `SIGTERM`
- **THEN** it exits with code 0 and the dump directory contains no new snapshot

#### Scenario: Memory locking failure is non-fatal

- **WHEN** `mlockall` is denied by the environment
- **THEN** startup continues and the failure is reported on stderr

#### Scenario: Startup failure releases a successful memory lock

- **WHEN** `mlockall` succeeds and a later startup step fails
- **THEN** rollback releases the lock and the session reports not started

### Requirement: Trace daemon configuration

`TraceDaemonConfig` SHALL carry the span and recovery service names, recovery event name, subscriber depth, drain interval, ring capacity in records, dump directory, maximum dump count, recovery-trigger flag, application name, published time-base segment name, and background thread specification. It SHALL reject empty service/recovery/event names or names longer than 255 bytes, an out-of-range interval, non-positive ring capacity, a relative dump directory, a zero dump limit, or an empty, relative, or over-255-byte time-base segment name.

#### Scenario: Invalid configuration is rejected before startup

- **WHEN** any required name is empty or a service/recovery/event name exceeds 255 bytes, the interval is out of range, the ring capacity is zero, the directory is relative, the dump limit is zero, or the time-base segment name is empty or relative
- **THEN** validation fails before any port, thread, or directory is created

#### Scenario: Valid configuration passes validation

- **WHEN** the defaults are validated
- **THEN** the result is success and every name, interval, capacity, and directory satisfies its bound
