# Spec Delta

## MODIFIED Requirements

### Requirement: Flush drains asynchronously-accepted records

`flush()` on a `ConsoleLogger` SHALL request completion of writer work and wait
until the ring is empty and both streams are synchronized before returning OK;
`flush` is a control-plane call (teardown/checkpoint), explicitly outside the
never-block hot-path guarantee that binds `log` and the convenience methods. A
write failure recorded since the previous `flush()` SHALL make this `flush()`
return `ErrorCode::SystemError` and SHALL be cleared by that report; a closed
stdout/stderr SHALL NOT terminate the process.

#### Scenario: Flush returns after the last record is visible

- **WHEN** records are enqueued and `flush()` is called
- **THEN** every previously accepted record has been written to its stream when
  `flush` returns

#### Scenario: Flush on an idle logger succeeds immediately

- **WHEN** `flush()` is called with an empty ring
- **THEN** it returns OK without error

#### Scenario: Destruction does not lose accepted records

- **WHEN** a `ConsoleLogger` is destroyed with records still pending
- **THEN** the worker drains what fits, joins, and no accepted-and-not-yet-written
  record is silently discarded without trace

#### Scenario: A write failure is reported by the next flush

- **WHEN** the console stream is closed and the worker's write fails
- **THEN** the next `flush()` returns `SystemError`, no record blocks the
  producer, and the process keeps running

#### Scenario: The failure report is cleared

- **WHEN** a `flush()` reported a write failure and no later write fails
- **THEN** the following `flush()` returns OK
