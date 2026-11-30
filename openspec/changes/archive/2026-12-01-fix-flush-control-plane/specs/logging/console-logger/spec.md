# Spec Delta

## MODIFIED Requirements

### Requirement: Flush drains asynchronously-accepted records

`flush()` on a `ConsoleLogger` SHALL request completion of writer work and wait
until every record accepted before the barrier is written and both streams are
synchronized before returning OK; it SHALL NOT wait for records accepted after
the barrier. `flush` is a control-plane call (teardown/checkpoint), explicitly
outside the never-block hot-path guarantee that binds `log` and the convenience
methods. A write failure recorded since the previous `flush()` SHALL make this
`flush()` return `ErrorCode::SystemError` and SHALL be cleared by that report; a
closed stdout/stderr SHALL NOT terminate the process. Concurrent callers SHALL
each receive the status of their own barrier.

#### Scenario: Flush returns after the last record is visible

- **WHEN** records are enqueued and `flush()` is called
- **THEN** every previously accepted record has been written to its stream when `flush` returns

#### Scenario: Flush on an idle logger succeeds immediately

- **WHEN** `flush()` is called with an empty ring
- **THEN** it returns OK without error

#### Scenario: Destruction does not lose accepted records

- **WHEN** a `ConsoleLogger` is destroyed with records still pending
- **THEN** the worker drains what fits, joins, and no accepted-and-not-yet-written record is silently discarded without trace

#### Scenario: A write failure is reported by the next flush

- **WHEN** the console stream is closed and the worker's write fails
- **THEN** the next `flush()` returns `SystemError`, no record blocks the
  producer, and the process keeps running

#### Scenario: The failure report is cleared

- **WHEN** a `flush()` reported a write failure and no later write fails
- **THEN** the following `flush()` returns OK

#### Scenario: Continuous production does not extend the barrier

- **WHEN** a producer keeps enqueueing records while `flush()` is in progress
- **THEN** the records accepted before the barrier are written before the call
  returns, and records accepted afterwards remain for the next flush
