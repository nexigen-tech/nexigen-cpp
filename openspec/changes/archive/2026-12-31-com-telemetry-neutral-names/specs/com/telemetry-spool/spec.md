# Spec Delta

## MODIFIED Requirements

### Requirement: Optional wait-free capture tap for telemetry sinks

`ComLogger` and `ComMetricSink` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. The tap SHALL offer frames to the spool without allocating, locking, formatting, or virtual dispatch, and a null tap SHALL preserve existing behavior unchanged.

#### Scenario: Tapped frame is offered with its stamped header

- **WHEN** a logger or metric sink worker publishes a frame while the spool is buffering
- **THEN** the spool receives the exact frame bytes and the stamped `TransportHeader` before or alongside live publication

#### Scenario: Live mode skips spool I/O

- **WHEN** the spool is in live mode with a fresh recorder heartbeat
- **THEN** the tap returns without writing to the spool and the frame is published live as before

#### Scenario: Null tap keeps existing path

- **WHEN** a logger or metric sink is created without a spool tap
- **THEN** initialization, publication, and flush behave as before with no spool file created

#### Scenario: Tap capacity stays fixed

- **WHEN** the tap is invoked from the logger or metric sink worker under an armed allocation trap
- **THEN** no heap allocation, lock, or dynamic container growth occurs
