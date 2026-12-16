# exec/execution-time-supervision Specification

## Purpose

The execution manager detects when a budgeted application is throttled by its CPU quota and reports the execution-time budget violation as a metric and a log.

## Requirements

### Requirement: Throttling is detected from the group cgroup

The execution manager SHALL periodically read `cpu.stat` for every budgeted
resource group (a group with a non-zero `cpu_quota_us`) and SHALL detect when the
throttled counters `nr_throttled` or `throttled_usec` advance between samples. A
group without a CPU budget SHALL be skipped.

#### Scenario: A throttled budgeted group is detected

- **WHEN** a budgeted group's `throttled_usec` advances between two supervisor
  ticks
- **THEN** the execution manager records an execution-time budget violation for
  that group

#### Scenario: A non-budgeted group is not read

- **WHEN** a resource group declares no CPU quota
- **THEN** the execution manager does not read its `cpu.stat`

#### Scenario: Startup throttling is counted from the initial baseline

- **WHEN** the first supervisor tick follows application launch
- **THEN** the advance since the initialization baseline is recorded, so
  throttling during startup is not discarded

### Requirement: A violation is reported as a metric and a log

The execution manager SHALL expose a monotonic per-group counter of cumulative
throttled time, and SHALL emit one log record on the transition from not
throttled to throttled, naming the group. While a group remains throttled, the
counter SHALL grow but no further log SHALL be emitted until the group stops
throttling and throttles again. The shipped COM-enabled executables SHALL
install a metrics transport that publishes the counter on the run-scoped metrics
stream; a build without a transport factory SHALL keep the counter in the meter
registry and MAY discard transport batches.

#### Scenario: Entering throttling logs once

- **WHEN** a budgeted group transitions from not throttled to throttled
- **THEN** exactly one log record is emitted for that transition

#### Scenario: Sustained throttling does not flood the log

- **WHEN** a group remains throttled across several ticks
- **THEN** the counter keeps growing but no additional log record is emitted

#### Scenario: Recovery re-arms the edge

- **WHEN** a group stops throttling and later throttles again
- **THEN** a new log record is emitted for the second transition

#### Scenario: The counter is published on the supervisor tick

- **WHEN** a transport sink is active and a budgeted group's counter changes
- **THEN** one harvested batch carrying the counter is delivered on the
  supervisor tick

### Requirement: Detection is cold path only

Throttling detection SHALL run only on the supervisor tick, with one
initialization baseline read before the first tick that primes the previous
counters and reports no violation. It SHALL NOT allocate or block on any
application producer or worker hot path.

#### Scenario: Sampling runs only on the supervisor tick

- **WHEN** an application runs its own hot path
- **THEN** no `cpu.stat` read or throttling check executes on that hot path

#### Scenario: Initialization primes the baseline without reporting a violation

- **WHEN** the suite supervisor initializes before the first tick
- **THEN** it reads `cpu.stat` once for each budgeted group, stores the counters
  as the baseline, and emits neither a violation nor a metric batch

### Requirement: Supervisor tick latency is reported as a p99.9 histogram

`nexigen_exec_supervision` SHALL register `exec.supervisor.tick_jitter_us` as a cumulative
readable multi-threaded `ExplicitBucketHistogram` (unit `us`) on meter `exec`/`1.0.0` before
transport open. Each tick records its service duration without allocation, formatting, locks
or virtual dispatch; failure fails startup naming the instrument, and `com`/`logging` add no
duplicate.

#### Scenario: Tick snapshots expose p99.9

- **WHEN** the suite supervisor has recorded supervisor ticks on the `exec` meter
- **THEN** a snapshot of `exec.supervisor.tick_jitter_us` carries count, bounds and the
  p50/p90/p99/p99.9 percentiles with unit `us`

#### Scenario: Recording is wait-free and allocation-free

- **WHEN** the supervisor tick records the tick duration with the allocation trap armed
- **THEN** no allocation, formatting, lock or virtual dispatch occurs on the tick path

#### Scenario: Duplicate or failed registration fails startup

- **WHEN** the histogram cannot be registered or the name is already present on the meter
- **THEN** suite startup fails naming `exec.supervisor.tick_jitter_us` before the control
  transport opens and no partially instrumented supervisor runs

#### Scenario: The benchmark harness does not duplicate the metric

- **WHEN** the opt-in `nexigen-latency` benchmark drives `supervisor_tick`
- **THEN** its minimal suite registers no `exec.supervisor.tick_jitter_us` instrument, the
  benchmark remains allocation-free and production targets carry no benchmark-specific hook
