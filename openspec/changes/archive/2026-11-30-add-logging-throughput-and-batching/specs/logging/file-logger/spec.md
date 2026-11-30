# Spec Delta

## MODIFIED Requirements

### Requirement: Asynchronous wait-free JSON-lines file output

`FileLogger` SHALL accept records through the shared hot-path pipeline (an array of per-thread `SpscRingBuffer` shards of `LogRecord` plus a background writer thread that renders deferred formats), SHALL satisfy `concepts::Logger`, and SHALL append each drained record as one line of JSON to a log file under a configured directory. Ring storage, path buffers, formatting scratch and the batch buffer are fully allocated at construction/initialization.

The writer MAY combine multiple complete newline-terminated lines into one write attempt; it SHALL drain the pending batch on the batch-end hook, when the buffer fills, before hour/size rotation, and on `flush()`/`stop()`. A line SHALL never be split across a batch boundary or written partially.

#### Scenario: Accepted records land in the file

- **WHEN** records enqueued from one or more threads are flushed
- **THEN** the output contains one JSON line per accepted record, each ending with a newline, ordered FIFO within each producing thread

#### Scenario: Producer is never exposed to disk behavior

- **WHEN** the writer thread is stalled mid-`write` or mid-rotation while producers keep logging
- **THEN** producer calls still complete in bounded time (drops counted, not returned) and never block, spin, yield, sleep, or lock

#### Scenario: Batched write keeps every line complete

- **WHEN** several records are appended to one batch before a write
- **THEN** every line remains a complete JSON object ending in a newline, and the batch contains no partial line

### Requirement: Flush synchronizes the file

`FileLogger::flush()` SHALL request the writer to drain the ring, flush any pending batch, and `fsync` the active descriptor, waiting for completion before returning OK or an error status; as a control-plane call it sits outside the never-block guarantee that binds `log` and the convenience methods. A line skipped for scratch overflow, or a failed period-open or size-segment open since the previous `flush()`, SHALL make this `flush()` return `ErrorCode::SystemError`; that report SHALL clear the pending failure for the next call.

#### Scenario: Flushed data is durable

- **WHEN** records are enqueued and `flush()` returns OK
- **THEN** all previously accepted records are written to the file and synced

#### Scenario: Flush drains the pending batch

- **WHEN** records are still in the batch buffer when `flush()` is called
- **THEN** the batch is written and `fsync`ed before the call returns

#### Scenario: Flush surfaces write failure

- **WHEN** the underlying file/device fails while draining after `flush()` was requested
- **THEN** `flush()` returns a failure `Status` carrying `ErrorCode::SystemError`

#### Scenario: Flush surfaces a skipped line

- **WHEN** a record was skipped because its JSON line exceeded the fixed scratch and no later failure occurs
- **THEN** the next `flush()` returns `ErrorCode::SystemError` and the following flush returns OK

#### Scenario: Flush surfaces a rotation open failure

- **WHEN** a period open or size-segment open fails while the previous descriptor remains usable
- **THEN** the line is still written to the live descriptor, the failure is latched, and the next `flush()` returns `ErrorCode::SystemError`
