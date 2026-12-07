# Tasks

## 1. Variable-size com payload

- [x] 1.1 Add a bounded variable-size payload concept and publisher/subscriber ports (publisher declares `max_payload_bytes`, publishes samples with an explicit length; subscriber receives exact bytes + length). Verify: a new com test round-trips variable-length samples and rejects an oversized sample.
- [x] 1.2 Extend `RawSubscriber` to accept the variable-size variant (today it rejects non-fixed-size at `raw_subscriber.cpp:51`). Verify: a com test subscribes a `RawSubscriber` to a variable-size service and reads `payload_type` + the sample bytes.

## 2. Video ingest over com

- [x] 2.1 Define the video frame payload carried over `com` (a variable-size sample with a fixed header carrying `capture_mono_ns`, `source_sequence`, `config_epoch`, codec/bitstream, W×H) and a producer-announced schema for it. Verify: a schema test pins the header layout and the descriptor matches the announced `type_name`.
- [x] 2.2 Add a video drain path to the recorder that subscribes to configured video topics and writes each received frame into `.nxvid` (4 KiB-aligned) with a `VideoFrameRef`, deriving `VideoStreamConfig` from the announced schema on `config_epoch` change. Verify: a recorder test writes a frame through the path and `SessionReader::read_video` returns the exact bytes.

## 3. Recorder configuration and schema

- [x] 3.1 Add recorder options to subscribe to raw and/or compressed video topics (mirroring `--event-service`), and wire them into the video drain path. Verify: `nexigen-recd --help` lists the options and an integration test captures a video topic end-to-end.
- [x] 3.2 Update Doxygen comments on the touched headers and the video path in `docs/architecture.md` (video now flows through `com`). Verify: docs render and no `check_naming` gate fails.

## 4. Verification

- [x] 4.1 Compile and run 100% of the affected suites green under Debug, Release (`-O3 -march=native -flto`), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`).

## Workflow follow-up

- Archive the change after review, then sync the `com/publish-subscribe` and `recorder/video-storage` delta specs.
