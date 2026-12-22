# Spec Delta

## MODIFIED Requirements

### Requirement: Run-scoped video capture

The recorder SHALL subscribe to the run's video streams
(`Nexigen/<run_id>/Video/<stream_name>`) and write 4 KiB-aligned frames to `.nxvid`
embedding `VideoStreamConfig` (name, codec, bitstream format, dimensions, timebase,
extradata) and `VideoFrameRef` (name, offset, size, sequence) for config-free
extraction. Frames SHALL arrive as a `com` event payload announced with its schema. The
source SHALL announce config per `config_epoch`; the recorder stores it in
`VideoStreamConfig`.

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
