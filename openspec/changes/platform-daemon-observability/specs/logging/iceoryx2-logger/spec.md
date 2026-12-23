# Spec Delta

## ADDED Requirements

### Requirement: Iceoryx2 logger supports an optional telemetry spool tap

`Iceoryx2Logger` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. For each rendered `LogFrame`, the worker SHALL offer the frame and stamped `TransportHeader` to the tap alongside live publication without allocating, locking, formatting, or virtual dispatch; a null tap preserves behavior. The logger SHALL publish a stored raw frame with its stored header for replay, notifying at most once per chunk.

#### Scenario: Frame is offered to the tap

- **WHEN** a logger with a tap publishes a record while the spool is buffering
- **THEN** the tap receives the exact `LogFrame` bytes and the `TransportHeader` carrying the frame's `publisher_id` and `sequence`

#### Scenario: Replay republishes the stored frame and header

- **WHEN** the spool asks the logger to replay a stored log record
- **THEN** the logger publishes the raw frame on its configured log service with the stored `TransportHeader` unchanged and notifies subscribers at most once per chunk

#### Scenario: Null tap preserves live behavior

- **WHEN** `Iceoryx2Logger` is initialized without a tap
- **THEN** its frames, drop accounting, anti-spam behavior, and flush diagnostics are unchanged

#### Scenario: Tap path is allocation-free and non-blocking

- **WHEN** the worker offers a frame to a full or unavailable spool under an armed allocation trap
- **THEN** no allocation, lock, or blocking I/O occurs and live publication/loss accounting continues

#### Scenario: Logger diagnostics remain unchanged

- **WHEN** `to_string()` and `std::format("{}", logger)` are evaluated with or without a tap
- **THEN** they render the same logger state fields as before
