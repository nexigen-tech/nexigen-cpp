# Proposal

## Why

The recorder (`nexigen-recd`) is already type-agnostic — arbitrary `com` events are captured as `ComPayload` records with a self-describing `EventHeader` (`app_id`, sequence, epoch), and the session embeds its schema/channel registry so `nexigen-export` decodes without knowing the payload types. What it lacks is **suite scoping**: the collector subscribes to hardcoded, suite-global service names (`Nexigen/Log/nexigen`, …) plus an explicit `event_services` list, and neither the frames nor the session manifest record which `run_id` a session belongs to. A deployment with several suites on one host therefore cannot record "everything one suite publishes" as a single, self-attributing artifact.

## What Changes

1. **Per-suite service names.** Introduce a naming convention `Nexigen/<run_id>/<stream>` for the suite's log/metric/trace/event services, and give the recorder a `run_id` from which it derives the names it subscribes to (instead of the hardcoded defaults).
2. **`run_id` in the session manifest.** Record the captured `run_id` in `session.json` so a copied session names its own run without the recorder config.
3. **Schema-carrying capture (producer-announced schema).** Every event payload type's schema is announced by its producer on a companion schema channel and embedded by the recorder as `SchemaDeclare` + `ChannelDeclare`, so every dataset is schema-decodable — no opaque bytes. The recorder still needs no compile-time knowledge of the types; it acquires each schema from the producer at runtime.
4. **Run-scoped video capture.** The video encoder opens the run's session (by `run_id`) and writes frames through the existing `SessionWriter::append_video` push path, so a run's video lands in that run's session; the transport stays push, only the scoping is added.

No wire-format change to the frame/event payloads; the payload schema travels on a companion schema channel (tied to the payload type name the transport already carries), and `run_id` is carried once in the manifest, not duplicated per record. Video keeps its `.nxvid` sidecar (4 KiB-aligned frames, `VideoStreamConfig`/`VideoFrameRef`, optional per-frame CRC) rather than being published as `com` events.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `recorder/telemetry-capture`: suite-scoped capture and schema-carrying event capture.
- `recorder/raw-storage`: the session manifest records the run identity.
- `recorder/video-storage`: run-scoped video capture.
- `com/publish-subscribe`: producer-announced payload schema.

## Impact

- **Code:** `tools/nexigen-recd/recorder_daemon_config.hpp` + `main.cpp` (`run_id`, derived service names, schema capture); `include/nexigen/recorder/storage_settings.hpp` + `session_manifest.hpp` (`run_id` field); the `com` event layer gains producer-announced schema publication; the video encoder derives the run's session from `run_id`; JSON round-trips.
- **Cross-cutting prerequisite:** the suite's producers and the log/metric/trace daemons must publish/consume on the same `Nexigen/<run_id>/<stream>` names so the recorder's derived subscription sees them (naming convention, tracked here; daemon-side adoption may land as a follow-up).
- **Performance / latency:** none — service-name derivation is cold path.
- **APIs / wire formats:** none (frame and `EventHeader` payloads unchanged; only the manifest gains a field).
