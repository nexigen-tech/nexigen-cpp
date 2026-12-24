# Recorder raw format and converter

## Storage layout

```text
<session_root>/<session_id>/
  session.json
  <session>_000000.nxrec
  <session>_000000.nxidx
  <session>_000000.nxvid
  ...
```

The recorder writes a preallocated raw stream; MCAP, FFmpeg, and iceoryx2 are
not linked into `nexigen_recorder`.

```mermaid
flowchart LR
    P[producers / encoders] --> W[nexigen_recorder single writer]
    W --> R[.nxrec records + schema/channel registry + CRC-32C]
    W --> I[.nxidx sparse index]
    W --> V[.nxvid 4 KiB-aligned frames]
    W --> M[session.json]
    R --> C[nexigen-export on demand]
    I --> C
    V --> C
    M --> C
    C --> J[JSONL]
    C --> P2[Perfetto]
    C --> M2[MCAP optional]
    C --> E[elementary video]
```

## Records

- `RecordHeader` is 48 bytes: magic, type, channel, payload size, commit time,
  64-bit sequence, publisher id, header CRC-32C, payload CRC-32C.
- `IndexEntry` is 64 bytes and bounds an interval with `min_event_ns` and
  `max_event_ns`.
- `VideoFrameRef` is 120 bytes (current layout with `stream_name`) and points into the companion `.nxvid`; format v4 is the current on-disk version (`kFormatVersion = 4`) and manifests with versions below 4 are rejected with `UnsupportedFormat` with no legacy metric-frame or video fallback.
- `MetricFrame` is 5 664 bytes: 16-byte `app_id`, PID, timestamp and a 5 632-byte `MetricRecord` carrying canonical bounded labels, validity/gap metadata (`validity`, `gap_reason`, `gap_start_ns`, `gap_end_ns`, `lost_count`) and `StatisticsSnapshot::last_value`.
- `TimeBasePayload` is 4224 bytes: generation, time-base epoch, boot token and
  full boot UUID, layout guard, aggregate status, sync mode, service flags, TAI
  and UTC offsets with uncertainty, domain count, and the 32-row
  `chrono::DomainCoefficient` table.
- `TimeSnapshot` is 896 bytes: one 1 Hz service snapshot with the hub and
  system-scale instants, TAI/UTC offsets, and every domain's id, class, epoch,
  value, lock state, and flags. It never duplicates the coefficient table.
- `SegmentFooter` is 64 bytes and carries the close CRC.
- Every segment starts with the schema and channel declarations it uses.

The built-in descriptors for `nexigen.log.LogFrame`, `nexigen.metrics.MetricFrame`, and
`nexigen.tracing.SpanFrame` enumerate every frame field and are pinned to the C++ layouts by
compile-time checks in `tests/recorder/recorder_test.cpp`. The
`nexigen.metrics.MetricFrame` descriptor is version 2 and includes label
count/keys/values, gap fields and `statistics_last_value` at pinned offsets;
`nexigen-export`, `SessionReader` and `SessionTail` decode only this new
version-4 layout and reject retired 4 488-byte frames.

## Converter

`nexigen-export` is one-shot; there is no daemon, follow mode, or background
conversion.

```bash
nexigen-export list  <session-dir> [--json]
nexigen-export inspect <session-dir> [--json]
nexigen-export info  <session-dir> --dataset <id|name> [--json]
nexigen-export extract <session-dir> --dataset <id|name> [--channels <list>] \
  --format jsonl|perfetto|mcap|elementary --output <path>
nexigen-export verify <session-dir>
```

`--output` is required for every extraction command; a missing path is a usage
error (exit 2) reported on stderr, as are unknown arguments, malformed bounds
and unknown commands. `--follow`, `--watch` and `--live` are rejected with an
explicit on-demand explanation rather than a generic usage dump.

`inspect` reports the manifest itself: format version, session id, time domain,
clean state, every segment (paths, closed, records, gaps, byte counts), and the
schema/channel registry. `list` reports every dataset with size, start/end
time, gaps, closed state, and segments. `info` reports one dataset's byte
range, per-segment breakdown, schema fields/arrays, and video codec,
dimensions, extradata size, configuration epochs, and closed state. `extract`
decodes the selected datasets. `--channels` accepts a comma-separated list, so
one invocation can select several datasets; MCAP writes one channel per
dataset, JSONL/Perfetto merge the selected records, and elementary video
requires exactly one dataset. The session contains the full schema and codec
descriptors; a copied session plus the converter is sufficient for decoding.

MCAP preserves a channel's declared schema and message encoding: built-in and
JSON datasets become `jsonschema`/`json`, while opaque Protobuf/FlatBuffers
channels are passed through byte-for-byte with their encoding. When the session
contains a `TimeSync` record, MCAP timestamps are converted to UTC epoch
nanoseconds with its offset. MP4/MKV are explicitly deferred: requesting them
exits with `UnsupportedFormat` naming the `nexigen_media` follow-up.

### Two `TimeDomain` vocabularies

`recorder::TimeDomain` is the session manifest tag (`MonotonicRaw` or `Utc`),
while `chrono::TimeDomain` is the five-value platform vocabulary. Both spell the
hub as `MonotonicRaw`; channel declarations and resolver APIs use the
`chrono::TimeDomain` names, and the manifest tag only declares the session's
stamp family.

### Time base in a session

A session recorded with `nexigen-chronod` active stores `TimeBase` records
(`SessionWriter::append_time_base`) and one `TimeSnapshot` record per second
(`SessionWriter::append_time_snapshot`) and binds itself to the kernel boot and
the daemon epoch. `nexigen::recorder::TimeBaseSessionBridge` is the production
adapter: `nexigen-chronod` feeds it every published block (enabled with
`record_session_path`) and it appends one `TimeBase` record per generation — a
`Lost` block becomes an explicit gap entry — plus a snapshot record whenever the
embedded 1 Hz snapshot generation moves.

- `session.json` carries `boot_token` (16 hex), `boot_uuid`, and
  `time_base_epoch` at the top level and inside `settings`;
- every channel declares `native_domain` (`monotonic_raw`, `host_counter`, or
  `device`) plus `domain_id`/`domain_epoch` for hardware fields; an unknown
  domain name is rejected before a record is written;
- each `TimeBase` record carries the full domain table, the aggregate
  status/sync mode/service flags, the TAI/UTC offsets, and an explicit `gap`
  marker for daemon downtime; `generation` selects the row table active for the
  matching `TimeSnapshot`;
- each `TimeSnapshot` carries the per-domain values, epochs, and lock states for
  that generation without repeating the coefficient table.

The exporter resolves instants through the `TimeDomain::MonotonicRaw` hub
(`TimeBaseResolver`): the native domain value is mapped forward through the
`DomainCoefficient` row valid at that instant (or anchored at a recorded
snapshot when no row interval covers the value), the result is a hub
`CLOCK_MONOTONIC_RAW` value, and a destination row maps it back. UTC comes from
the `Realtime` row and TAI from the `Tai` row; any-to-any conversion is a
two-hop operation through the hub. JSONL lines gain `canonical_ns`, `boot`,
`utc_ns`/`utc`, `tai_ns`, and `time_base: resolved|unresolved|legacy`;
hardware payloads carrying `native_ticks` also gain `native_ns`,
`native_domain`, `domain_id`, and `domain_epoch`. An instant in a gap is
`unresolved` and never falls back to a neighbouring row or a gap entry.
Telemetry uses the same distinction: `MetricBatchSnapshot::utc_resolved` and
the trace daemon's snapshot naming resolve through the published base, so
exported telemetry and recorder sessions agree on when UTC is authoritative.

Sessions written by the retired pre-contract runtime are rejected: their
`TimeBase` payload has no `TBP2` layout guard, so the resolver reports them as
`legacy` instead of reinterpreting the bytes. There is no offline converter for
sessions written by the old time-base service.


A single `.nxrec` can also be opened without `session.json`:
`SessionReader::open_segment()` reads the leading schema/channel declarations,
derives the index/video names, and rebuilds a missing index on demand. The
recovered index bounds records by commit time when a record type has no
documented event field. `SessionReader::publisher_epochs()` splits records into
publisher epochs (new publisher id or backwards sequence), and
`SessionWriter::append_time_sync()` records UTC calibration.

## Live session tail (`SessionTail`)

`nexigen::recorder::SessionTail` is a bounded, read-only incremental reader for
a completed or actively written `.nxrec` session directory or bare segment. It
is separate from the offline `SessionReader`/`nexigen-export` conversion path:
the export CLI stays one-shot and still rejects `--follow`/`--live`, while the
tail exposes live polling without modifying session files or the on-disk format.

`SessionTailConfig` defaults to `max_records_per_poll = 256`,
`max_bytes_per_poll = 1 MiB`, `decode_payloads = true`, and
`follow_rotations = true`; zero or unrepresentable bounds are rejected with
`InvalidArgument` before any file opens. `SessionTail::open()` accepts a session
directory (following `session.json` rotation and newly added segments) and
`SessionTail::open_segment()` opens one bare `.nxrec` file. Each `poll()` reads
at most the configured record/byte budget, returns `PollBatch` or invokes
record/gap callbacks, and leaves excess data for the next poll.

Records are exposed only after the complete 48-byte header and payload are
present and their CRC-32C values validate; a partial header or payload remains
in the bounded pending buffer without emitting a record, error, or gap. Header
or payload CRC corruption, truncated spans, and missing rotated segments produce
explicit `TailGap` entries (segment, channel, offset, first lost sequence,
lost count, `GapReason`); stored `GapMarker` records are emitted in stream order
between valid records. Clean footers/close set `SessionTailStatus` closed flags;
unreadable or missing sessions report `unavailable`.

When payload decoding is enabled, the tail resolves the embedded schema and
channel declarations and reuses the built-in descriptors for log, metric, and
span frames plus declared opaque schemas. An unknown schema or unsupported
encoding returns an explicit error naming the channel and schema id without
fabricating a decoded record. The tail's types (`SessionTailConfig`, `TailGap`,
`SessionTailStatus`, `SessionTail`) provide cold-path diagnostics, formatter
support, and non-throwing JSON under `JSON_NOEXCEPTION=1`; hostile JSON leaves
the destination unchanged.

### Schema-driven payloads

The converter never guesses a layout and never links a producer SDK:

- `jsonschema` / `nexigen.pod.v1` with a field layout is decoded field by field
  (little-endian scalars, fixed offsets, arrays, `char[N]` strings).
- `json` / `jsonschema` without a layout is parsed as a JSON document.
- `protobuf` (`FileDescriptorSet`) and `flatbuffer` (`.bfbs`) descriptors are
  validated structurally; their payloads are emitted as opaque base64 and
  preserved byte-for-byte in MCAP.
- `ros2msg` keeps its schema text and passes the payload through.
- Any other encoding fails with a named `UnsupportedFormat` diagnostic.

JSONL lines therefore carry `payload` (decoded), `payload_base64` (opaque),
`payload_hex` (undecodable fallback), and `decode_error` when a schema is
missing or the payload does not match it.

MCAP output is optional (`-DNEXIGEN_ENABLE_MCAP=ON`) and is written as JSON
records with a generated JSON Schema. MP4/MKV remux is a follow-up after
`nexigen_media`; this revision extracts elementary video plus a timestamp
sidecar.

### Regression suite

`nexigen_export_cli` (`tools/nexigen-export/export_cli_test.cpp`) is an
automated end-to-end check: it writes a real session with the recorder library,
then runs the built `nexigen-export` binary as a child process and asserts exit
codes and output for every subcommand — usage errors, `list`/`inspect`/`info`
(both text and `--json`), schema-driven and opaque JSONL, event-time windows,
multi-channel selection, Perfetto, elementary video plus the timestamp sidecar,
MP4/MKV/unknown-format rejections, truncated-tail and corrupted-frame `verify`
diagnostics, relocated sessions, time-base resolution (a device native instant
through the hub to TAI/UTC, plus legacy-payload rejection), and MCAP (enabled,
or the documented `NEXIGEN_ENABLE_MCAP=OFF` failure). It runs in Release, Debug,
ASan, and TSan trees and needs no fixtures beyond the session it writes itself:

```bash
ctest --test-dir build -R nexigen_export_cli --output-on-failure
```

## Telemetry collector (`nexigen-recd`)

`nexigen-recd` records the suite log, metric, and trace services plus any configured
`com` event services into one session:

```bash
nexigen-recd --session-root /var/log/nexigen/sessions \
    --event-service Nexigen/Event/controls
```

Streams are enabled by default; `--no-logs`, `--no-metrics`, and `--no-traces`
disable them, and `--event-service` enables event capture for one service.
`--max-bytes` and `--retention-bytes` bound segments. With circular retention,
closed segments beyond the byte budget are removed as rotation proceeds. The
collector binds the session to the kernel boot token and appends `TimeSync` at
start and once per second, so recorded instants stay resolvable after rotation.
Run one destination per stream: running the collector next to `nexigen-logd`
stores the same telemetry twice.

Each event becomes one channel named `event.<app>` when the producer stamped an
application code, or `event.<service>` when it did not. The schema is
`nexigen.com.EventEnvelope`: the 72-byte `EventHeader` (including `app_id`)
followed by the opaque payload.

The collector blocks in a `com::WaitSet` on one listener per enabled stream plus
a 100 ms maintenance interval. Log and metric producers notify their companion
`<service>Event` services; the trace sink now does the same; event producers
notify the channel name. The interval drives the once-per-second `TimeSync` and
bounds shutdown latency, so idle collection does not poll the transport.

## Recorder self-observability, status, and event ingestion

`nexigen-recd` writes a durable JSONL self-log at `<session_dir>/recorder.jsonl`
for lifecycle, error, and degradation events and keeps its counters internal
(no self `MetricFrame` stream). Failures before session creation go to stderr as
`OBS-BOOT` diagnostics. The session manifest exposes the session directory to the
recorder, and the first successful time-base attach atomically updates
`session.json::time_base_epoch` while preserving the rest of the manifest.

The recorder publishes a fixed POD `RecorderStatus` (`RecorderState`
`Starting`/`Recording`/`Degraded`/`Stopped`, session id, heartbeat sequence,
stream mask, record/duplicate/gap/IO counters, time-base flag) every 500 ms on
`Nexigen/<run_id>/RecorderStatus` and the companion
`Nexigen/<run_id>/RecorderStatusEvent` notifier; consumers apply a 2 s TTL and
subscribe only to the run-scoped pair. Suite mode is selected by a non-empty
configuration `run_id` or a present `NEXIGEN_RUN_ID`; when both are present
they must match, empty/malformed values fail startup with `InvalidArgument`
before session creation, and no unscoped `Nexigen/RecorderStatus` fallback is
opened in suite mode. Only a standalone invocation with neither source may use
explicit unscoped status/service names. The first `Recording` sample follows
session creation, stream subscriptions, WaitSet readiness, and initial
TimeSync.

Configuration can be loaded with `--config <path>`; CLI flags override config
fields, `--no-events` opts out of event capture, and event capture is enabled by
default. `RecorderDaemonConfig` carries `time_base_segment`, `main_thread`
(default empty/inherit), `bg_thread` (default empty/inherit) and `lock_memory`
(default `false`); strict loading rejects invalid thread specs such as priority
200 with `InvalidArgument` and the daemon exits 1 before creating a session.
Startup applies `main_thread` and optional `mlockall` before session creation;
a required failure aborts with an stderr diagnostic and creates no session,
while a best-effort partial failure logs `event=thread_spec_warning thread=main
...` and continues. After session creation the self-log records
`runtime_placement` with `thread=main`, `rt_sched_applied`, `rt_sched_failed`
and `mlock_applied`; `lock_memory: false` skips `mlockall` and a failed enabled
call logs `event=mlockall_failed`. On the 100 ms tick the recorder attaches
through `TimeBaseReader` and appends `TimeBase` and `TimeSnapshot` records into
the open session via `TimeBaseSessionBridge`.

Frame deduplication is keyed by `(stream_kind, publisher_id)` from the transport
header: the first sample establishes a baseline, `sequence <= last` is skipped
as a duplicate, and a skip writes `IoxRingOverflow`. `LogFrame::dropped_counter`
remains a separate `StreamDiscontinuity` gap, and replayed frames keep their
original header and sequence. Event ingestion follows the schema-bearing
`EventProducer`/`EventHeader`/`SchemaAnnouncer` contract: announced schemas are
declared before the first record, payloads are stored verbatim as `ComPayload`,
legacy envelopes warn once, dedup/gaps are tracked per
`(service, app_id, producer_epoch)`, event time uses the canonical projection
when present, and malformed short headers are skipped without draining abort.

The bounded raw-frame `com::TelemetrySpool` is the emitter-side fail-open queue:
a file of 64-byte header/record headers with CRC-32C payloads, a 16 MiB default
budget and ring eviction, four per-producer SPSC shards of 32 slots, and a
`Live`/`Buffering`/`Replaying` state machine driven by the recorder heartbeat.
The spool format is version 2 with an 8 192-byte payload capacity so the
5 664-byte `MetricFrame` fits; an older/version-1 spool file is reinitialized
as a fresh ring instead of being replayed. Replayed frames keep their stored
`TransportHeader` and are published through the owning logger/metric sink with
one notification per chunk.
