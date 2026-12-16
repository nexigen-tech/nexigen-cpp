# Spec Delta

## ADDED Requirements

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
