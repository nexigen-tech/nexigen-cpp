# Spec Delta

## ADDED Requirements

### Requirement: Run-scoped video capture

The video encoder SHALL open the session derived from the configured `run_id` and write frames through the `SessionWriter::append_video` push path, so a run's video lands in that run's session. The session SHALL stay self-describing: the `VideoStreamConfig` (codec, bitstream format, extradata) and `VideoFrameRef` (offset, size, sequence) records SHALL be embedded so `nexigen-export` extracts the stream without external configuration.

#### Scenario: video lands in the run's session

- **WHEN** an encoder records video for `run_id` `run-42`
- **THEN** the frames and the `VideoStreamConfig` declaration are written into `run-42`'s session

#### Scenario: video stays self-describing

- **WHEN** a recorded video session is opened by `nexigen-export` without the encoder present
- **THEN** the codec, bitstream format, and frame references are read from the session alone and the stream is extractable

#### Scenario: video transport is unchanged

- **WHEN** a video frame is captured
- **THEN** it is written through `append_video` into `.nxvid` as a 4 KiB-aligned frame, not as a `com` event payload
