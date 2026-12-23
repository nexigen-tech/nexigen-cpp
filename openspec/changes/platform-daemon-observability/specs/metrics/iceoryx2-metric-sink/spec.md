# Spec Delta

## ADDED Requirements

### Requirement: Iceoryx2 metric sink supports an optional telemetry spool tap

`Iceoryx2MetricSink` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. For each produced `MetricFrame`, the sink SHALL offer the frame and stamped `TransportHeader` to the tap alongside live publication without allocating, locking, formatting, or virtual dispatch; a null tap preserves behavior. The sink SHALL publish a stored raw frame with its stored header for replay, notifying at most once per chunk.

#### Scenario: Metric frame is offered to the tap

- **WHEN** a metric sink with a tap publishes a record while the spool is buffering
- **THEN** the tap receives the exact `MetricFrame` bytes and the `TransportHeader` carrying the frame's `publisher_id` and `sequence`

#### Scenario: Replay republishes the stored metric frame

- **WHEN** the spool asks the metric sink to replay a stored metric record
- **THEN** the sink publishes the raw frame on its configured metric service with the stored `TransportHeader` unchanged and notifies subscribers at most once per chunk

#### Scenario: Null tap preserves live behavior

- **WHEN** `Iceoryx2MetricSink` is created without a tap
- **THEN** frame packing, batch publication, out-of-samples drops, and diagnostics are unchanged

#### Scenario: Tap path is allocation-free and non-blocking

- **WHEN** `on_batch` runs with a full or unavailable spool under an armed allocation trap
- **THEN** no allocation, lock, or blocking I/O occurs and the batch publication/return status remains non-blocking

#### Scenario: Sink diagnostics remain unchanged

- **WHEN** `to_string()` and `std::format("{}", sink)` are evaluated with or without a tap
- **THEN** they render the same service, app identifier, PID, and started state as before
