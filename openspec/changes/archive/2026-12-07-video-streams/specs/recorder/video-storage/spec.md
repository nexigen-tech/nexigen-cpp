# Spec Delta

## MODIFIED Requirements

### Requirement: Video stream declarations

Before the first frame of a stream and after every `config_epoch` change, the recorder SHALL write a `VideoStreamConfig` carrying the stream name plus codec, bitstream format, width, height, timebase, and codec extradata. No frame of a new epoch SHALL precede its declaration.

#### Scenario: First frame is preceded by a declaration

- **WHEN** the first frame of a video stream is committed
- **THEN** `VideoStreamConfig` with that stream's name is already in `.nxrec` and readers can remux without parsing keyframes

#### Scenario: Encoder restart starts an epoch

- **WHEN** the encoder restarts or changes codec parameters, bitstream format, or extradata
- **THEN** a new declaration with a new `config_epoch` and the same stream name is written before the next frame

#### Scenario: Distinct streams are declared separately

- **WHEN** two named streams are recorded in one session
- **THEN** each stream has its own declarations carrying its own name

### Requirement: Run-scoped video capture

The recorder SHALL subscribe to the configured run's named video streams (`Nexigen/<run_id>/Video/<stream_name>`) and write each stream's received frames into `.nxvid` as 4 KiB-aligned frames, with the `VideoStreamConfig` (stream name, codec, bitstream format, dimensions, timebase, extradata) and `VideoFrameRef` (stream name, offset, size, sequence) records embedded so `nexigen-export` extracts each stream without external configuration. A video frame SHALL reach the recorder as a `com` event payload on its stream's service, announced with its schema. The source SHALL announce the stream configuration for each `config_epoch` on the schema channel, and the recorder SHALL store that configuration, including the stream name and codec extradata, in `VideoStreamConfig`.

#### Scenario: video lands in the run's session

- **WHEN** a recorder is configured to record `run-42`'s streams
- **THEN** every `Video/<name>` stream's frames and `VideoStreamConfig` declarations are written into `run-42`'s session, tagged with that stream's name

#### Scenario: video stays self-describing

- **WHEN** a recorded video session is opened by `nexigen-export` without the source or encoder present
- **THEN** the stream name, codec, bitstream format, and frame references are read from the session alone and each stream is extractable

#### Scenario: several streams are distinguished

- **WHEN** a run records `up_right_front_cam` and `rear`
- **THEN** the reader can separate their frames by stream name

#### Scenario: video transport is unchanged

- **WHEN** a video frame is captured
- **THEN** it is carried to the recorder as a `com` event payload and written into `.nxvid` as a 4 KiB-aligned frame

## ADDED Requirements

### Requirement: Named video stream identity in storage

`VideoStreamConfig` and `VideoFrameRef` SHALL carry the stream's `stream_name`,
and the segment catalog SHALL group frames by stream name, so a reader recovers a
frame's camera without inspecting payloads. The name SHALL round-trip through
`to_string`, `std::formatter`, and non-throwing `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`.

#### Scenario: Reference carries the stream name
- **WHEN** a frame of `up_right_front_cam` is recorded
- **THEN** its `VideoFrameRef` carries `up_right_front_cam`

#### Scenario: Name round-trips through text and JSON
- **WHEN** a `VideoStreamConfig` or `VideoFrameRef` carrying a stream name passes through `to_string`, the formatter, and `to_json`/`from_json`
- **THEN** the stream name survives unchanged

#### Scenario: Hostile JSON is ignored
- **WHEN** `from_json` receives wrong-typed fields
- **THEN** the target keeps its previous values and no exception escapes
