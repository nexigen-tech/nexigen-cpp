# Design

## Context

`RecorderDaemonConfig` (`tools/nexigen-recd/recorder_daemon_config.hpp`) today
holds fixed service names (`service_log` `Nexigen/Log/nexigen`, …) and an
explicit `event_services` list; `SessionManifest` (`session_manifest.hpp`) has
no `run_id`. The `com` event layer already carries a self-describing
`EventHeader` (`app_id`, sequence, epoch), and the recorder already writes
arbitrary events as `ComPayload` via `RawSubscriber`. This change adds suite
scoping and a capture-all flag on top of that existing type-agnostic path.

## Goals / Non-Goals

**Goals:**

- Scope one session to one `run_id` by subscribing to per-suite service names.
- Record `run_id` in the session manifest for self-attribution.
- Capture every event channel of the run without a per-type list.

**Non-Goals:**

- No change to frame/`EventHeader` wire format (no `run_id` per record).
- No change to how the log/metric/trace daemons are implemented here (adopting
  the naming convention is a tracked follow-up, not this change's code).

## Decisions

### D1 — Per-suite service naming convention

Service names become `Nexigen/<run_id>/<stream>`:
`Nexigen/<run_id>/Log`, `Nexigen/<run_id>/Metrics`, `Nexigen/<run_id>/Tracing`,
and `Nexigen/<run_id>/Events`. `RecorderDaemonConfig` gains `run_id`; when set,
the collector derives these names and ignores `service_log`/`service_metrics`/
`service_traces` (which remain as the unscoped defaults). `run_id` must be a
valid iceoryx2 service-name segment; validation rejects an unsafe value before
opening any subscription.

### D2 — `run_id` in the session manifest

Add `std::string run_id{}` to `StorageSettings` and `SessionManifest`, populate
it at session open from the daemon config, and serialize it in `session.json`
with the existing ADL JSON. No wire-format bump: the manifest is JSON and this
is an additive field.

### D3 — Schema-carrying event capture (producer-announced schema)

Every event payload type's schema is announced by its producer on a companion
schema channel (named for the payload type the transport already carries via
`RawSubscriber::payload_type`) and embedded by the recorder as `SchemaDeclare` +
`ChannelDeclare` before the first record of that type. This replaces the opaque
`ComPayload` path: every dataset is schema-decodable, and the exporter decodes
each record through the existing `DatasetField` layout. The recorder still needs
no compile-time type knowledge — it acquires each schema at runtime from the
producer.

The open cost is the **schema source**: a producer must be able to produce its
type's schema descriptor (`jsonschema`/`protobuf`/`flatbuffer`/`nexigen.pod.v1`
bytes), via codegen or a hand-authored descriptor. The recorder embeds the
descriptor verbatim and never interprets it.

> **TODO (future work):** codegen will be the schema source — descriptors are
> generated from the type definitions so producers do not hand-author them.
> This change ships a hand-written descriptor as a proof-of-concept; codegen is
> tracked as follow-up, not part of this change.

### D4 — Run-scoped video capture (keep the push path)

Video is deliberately NOT unified onto the `com` event transport: a raw frame is
multi-megabyte (well past `max_record_bytes`), and the `.nxvid` sidecar exists
precisely to keep 4 KiB-aligned frames, `VideoStreamConfig`, `VideoFrameRef`,
and optional per-frame CRC out of the `.nxrec` record stream. Instead, the video
encoder derives the run's session from `run_id` (same `session_root` +
`session_id` convention as the recorder) and writes through `SessionWriter::
append_video`. The `run_id` in the session manifest ties the video and telemetry
parts of the run together. Transport stays push; only scoping is added.

## Risks / Trade-offs

- **`run_id` is not a valid service segment** → Rejected at startup with a
  validation error; the naming convention constrains run ids to safe segments.
- **Cross-cutting naming** → The producers/daemons must publish on the same
  names or the recorder records nothing; tracked as a follow-up and called out
  in the proposal.
- **`run_id` only in the manifest, not per record** → A session is attributed
  at the session level; per-record attribution (mixing detection) is explicitly
  out of scope and was the reason for dropping the per-record `run_id` variant.
