# Spec Delta

## MODIFIED Requirements

### Requirement: Meter counters for accepted and dropped records

`ConsoleLogger`, `FileLogger`, and `Iceoryx2Logger` SHALL take the meter as
their last template parameter, defaulted to `core::NullMeter`, and create
`ConcurrencyPolicy::MultiThreaded` counters for `accepted`, for each drop cause
(`dropped.rate_limited`, `dropped.buffer_full`, `dropped.slot_exhausted`), and
for each suppression cause (`suppressed_repeat_total`, `suppressed_rate_total`).
A logger has many producer threads and every counter is recorded from all of
them, so a single-threaded cell is not a valid implementation. The existing
`dropped()` snapshot SHALL remain unchanged (suppression totals are exposed only
through the meter). When a meter is supplied, failure to create any counter
SHALL fail the logger `initialize`/`bind_meter` call with that provider error
instead of starting or continuing with a partially instrumented logger. A
`NullMeter` logger SHALL contain no counter code.

#### Scenario: Accepted record increments the counter

- **WHEN** a record is accepted into the producer shard
- **THEN** `accepted` advances by one

#### Scenario: Each drop cause has its own counter

- **WHEN** a record is dropped by the throttle, by a full shard, or by slot
  exhaustion
- **THEN** only the matching `dropped.*` counter advances

#### Scenario: Suppression causes have their own counters

- **WHEN** records are suppressed by repeat suppression or by the token bucket
- **THEN** `suppressed_repeat_total` and `suppressed_rate_total` advance for
  their own cause and the drop counters do not

#### Scenario: Snapshot and counters agree

- **WHEN** a test drops a known number of records per cause
- **THEN** the cumulative drop counters and the `dropped()` snapshot report the
  same totals

#### Scenario: Multi-threaded producers count without a race

- **WHEN** several producer threads record through one logger with a meter
- **THEN** the counters use multi-threaded storage, ThreadSanitizer reports no
  data race, and the aggregate equals the number of recorded events

#### Scenario: Counter creation failure fails initialization

- **WHEN** the supplied meter cannot create one of the required counters
- **THEN** logger initialization returns the provider error and the worker does
  not start

#### Scenario: Null meter removes counter code

- **WHEN** a logger is instantiated without an explicit meter
- **THEN** it uses `core::NullMeter` and the counter code compiles away
