# Design

## Context

See `proposal.md` — Why. The recorder already captures frames, events, sync events, and CAN frames uniformly by subscribing to `com` pub-sub and writing through the single `SessionWriter`. Video is the exception: `SessionWriter::append_video` (`session_writer.cpp:676`) is a direct push path that an encoder calls after opening the session itself. The `recorder/video-storage` requirement "Run-scoped video capture" still documents that encoder-push model and explicitly excludes `com` (`"video transport is unchanged"` scenario). The `com` module today only carries fixed-size payloads: `Message<T = std::is_trivially_copyable_v<T>` and `RawSubscriber` rejects non-fixed-size (`raw_subscriber.cpp:51`).

## Goals / Non-Goals

**Goals:**
- Make video a first-class `com` stream: a source publishes, and the recorder (like any consumer) subscribes.
- Add bounded variable-size payload support to `com`.
- Write received video bytes into the existing 4 KiB-aligned `.nxvid`, deriving `VideoStreamConfig`/`VideoFrameRef` from the announced schema.

**Non-Goals:**
- No encoder or decoder implementation (they are separate transform nodes, out of the recorder's scope).
- No change to the `.nxvid`/`VideoFrameRef`/`VideoStreamConfig` storage layout or to `nexigen-export`'s elementary extraction.
- No display/analyzer implementation.

## Decisions

### D1 — Video is carried as a bounded variable-size `com` payload

Video frames vary in size (compressed) and can be large (raw), so they cannot be the fixed-size `Message` POD. A new `com` payload shape carries a bounded variable-size sample: the publisher declares `max_payload_bytes` and publishes samples with an explicit byte length.

*Rationale:* the user cannot commit to a single frame size or bandwidth up front; variable-size removes that from the design. *Alternatives:* a fixed-size POD with an inline byte array — rejected, the `MAX` must be sized to the worst case (raw 4K ≈ 24 MB), which is impractical in shared memory and wastes space for compressed frames; chunking a frame into fixed-size messages — rejected for now, it adds reassembly and drops a whole frame when any chunk is lost.

### D2 — Variable-size support is a self-contained `com` stage

Add a variable-size payload concept, publisher/subscriber ports, and `RawSubscriber` support as a standalone stage, verified independently before any video work.

*Rationale:* it is reusable for any large/variable payload (not just video) and unblocks the rest without coupling the recorder change to the transport change.

### D3 — Video bytes go to `.nxvid`, metadata from the announced schema

The recorder writes the received frame bytes into the existing `.nxvid` blob (4 KiB-aligned) and emits `VideoFrameRef` from the frame's captured metadata; the `VideoStreamConfig` (codec, bitstream, dimensions, timebase, extradata) is derived from the producer-announced schema descriptor.

*Rationale:* keeps the high-bandwidth blob storage and the self-describing session, while changing only the ingest mechanism (push → subscribe).

### D4 — Recorder subscribes to configured video topics

The recorder accepts video topic subscriptions (raw and/or compressed, like `--event-service` today). It subscribes to each and drains frames into `.nxvid`.

*Rationale:* the user needs both raw and compressed recording, selected by configuration.

### D5 — Video schema reuses the announced-descriptor mechanism

The video source announces a `VideoStreamConfig`-equivalent descriptor (codec, bitstream, W×H, timebase, extradata) via the existing `SchemaAnnouncer`/schema channel, exactly as CAN and sync payloads do.

*Rationale:* reuse of the schema-carrying capture path already in place; the recorder needs no compile-time knowledge of the video format.

## Risks / Trade-offs

- **Variable-size payload is new transport surface** → isolated as stage 1 (D2) with its own tests before video touches it.
- **Frame loss under backpressure** → a dropped frame is represented by the existing video gap record (`source_sequence` discontinuity), same as the current `append_video` path.
- **Shared-memory pool sizing** → per-topic pool is `max_frame_bytes` × sample count; misconfiguration wastes memory or drops large frames, so the max is validated at publisher creation.
