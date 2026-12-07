# videoview/resources Specification

## Purpose

Keeps the viewer within a fixed memory and CPU budget while defaulting to 1080p
input, and throttles rendering when the host is under pressure.

## Requirements

### Requirement: Fixed memory budget

The viewer SHALL keep all frame buffers pre-allocated and bounded by a
configured `max_memory_mb`. The default budget SHALL accommodate one active
1080p stream (a double-buffered RGB target plus one incoming raw frame) without
exceeding it.

#### Scenario: Budget bounds buffers
- **WHEN** the viewer starts with the default budget
- **THEN** its frame buffers fit within `max_memory_mb`

#### Scenario: Larger frames are rejected explicitly
- **WHEN** a frame's dimensions would exceed the allocated buffers
- **THEN** the viewer reports the frame as too large instead of allocating on the hot path

### Requirement: ECO throttling

The viewer SHALL sample process CPU and incoming frame rate and SHALL enter an
ECO mode that renders at a reduced frame rate when a configured limit is
exceeded, returning to the normal rate with hysteresis when pressure drops.

#### Scenario: High CPU enters ECO
- **WHEN** process CPU stays above the limit across the configured windows
- **THEN** the viewer renders at the reduced rate

#### Scenario: Pressure drop exits ECO
- **WHEN** CPU falls below the exit threshold for the configured windows
- **THEN** the viewer returns to the normal rate

### Requirement: Drop accounting

The viewer SHALL count frames dropped by the bounded hand-off and decode skips
and SHALL expose the counts in its status, so a slow consumer is visible rather
than silent.

#### Scenario: Drops are visible
- **WHEN** frames are dropped under load
- **THEN** the drop count appears in the status and keeps increasing

#### Scenario: Steady state reports zero drops
- **WHEN** the viewer keeps up with the source
- **THEN** the drop count stays at zero

### Requirement: Resource settings serialization

The resource settings (memory budget, CPU limit, reduced frame rate) SHALL
provide `to_string`, `std::formatter`, and non-throwing `to_json`/`from_json`
under `JSON_NOEXCEPTION=1`.

#### Scenario: Resource settings round-trip
- **WHEN** resource settings pass through `to_json` then `from_json`
- **THEN** budget, CPU limit, and reduced rate survive unchanged
