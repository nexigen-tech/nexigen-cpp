# Spec Delta

## MODIFIED Requirements

### Requirement: Flush synchronizes the file

`FileLogger::flush()` SHALL request the writer to deliver every record accepted
before the barrier, using the bounded flush target rather than waiting for a
continuously refilled ring to become empty, flush any pending batch, and `fsync`
the active descriptor, waiting for completion before returning OK or an error
status; as a control-plane call it sits outside the never-block guarantee that
binds `log` and the convenience methods. A line skipped for scratch overflow, or
a failed period-open or size-segment open since the previous `flush()`, SHALL
make this `flush()` return `ErrorCode::SystemError`; that report SHALL clear the
pending failure for the next call. Concurrent callers SHALL each receive the
status of their own barrier.

#### Scenario: Flushed data is durable

- **WHEN** records are enqueued and `flush()` returns OK
- **THEN** all previously accepted records are written to the file and synced

#### Scenario: Flush drains the pending batch

- **WHEN** records are still in the batch buffer when `flush()` is called
- **THEN** the batch is written and `fsync`ed before the call returns

#### Scenario: Flush surfaces write failure

- **WHEN** the underlying file/device fails while draining after `flush()` was
  requested
- **THEN** `flush()` returns a failure `Status` carrying `ErrorCode::SystemError`

#### Scenario: Flush surfaces a skipped line

- **WHEN** a record was skipped because its JSON line exceeded the fixed scratch
  and no later failure occurs
- **THEN** the next `flush()` returns `ErrorCode::SystemError` and the following
  flush returns OK

#### Scenario: Flush surfaces a rotation open failure

- **WHEN** a period open or size-segment open fails while the previous descriptor
  remains usable
- **THEN** the line is still written to the live descriptor, the failure is
  latched, and the next `flush()` returns `ErrorCode::SystemError`

#### Scenario: Continuous production does not extend the barrier

- **WHEN** a producer keeps enqueueing records while `flush()` is in progress
- **THEN** the records accepted before the barrier are written and synced before
  the call returns, and records accepted afterwards remain for the next flush
