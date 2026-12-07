# Spec Delta

## MODIFIED Requirements

### Requirement: Run-scoped video capture

The recorder SHALL subscribe to the configured run's video topics and write the received frames into `.nxvid` as 4 KiB-aligned frames, with the `VideoStreamConfig` (codec, bitstream format, dimensions, timebase, extradata) and `VideoFrameRef` (offset, size, sequence) records embedded so `nexigen-export` extracts the stream without external configuration. A video frame SHALL reach the recorder as a `com` event payload on a video topic, announced with its schema. The source SHALL announce the stream configuration for each `config_epoch` on the schema channel, and the recorder SHALL store that configuration, including codec extradata, in `VideoStreamConfig`.

#### Scenario: video lands in the run's session

- **WHEN** a recorder is configured to subscribe to a video topic of `run-42`
- **THEN** the frames and the `VideoStreamConfig` declaration are written into `run-42`'s session

#### Scenario: video stays self-describing

- **WHEN** a recorded video session is opened by `nexigen-export` without the source or encoder present
- **THEN** the codec, bitstream format, and frame references are read from the session alone and the stream is extractable

#### Scenario: video transport is unchanged

- **WHEN** a video frame is captured
- **THEN** it is carried to the recorder as a `com` event payload and written into `.nxvid` as a 4 KiB-aligned frame
