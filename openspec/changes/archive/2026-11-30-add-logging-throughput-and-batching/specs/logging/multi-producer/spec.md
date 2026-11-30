# Spec Delta

## MODIFIED Requirements

### Requirement: Consumer sink contract

The asynchronous logger's consumer sink SHALL satisfy `core::concepts::LifecycleSink<Sink,
Record>`, delivering each drained record through `on_event(const Record&) noexcept`, flushing
through `flush() noexcept -> core::Status`, and using `start`/`stop` for its lifecycle. The
previous duck-typed `handle`/`synchronize` names SHALL NOT remain.

The worker SHALL inspect the `Status` returned by `on_event`. The first non-OK status since the
preceding flush SHALL be remembered; the next `flush()` SHALL return that error and clear it. The
worker SHALL keep draining subsequent records after an event failure. If the subsequent
`Sink::flush()` also fails, the earlier event failure wins.

A sink MAY additionally expose `on_batch_end() noexcept`; the worker SHALL invoke it after every
non-empty bounded batch and after the shutdown drain. Sinks without the hook and the record
surface are unchanged.

#### Scenario: Sink is checked at compile time

- **WHEN** a logger is instantiated with a consumer sink
- **THEN** the sink is constrained by `core::concepts::LifecycleSink` and a missing member fails the
  build

#### Scenario: Delivery uses on_event

- **WHEN** the worker drains a record
- **THEN** it invokes `on_event(record)` and never `handle`

#### Scenario: Flush uses the shared name

- **WHEN** a flush barrier completes
- **THEN** the worker invokes `flush()` and surfaces its `core::Status`

#### Scenario: Start and stop are part of the contract

- **WHEN** a sink owns setup or teardown
- **THEN** the worker calls `start()` before the first record and `stop()` after the final drain

#### Scenario: Sink event failure is surfaced by the next flush

- **WHEN** `on_event()` returns a non-OK status for a drained record and a flush barrier follows
- **THEN** the flush returns that error, no later successful event masks it, and the failure is
  reported once

#### Scenario: Failure report is cleared and draining continues

- **WHEN** a flush reports an event failure and the sink accepts later records without a new
  failure
- **THEN** the next flush returns OK, and the later records were still delivered to the sink

#### Scenario: Batch-aware sink receives the batch boundary

- **WHEN** a sink exposes `on_batch_end()` and the worker drains a non-empty bounded batch
- **THEN** the hook is called once after the batch, and again after the final shutdown drain
