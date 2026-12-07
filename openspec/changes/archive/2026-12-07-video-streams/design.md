# Design

## Context

Video already travels over `nexigen::com` (change `video-as-com-stream`): a
`VariablePublisher` sends a 48-byte `VideoFrameHeader` plus bitstream bytes on
`Nexigen/<run_id>/Video`, the per-epoch `VideoStreamConfigDescriptor` is
announced on `Nexigen/<run_id>/Schema`, and the recorder drains it into
`.nxvid`. `nexigen-canview` and `nexigen-logview` establish the monitor-tool
shape this design follows (`docs/agents/monitor-tool-recipe.md`): a pure
`model/`, a `backend/` capture thread, a pane-table `ui/`, an SPSC hand-off,
`ResourceGuard` ECO throttling, CTest + coverage from the first commit.

Constraints that shape the approach: one anonymous `Video` service per run (no
stream identity), no media library in the tree (GUI is ImGui/GLFW/ImPlot/OpenGL),
`-fno-exceptions`/`-fno-rtti`, zero hot-path allocation, and lock-free
concurrency. See `proposal.md - Why` for motivation.

## Goals / Non-Goals

**Goals:**
- Give every video stream a producer-declared name and put it on its own
  service, so a subscriber selects exactly one stream by name.
- Keep the recorder working after the rename and make recorded streams
  identifiable by name for offline replay and export.
- Deliver a viewer that lists streams (live + offline), shows one at a time,
  decodes raw codecs off the render thread, and stays inside a fixed budget.

**Non-Goals:**
- Compressed codec decode (H264/H265/AV1/JPEG XS), multi-view grid/PiP, and
  list thumbnails — recorded as TODO tasks.
- Any change to the 48-byte `VideoFrameHeader` or to transport mechanics
  beyond service naming.
- Recording-side encoding/decoding; the recorder still stores opaque bytes.

## Decisions

### D1 — Identity lives in the service name, not the frame header

Each stream publishes on `Nexigen/<run_id>/Video/<stream_name>`; the
`stream_name` also travels in the per-epoch config descriptor. The frame header
stays 48 bytes.

- **Why**: iceoryx2 has no content filter, so a single multiplexed service would
  deliver every camera's frames to every viewer — wasted bandwidth and pointless
  copies when many cameras exist. Per-stream services give selective
  subscription, and identity stays on the cold path (service name, per-epoch
  config) instead of every hot-path frame.
- **Alternatives rejected**: multiplexed `Video` service with a `stream_id` in
  the header (grows the hot header and still ships all frames to all
  subscribers); viewer-side aliases over anonymous ids as the *canonical* name
  (kept only as an optional display alias layer, not identity).

### D2 — Name contract reuses `safe_id`

The `stream_name` SHALL be a `safe_id`: `[A-Za-z0-9._-]`, non-empty, no `..`,
bounded length. The validator currently lives in `app` (`telemetry_layout.cpp`);
A promotes a shared `com`-level helper so producers fail fast at service
creation.

- **Why**: the charset excludes `/`, so the name embeds in the service path
  without ambiguity and matches the existing `run_id`/`instance_id` vocabulary.
  Human labels (`"Верхняя правая передняя"`) belong to the viewer's alias map,
  not the wire name.

### D3 — Descriptor change keeps the 1024-byte schema slot

`VideoStreamConfigDescriptor` gains `stream_name` (bounded char array + size);
codec extradata shrinks `992 -> ~926` bytes. `static_assert(sizeof(...) ==
kSchemaDescriptorDataBytes)` stays. The wire encoding bumps
`nexigen.video.config.v1 -> v2`; the stored `VideoStreamConfig` gains
`stream_name` with a storage-format version bump, and sessions without it read
back an empty/`unnamed` name.

- **Why**: the schema channel's `data` buffer is fixed at 1024 bytes; a bounded
  name is the cheapest honest way to make the schema channel the discovery
  surface. A versioned descriptor keeps old producers explicit rather than
  silently mis-decoded.

### D4 — Recorder follows the naming and persists the name

The recorder subscribes to the run's `Video/<name>` streams (enumerated from
schema announcements), drains each, and tags `VideoStreamConfig`,
`VideoFrameRef`, and the segment catalog with `stream_name`.

- **Why**: the A rename breaks a recorder pinned to `Nexigen/<run_id>/Video`;
  B is the coupled fix, and the persisted name is what lets C's offline list
  show `up_right_front_cam` instead of `channel-3`. This is the coherence
  requirement that ties A, B, and C together.

### D5 — Viewer split: model / backend / ui

```
model/
  stream_registry      # live+offline entries, alias map, TTL expiry
  frame_source         # interface: acquire_latest / seek / play / pause
  live_frame_source    # wraps the capture thread + hand-off
  offline_frame_source # wraps SessionReader + lookahead
  decode               # raw codec dispatch -> RGB
  resource_guard       # reuse canview/logview ECO shape
  videoview_config     # persisted config + state
backend/
  capture_thread       # VariableSubscriber on Video/<name>, decode, hand-off
  replay_thread        # SessionReader lookahead for offline
ui/
  window               # pane table + shared frame loop
```

- **Why**: identical to the sibling tools, so complexity gates, tests, and the
  merge checklist apply unchanged. `FrameSource` mirrors canview's
  `RecordSource` (live ring vs snapshot): the decode/display seam is shared,
  only "where the next frame comes from" differs.

### D6 — Frame pipeline and concurrency contract

Live path (one capture thread + render thread):

```
[capture thread]  subscriber.receive() -> parse_video_frame -> decode raw->RGB
                  -> write into a free frame-pool slot -> publish slot index
                      |  SPSC latest-wins hand-off (drop oldest)
                      v
[render thread]   read newest slot index -> glTexSubImage2D -> draw -> recycle slot
```

Concurrency layout (required by the design rules):

- **Hand-off**: `core::SpscRingBuffer<FrameSlotIndex, 4>` (reuse the project
  ring). Producer and consumer cursors are `alignas(64) std::atomic<std::uint64_t>`
  with the producer cursor stored `memory_order_release` and the consumer cursor
  loaded `memory_order_acquire`; cached local cursors are `memory_order_relaxed`.
  False sharing is removed by the 64-byte alignment of the two cursors.
- **Frame pool**: a fixed array of 4 slots, each a 1080p RGB buffer
  (`1920*1080*3 = 6,220,800 B`, 64-byte aligned) plus a `VideoFrameHeader` and a
  frame sequence. Slot indices are the only thing that crosses threads; pixel
  buffers are filled before the index is published. Overflow drops the oldest
  slot and retains the newest.
- **Decode runs on the capture thread** (transport receive + raw→RGB), so the
  render thread only uploads; the 48-byte header and bitstream never reach the
  render thread. Decode never touches GL; upload never touches transport.
- **No sharding needed**: a single active stream means one producer and one
  consumer. (Multi-view, deferred, would shard per stream.)

Offline path: a `replay_thread` fills a bounded lookahead ring from
`SessionReader::for_each` filtered to the selected stream around the playhead;
the render thread consumes at the capture-time clock. Seeking re-runs the ranged
`for_each` from the sparse index; memory stays bounded because lookahead is a
fixed number of frames.

### D7 — UI panes and budget (monitor-tool recipe, Step 0)

Four panes, dispatched from a `PaneSpec` table; one `draw_<pane>` per pane; the
frame loop is a fixed phase sequence, never a per-pane conditional.

| Unit | Name(s) | Target CCN | Hard CCN |
|---|---|---|---|
| Entry | `main` | 4 | 8 |
| Phase | `initialize_ui_state`, `open_sources`, `run_frame_loop`, `report_result` | 8 | 12 |
| Panes | `draw_stream_list`, `draw_video`, `draw_controls`, `draw_stats` | 10 | 12 |
| Model | registry/TTL, source, decode dispatch, config | 12 | 15 |
| Scripted tests | step tables `{drive, advance}` | 8 | 12 |

Module mean CCN: target 2.5, hard 3.0. Panes: 4. Scripted flows: 5
(`smoke`, `views`, `focus`, `splash`, `actions`).

### D8 — Observability boundary

The viewer is a tool process, not a runtime service, so it owns its own logger
and meter and stays telemetry-free elsewhere. Metric owner: decode latency
(p50/p99), drops (hand-off + decode rejections), hand-off depth, resident
frame-pool bytes. Log owner: transport/receive errors and unsupported-codec
reports. No counters duplicate `com`/`logging` ownership. Hot-path errors record
the metric first, then consult the level; recording stays wait-free.

### D9 — Config shape

`VideoViewConfig` mirrors `LogViewConfig`: `service_name`, `max_memory_mb`
(default 256), `cpu_limit_percent`, `storm_rate` (now frames/s), `max_streams`,
`decode_thread`/`capture_thread` `ThreadSpec`, `aliases[]` (name -> label),
`views[]`/`last_session` for persisted state. Serialization follows mandates 9,
10, 11.

## Risks / Trade-offs

- **Many cameras mean many services** → discovery must handle a burst of schema
  announcements; mitigate with a bounded registry and TTL expiry.
- **Wire format break** (descriptor v1 -> v2, storage format bump) → old
  producers/recorder must be updated together; mitigate with an explicit version
  and an `unnamed` fallback for old sessions.
- **1080p raw memory bandwidth** (~280 MB/s at 30 fps) → decode on the capture
  thread with latest-wins drops and ECO at 15 fps when CPU/rate pressure rises.
- **Offline replay of multi-gigabyte `.nxvid`** → bounded lookahead only; seek
  uses the sparse index instead of scanning.
- **Name collision** (two producers announce the same name) → detect duplicate
  announcements and flag the entry in the registry rather than merging frames.

## Migration Plan

1. Ship A (descriptor v2 + `Video/<name>` naming + shared `safe_id` validator);
   update `tests/tools/recd_video_producer.cpp` and the recorder video smoke
   test to the per-stream name.
2. Ship B (recorder subscribes `Video/*`, persists `stream_name`, storage-format
   bump) in the same landing so recording does not regress.
3. Ship C (`nexigen-videoview`) once A+B are green; new tool, no migration.
4. **Rollback**: revert producer + recorder together to the single `Video`
   service; old sessions remain readable via the `unnamed` fallback.

## Open Questions

- Default TTL for the live list and exact keybindings for replay controls —
  deferrable, pinned in `tasks.md`/implementation without touching the specs.
- Name-collision policy detail (flag-and-ignore vs reject the duplicate) —
  deferrable; the registry already surfaces duplicates either way.
