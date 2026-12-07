# Proposal

## Why

Video is the one stream that does not follow the recorder's uniform "subscribe to the suite's iceoryx2 traffic" model. Logs, traces, metrics, events, sync events, and CAN frames all flow through `com` pub-sub and are captured by subscribing; video is captured through a dedicated `SessionWriter::append_video` push path where an encoder opens the session and writes already-encoded frames directly, bypassing iceoryx2. The recorder is meant to write everything that travels over iceoryx2, and video — raw or compressed, from a software generator or a hardware capture board — should be just another `com` stream with consumers (recorder, displays, analyzers, encoders) subscribing to it.

## What Changes

- **Video becomes a `com` stream.** A video source publishes frames (raw or compressed) on an iceoryx2 topic; the recorder, displays, analyzers, and encoders subscribe. An encoder is a transform node that subscribes to raw frames and republishes compressed frames on a separate topic.
- **Variable-size `com` payload support.** Compressed frames vary in size and raw frames can be large, so `com` gains a bounded variable-size payload alongside the existing fixed-size `Message`.
- **The recorder subscribes to configured video topics** (raw and/or compressed) and writes the received bytes into the existing 4 KiB-aligned `.nxvid` blob, emitting `VideoFrameRef`/`VideoStreamConfig` from the announced schema.
- **The video format schema is producer-announced.** A `VideoStreamConfig`-equivalent descriptor (codec, bitstream format, dimensions, timebase, extradata) is announced by the source on the schema channel, like any other payload schema.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `com/publish-subscribe`: add a bounded variable-size payload for messages whose length varies per sample (e.g. compressed video frames).
- `recorder/video-storage`: change video ingest from the `append_video` encoder push to `com` subscription — the recorder subscribes to configured video topics and writes `.nxvid`.

## Impact

- **Code:** `com` gains a variable-size payload concept, ports, and `RawSubscriber` support; the recorder gains a video drain path that writes `.nxvid` from received frames and derives `VideoStreamConfig`/`VideoFrameRef` from the announced schema; the `append_video` push path and its encoder-side assumptions are reworked.
- **APIs / wire formats:** the `.nxvid` blob, `VideoFrameRef`, and `VideoStreamConfig` storage layout are preserved; only the ingest mechanism changes (encoder push → `com` subscription). Producers gain a variable-size publish API.
- **Performance / latency:** the recorder's video write path stays allocation-free per frame (preallocated buffers); the shared-memory pool per video topic is sized from the configured maximum frame size and sample count.
- **Memory:** shared-memory pool ≈ `max_frame_bytes` × sample count per video topic.
