# Spec Delta

## MODIFIED Requirements

### Requirement: A violation is reported as a metric and a log

The execution manager SHALL expose a monotonic per-group counter of cumulative throttled
time and emit one log record naming the group on transition to throttled. While
throttled, the counter SHALL grow but no further log SHALL be emitted until it stops
throttling and throttles again. Shipped COM executables SHALL install a metrics
transport publishing the counter on the run-scoped stream; without a transport factory
the counter SHALL stay in the meter registry and batches MAY be discarded.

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
