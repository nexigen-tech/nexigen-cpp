# videoview/offline Specification

## Purpose

Replays recorded .nxvid video from a session directory without the producer or
encoder present, using the shared recorder session reader.

## Requirements

### Requirement: Session inventory

The offline source SHALL open a session directory and list its video datasets,
including each stream's name, codec, bitstream, dimensions, frame count, and time
range, without reading frame payloads.

#### Scenario: Video datasets are listed
- **WHEN** a session with two video streams is opened
- **THEN** both streams appear in the list with their metadata

#### Scenario: Inventory does not scan video bytes
- **WHEN** a session contains multi-gigabyte `.nxvid` files
- **THEN** inventory completes without reading the frame payload stream

### Requirement: Frame extraction

For the selected offline stream the source SHALL read `VideoFrameRef` records for
that stream and fetch each frame's bytes from the companion `.nxvid`, verifying
the optional per-frame CRC, without requiring an external codec configuration.

#### Scenario: Frames are read by stream
- **WHEN** one offline stream is selected
- **THEN** only that stream's frames are fetched and decoded

#### Scenario: CRC failure is reported
- **WHEN** a frame's bytes do not match its recorded CRC
- **THEN** the frame is rejected and the failure is reported

### Requirement: Capture-time replay clock

Offline replay SHALL drive playback from the frames' `capture_mono_ns` values,
preserving the recorded inter-frame timing while supporting pause and step.

#### Scenario: Timing follows capture time
- **WHEN** a recorded stream plays
- **THEN** frames are presented according to their capture-time spacing

#### Scenario: Pause stops the clock
- **WHEN** replay is paused
- **THEN** no further frame advances until resumed or stepped

### Requirement: Bounded replay memory

Offline replay SHALL decode one frame at a time with a bounded lookahead and
SHALL NOT preload the whole stream, so memory stays within the viewer budget
regardless of file size.

#### Scenario: Large stream stays bounded
- **WHEN** a multi-gigabyte `.nxvid` stream is replayed
- **THEN** resident memory stays within the configured budget

#### Scenario: Seek reads only the target region
- **WHEN** the operator seeks to a late timeline position
- **THEN** only the frames needed around that position are read
