# Proposal

## Why

Video already travels over `nexigen::com` (change `video-as-com-stream`), but a
run has exactly one anonymous `Nexigen/<run_id>/Video` service: there is no way
to name a camera, to enumerate "what streams are available", or to watch one
live. Operators need the same real-time viewing experience `nexigen-canview`
and `nexigen-logview` already give CAN and logs: a list of available video
streams, chosen by name, rendered fast and without jank, within a fixed
resource budget.

## What Changes

The change is sequenced A -> B -> C; `stream_name` is the key that ties all
three together.

- **A. Named video streams (transport).** Add a producer-declared
  `stream_name` to the video stream config descriptor, and publish each stream
  on its own service `Nexigen/<run_id>/Video/<name>` instead of one shared
  `Video` service. The name reuses the project's existing `safe_id` vocabulary
  (`[A-Za-z0-9._-]`, non-empty, no `..`, bounded) so it embeds cleanly in a
  service name. **BREAKING**: producers and the recorder that today address the
  single `Nexigen/<run_id>/Video` service must move to per-stream
  `Video/<name>` services.
- **B. Recorder records named streams.** The recorder subscribes to the run's
  `Video/<name>` streams and persists `stream_name` in `VideoStreamConfig`,
  `VideoFrameRef`, and the segment catalog, so `nexigen-export` and offline
  replay can tell cameras apart. Keeps recording working after the A rename.
- **C. `nexigen-videoview` (new tool).** A realtime viewer following the
  monitor-tool recipe: a metadata-only list of streams (live discovery via the
  schema channel, offline inventory via `SessionReader`), one active stream at
  a time, live and replay modes sharing one list, raw-codec decode, and a
  single-video display with a bounded drop-oldest pipeline and ECO throttling.
  Default budget targets 1080p.

Deferred, recorded as TODO tasks, not implemented here: compressed codec decode
(H264/H265/AV1/JPEG XS), multi-view layout (camera grid / PiP), and thumbnails
in the stream list.

## Capabilities

### New Capabilities

- `videoview/viewer`: named video stream list (live discovery + offline
  inventory), single active stream selection, Live/Replay modes sharing one
  list, and single-video display with replay controls.
- `videoview/capture`: live frame capture over per-stream `Video/<name>`
  services with a bounded latest-frame-wins hand-off.
- `videoview/decode`: raw-codec decode seam (RGB24/BGR24/NV12/YUV420p/Bayer8)
  with off-thread decode and on-thread upload.
- `videoview/offline`: offline replay of recorded `.nxvid` sessions through
  `recorder::SessionReader`.
- `videoview/resources`: memory/CPU budget and ECO throttling under a 1080p
  default.

### Modified Capabilities

- `com/publish-subscribe`: variable-size video payload services gain a
  named-stream identity — `stream_name` in the config descriptor and per-stream
  `Video/<name>` service naming.
- `recorder/video-storage`: the recorder subscribes to the run's `Video/<name>`
  streams and persists `stream_name` in `VideoStreamConfig`, `VideoFrameRef`,
  and the segment catalog.

## Impact

- **Code**: `include/nexigen/com/video/video_stream_config.hpp` (descriptor gains
  `stream_name`; extradata budget shrinks ~992 -> ~926 bytes),
  `include/nexigen/com/pubsub/service_naming.hpp` (per-stream `Video/<name>` helper),
  `src/recorder/*` (multi-stream capture, stream identity in storage), and a new
  `tools/nexigen-videoview/` (model/backend/ui split per the recipe).
- **Tests**: `tests/tools/recd_video_producer.cpp` and the recorder video smoke
  test move to the per-stream naming; new `nexigen_videoview_*` model/transport
  and scripted UI tests registered in CTest and coverage from the first commit.
- **Dependencies**: none new. Raw decode is CPU/GL-only; the viewer links the
  existing shared ImGui/GLFW/ImPlot/OpenGL pins (`cmake/GuiDependencies.cmake`).
- **Performance / latency / memory** (see `design.md` for the full contract):
  - Live glass-to-glass latency is one decode + one upload; the SPSC hand-off is
    sub-microsecond and allocation-free; raw 1080p@30 decode is ~280 MB/s of
    memory traffic, comfortably CPU-bound.
  - No heap allocation on the capture/decode/upload hot paths; all buffers are
    pre-allocated (1080p double-buffer ~12 MB + ~3.1 MB incoming NV12 frame).
  - Resource pressure (CPU or frame rate) triggers ECO at 15 fps via the shared
    `ResourceGuard` discipline; `max_memory_mb` bounds the model.
  - Storage/transport are unchanged in the hot path: `VideoFrameHeader` stays
    48 bytes; identity lives in the cold-path service name and config
    descriptor.
