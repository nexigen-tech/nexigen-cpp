# videoview/capture Specification

## Purpose

Captures live frames from the selected named video stream over nexigen::com
with bounded, latest-frame-wins delivery to the decoder.

## Requirements

### Requirement: Subscribe by stream name

Live capture SHALL open a variable-size subscriber on the selected stream's
`Nexigen/<run_id>/Video/<stream_name>` service, using the announced
`nexigen.recorder.VideoFrame` payload type and the announced configuration for
the current `config_epoch`.

#### Scenario: Subscription uses the announced stream
- **WHEN** a stream is selected in Live mode
- **THEN** capture opens the matching `Video/<stream_name>` service with the announced payload type

#### Scenario: Config epoch changes are observed
- **WHEN** the producer announces a new `config_epoch` for the selected stream
- **THEN** capture adopts the new dimensions and codec for subsequent frames

### Requirement: Latest-frame-wins bounded hand-off

Capture SHALL hand frames to the decoder through a pre-allocated single-producer,
single-consumer queue that drops the oldest frame on overflow, so a slow decoder
never blocks the transport thread and the newest frame is always preferred.

#### Scenario: Overflow drops oldest
- **WHEN** the decoder is slower than the source and the queue fills
- **THEN** the oldest queued frame is dropped and the newest is retained

#### Scenario: Hand-off does not allocate
- **WHEN** a frame is handed off on the capture path
- **THEN** no heap allocation occurs

### Requirement: Capture failure is visible

A transport error or an unsupported payload SHALL be counted and surfaced in the
viewer status without tearing down the view; capture SHALL keep retrying.

#### Scenario: Transport error is counted
- **WHEN** a frame receive fails
- **THEN** the error is counted, shown in status, and capture resumes

#### Scenario: Malformed sample is rejected
- **WHEN** a sample is shorter than the video header or its length disagrees
- **THEN** it is rejected without decoding and counted

### Requirement: Capture statistics serialization

The capture statistics vocabulary SHALL provide `to_string`, `std::formatter`,
and non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`.

#### Scenario: Statistics round-trip
- **WHEN** populated capture statistics pass through `to_json` then `from_json`
- **THEN** received, dropped, and error counts survive unchanged

#### Scenario: Hostile statistics JSON is ignored
- **WHEN** `from_json` receives wrong-typed fields
- **THEN** the target keeps its previous values and no exception escapes
