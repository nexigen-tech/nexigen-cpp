# videoview/viewer Specification

## Purpose

Lets operators discover named video streams and watch one stream at a time,
live or replayed from a recorded session, through a single shared stream list.

## Requirements

### Requirement: Named stream list

The viewer SHALL present a single stream list that names every available video
stream. In Live mode the list SHALL contain streams discovered from the run's
schema channel; in Replay mode it SHALL contain the video datasets of the opened
session. Each entry SHALL show stream metadata only — name, codec, dimensions,
and status — and SHALL NOT decode frames to build the list.

#### Scenario: Live list names discovered streams
- **WHEN** the viewer is in Live mode and a producer announces `up_right_front_cam`
- **THEN** the list contains an entry named `up_right_front_cam` with its codec and dimensions

#### Scenario: Replay list names recorded streams
- **WHEN** the viewer opens a session with two video datasets in Replay mode
- **THEN** the list contains both recorded stream names without decoding any frame

#### Scenario: List does not decode
- **WHEN** the list is built for a stream with multi-gigabyte video
- **THEN** no frame payload is read or decoded

### Requirement: Streams disappear when stale

A live stream SHALL be removed from the list when its schema announcements stop
for longer than the configured TTL, so a stopped producer does not leave a
permanent phantom entry. An offline stream SHALL remain for the lifetime of the
opened session.

#### Scenario: Stale live stream is dropped
- **WHEN** a live producer stops announcing for longer than the TTL
- **THEN** its entry disappears from the list

#### Scenario: Offline entry persists
- **WHEN** a session remains open
- **THEN** its recorded stream entries stay in the list

### Requirement: Single active stream

The viewer SHALL display at most one active video stream at a time. Selecting a
list entry SHALL make that stream the active one and SHALL release the previous
active stream's resources. The selection SHALL be addressable by stream name.

#### Scenario: Selecting a stream activates it
- **WHEN** the operator selects `up_right_front_cam` from the list
- **THEN** the viewer subscribes to that stream by name and displays its frames

#### Scenario: Switching releases the old stream
- **WHEN** the operator selects a different stream while one is active
- **THEN** the viewer releases the previous subscription and displays only the new one

### Requirement: Live and Replay modes share one list

The viewer SHALL provide a Live mode and a Replay mode that use the same stream
list component. Entering Replay mode SHALL require an opened session; leaving it
SHALL return the list to live discovery.

#### Scenario: Mode switch reuses the list
- **WHEN** the operator switches from Live to Replay after opening a session
- **THEN** the same list pane shows the session's streams instead of live ones

#### Scenario: Replay without a session is refused
- **WHEN** the operator enters Replay mode without a session
- **THEN** the viewer reports that a session must be opened first and stays in Live mode

### Requirement: Single-video display

The active stream SHALL be rendered aspect-fit into the video pane, preserving
its aspect ratio and leaving unused space blank. The display SHALL show a clear
placeholder when no stream is active.

#### Scenario: Frame is aspect-fit
- **WHEN** a 1920x1080 frame is displayed in a non-matching pane
- **THEN** it is letterboxed or pillarboxed without distortion

#### Scenario: No active stream shows a placeholder
- **WHEN** no stream is selected
- **THEN** the video pane shows a placeholder instead of stale frames

### Requirement: Replay transport controls

In Replay mode the viewer SHALL provide play, pause, single-frame step, and
position scrubbing over the recorded frame timeline, driven by the frames'
capture time.

#### Scenario: Pause holds the current frame
- **WHEN** the operator pauses replay
- **THEN** the displayed frame stops advancing while the list stays interactive

#### Scenario: Step advances one frame
- **WHEN** the operator steps forward while paused
- **THEN** the next recorded frame is displayed

#### Scenario: Scrub seeks the timeline
- **WHEN** the operator scrubs to a position
- **THEN** the viewer displays the frame nearest that capture time

### Requirement: Viewer state serialization

The viewer's persisted state (selected stream, mode, and layout) SHALL provide
`to_string`, `std::formatter`, and non-throwing `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`, and hostile JSON SHALL leave the target unchanged.

#### Scenario: State round-trips
- **WHEN** a populated viewer state passes through `to_json` then `from_json`
- **THEN** mode, selected stream name, and layout survive unchanged

#### Scenario: Hostile state JSON is ignored
- **WHEN** `from_json` receives an array or wrong-typed field
- **THEN** the target keeps its previous values and no exception escapes
