# Design

## Context

See `proposal.md` for motivation. The platform daemons are COM-only infrastructure
components (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`,
`nexigen-phmd`) built in this repository. The existing building blocks already
fit the target model: run-scoped `Nexigen/<run_id>/{Log,Metrics,Tracing,Events,Schema}`
services, `Iceoryx2Logger`, `Iceoryx2MetricSink`, `EventProducer`/`EventHeader`/
`SchemaAnnouncer`, `MetricProvider` with low-level provider/sink registration,
`CompositeLogger`, `FileLogger`, `Scheduler`/affinity helpers, and the
`Recorder` storage library (COM-free).

Constraints from the repository rules that shape this design:
- Module ranks: `core 0`, `runtime/contracts/wire 1`, `chrono/com 2`,
  `logging/metrics/tracing 3`, `recorder/phm/sm 4`, `app/synchro 5`, `exec 6`.
  Same-rank includes are forbidden; `recorder` never links COM; `chrono` stays
  telemetry-free; `phm` is COM-gated; a new module/rank needs an ADR.
- `LogFrame` is 256 B, `MetricFrame` is 4488 B (both trivially copyable).
  `TransportHeader` is 40 B with `app_id`, `pid`, `publisher_id`, `sequence`.
- Telemetry profiles are standard JSON (`logging.json`, `metrics.json`,
  `tracing.json`) loaded environment-isolated by the EM; iceoryx2 sinks publish
  through the run-scoped service names derived from `NEXIGEN_RUN_ID`.
- Hot paths are wait-free and allocation-free; control-plane channels stay as
  they are.

## Goals / Non-Goals

**Goals:**
- One suite-level identity/profile contract for all RootFG daemons and the EM.
- One bounded raw-frame spool/replay mechanism shared by platform producers and
  wired into the standard iceoryx2 logger/metric sink without per-daemon
  duplication.
- Fail-open `recd` with a durable heartbeat status and deterministic ingestion
  deduplication/gap accounting.
- Per-daemon log/metric contracts and durable artifacts (`execution_manager.jsonl`,
  `chrono.jsonl`, `sm-audit.log`, `phmd-faults.log`) plus explicit trace/event
  boundaries.
- PHM `SecurityEvent` aligned with the schema-bearing event contract.

**Non-Goals:**
- `nexigen-hub` changes (excluded pending rework).
- Cross-level correlation keys beyond existing `run_id`/`app_id`/`pid`/device
  descriptors and the HW observability model (later passes).
- Adding spans to platform daemons in v1.
- Removing COM-free library cells from `quality/test-matrix.tsv`; only the
  infrastructure executables become COM-only.
- New telemetry daemons, changes to `nexigen-logd`/`metricsd`/`traced`/`export`,
  or an event spool for typed `Events` (S1 logging fallback is used for
  `SecurityEvent`).

## Decisions

### D1. Suite identity, telemetry profile, and `recd.json`

- `SuiteManifest` gains `exec_manager` (default `exec_manager`, same identifier
  validation as `app_id`, included in suite uniqueness) and a required
  `recorder` section. `RecorderConfig` is a cold-path value type in `exec` with
  `to_string`, formatter, and non-throwing JSON. Defaults:
  `session_root=<artifacts_path>/<suite_id>/sessions`, `max_segment_bytes=1 GiB`,
  `retention_bytes=0`, `logs/metrics/traces/events=true`, `video=false`,
  `video_services=[]`, `video_raw_services=[]`,
  `video_frame_buffer_bytes=4 MiB`.
  `recorder.process` must name an existing RootFG application. Any dependency
  edge to or from that process is rejected.
- EM generates `<artifacts_path>/<suite_id>/telemetry/{logging,metrics,tracing}.json`
  from `settings_path` after `settings_digests` verification, without reading
  telemetry environment variables from the EM process. No per-application
  `settings/` snapshot is created for RootFG apps. The profile path is derived
  from `suite.json` (`artifacts_path` + `suite_id`); no new metadata authority is
  needed, though `suite.json` may record the derived path for diagnostics.
- Launch argument matrix for RootFG apps:
  - every RootFG app: manifest `startup_configs[].args` + reserved `NEXIGEN_*`
    env + `--app-id <resolved id>`;
  - non-recorder RootFG daemons (`chronod`, `sm`, `phmd`, future daemons):
    additionally `--telemetry-settings <artifacts>/<suite>/telemetry`;
  - `recorder.process`: additionally `--config <instance_dir>/settings/recd.json`
    (no `--telemetry-settings`);
  - the `time_base.process` application: additionally
    `--segment <resolved manifest.time_base.segment>`;
  - no `--settings`/`--app-name` auto flags for RootFG; readiness uses
    `NEXIGEN_APP_NAME`/`--app-name` as today.
- EM writes `recd.json` from `RecorderDaemonConfig` (run-scoped service names,
  `app_name` from the app spec, resolved `time_base_segment`, `events` default
  `true`, session/retention/video fields). `recd` loads it with new `--config`
  (precedence config file then CLI overrides). This corrects the earlier idea
  draft default of `events=false`; `events=true` is the recorded decision.
- Optional recorder implementation: `ExecutionStateTracker` marks
  `recorder.process` optional; `StateClient` attempts it first on `RootFG:Startup`,
  launches mandatory RootFG processes without waiting for it, confirms the
  transition from mandatory readiness, keeps recorder failure out of
  `Undefined`/failed decisions, lets the normal restart policy retry it, and
  still stops it on `RootFG:Off`/suite stop.

### D2. Common raw-frame spool in `com`

- **Placement:** `nexigen::com::TelemetrySpool` and value types
  (`TelemetryStreamKind`, `TelemetrySpoolConfig`, `SpooledFrame`) live in
  `com` (rank 2, COM-only). `logging`/`metrics` (rank 3) include `com`;
  `recorder` (rank 4, COM-free) does not. No new module/rank is needed. The
  spool knows only `TransportHeader` and raw bytes; typed replay remains a
  callback of the owning sink/daemon.
- **Files:** configured `telemetry_spool_path` is a single file (default
  `<instance_dir>/telemetry-spool`; the parent directory must exist or the
  spool enters degraded mode). File header 64 B:

  | Offset | Size | Field |
  |---|---|---|
  | 0 | 4 | magic `0x4E585350` (`NXSP`) |
  | 4 | 2 | version `1` |
  | 6 | 2 | header_size `64` |
  | 8 | 2 | record_header_size `64` |
  | 10 | 6 | reserved |
  | 16 | 8 | max_bytes |
  | 24 | 8 | write_offset |
  | 32 | 8 | oldest_offset |
  | 40 | 8 | next_spool_seq |
  | 48 | 8 | dropped_total |
  | 56 | 8 | replayed_total |

  Record header 64 B: `magic(4)=0x4E585352`, `version(2)=1`, `stream_kind(1)`,
  `flags(1)`, `spool_seq(u64)`, `TransportHeader(40)`, `payload_size(u32)`,
  `payload_crc32c(u32)`, followed by raw payload bytes. Payload starts at an
  8-byte aligned offset. A record never spans the end-of-file wrap: the
  remaining tail is skipped and the next record starts at offset 0. The writer
  updates `oldest_offset` and `dropped_total` when evicting records; on start
  the spool scans for the oldest valid record, skipping a corrupt/truncated
  tail, and never replays CRC-invalid payloads.
- **Concurrent queue:** the recording path rotates through a fixed set of
  per-producer-thread shards. `kSpoolProducerShards = 4` (log worker, metric
  worker, primary tick logger, spare/other); each shard is a `runtime`
  SPSC ring of `32` slots of a fixed `SpoolFrame`:
  `alignas(8) { TelemetryStreamKind kind; TransportHeader header; uint32_t payload_size; std::array<std::byte, 4608> payload; }`.
  `4608 > sizeof(MetricFrame)=4488`; `logging`/`metrics` static_assert their
  frames fit. Each shard and the head/tail counters are `alignas(64)` to avoid
  false sharing:
  - producer: loads consumer `head` with `memory_order_acquire`, writes slot,
    stores `tail` with `memory_order_release`;
  - consumer (background spool thread): loads `tail` with
    `memory_order_acquire`, reads slot, stores `head` with `memory_order_release`;
  - statistics (`appended`, `replayed`, `dropped`) are `std::atomic<uint64_t>`
    with `memory_order_relaxed`;
  - mode/availability state is `std::atomic<SpoolMode>` (`Live`, `Buffering`,
    `Replaying`) normally loaded with `memory_order_acquire` and stored with
    `memory_order_release`; the mode-transition stores in the background
    service loop and the `live_publishers` publication lease use
    `memory_order_seq_cst` loads/stores/add/sub so a transition cannot race a
    live publisher entering or leaving the lease. Transition is always done by
    the background thread from a daemon-tick readiness observation. A full shard
    drops the new frame by `fetch_add(1, relaxed)` and never blocks.
  Per-shard memory ≈ `32 × (4608 + ~64) ≈ 150 KiB`; four shards ≈ `600 KiB`
  fixed per daemon plus the 16 MiB file budget.
- **Modes and replay:** a daemon subscribes to `RecorderStatus` (500 ms
  heartbeat, 2 s TTL) and calls `spool.set_recorder_ready(bool)` from its
  existing tick. `Live`: `observe_frame` returns immediately (no file I/O).
  Missing/stale heartbeat → `Buffering`: frames are enqueued and the background
  worker appends them to the ring file. Fresh heartbeat with buffered records →
  `Replaying`: worker drains the file in ascending `spool_seq` order and invokes
  the registered raw-frame replay callback (the owning sink publishes with the
  stored `TransportHeader` unchanged, notifying once per chunk of up to 64
  frames). New frames during `Replaying` continue to append; once the reader
  catches up with the writer the mode returns to `Live`. Heartbeat loss pauses
  replay and returns to `Buffering`.
- **Sink hook:** `Iceoryx2Logger`/`Iceoryx2MetricSink` accept an optional
  borrowed `com::TelemetrySpool*` (not part of JSON config; bound on the cold
  path). After stamping `TransportHeader` (including `publisher_id` and
  `sequence`), the worker invokes non-virtual `spool->observe_frame(...)`;
  `spool` exposes the raw-frame publish callback that the logger/sink binds to
  its typed publisher. A null tap leaves the existing code path intact.
  Spool degradation (open/write failure, overflow) increments counters and
  emits a rate-limited `telemetry_mirror_degraded`/`telemetry_spool_overflow`
  log on the owning daemon's logging contour.

### D3. `nexigen-recd`

- **Config loader:** `RecorderDaemonConfig` moves from CLI-only construction to
  a JSON loader (`--config <path>`), preserving existing CLI flags as overrides
  and adding `--no-events`; `FlagOptions` is expanded. `RecorderDaemonConfig`
  gains `time_base_segment` (JSON pair, diagnostics, tests).
- **Self-log:** `SessionWriter` gains a `session_dir()` accessor.
  `nexigen-recd` opens `<session_dir>/recorder.jsonl` immediately after session
  creation and writes JSON lines for lifecycle/error/degradation events; before
  that, failures are `OBS-BOOT` stderr lines. The recorder owns its counters
  (`records_written`, `duplicates_skipped`, `gaps_written`, `io_errors`,
  `time_base_attached`) and publishes no self `MetricFrame`.
- **`RecorderStatus`:** new headers in `nexigen::recorder`
  (`recorder_status.hpp`, `recorder_state.hpp`): fixed POD (`core::Message`)
  with version, `RecorderState` (`Starting`/`Recording`/`Degraded`/`Stopped`),
  fixed session-id buffer, `heartbeat_seq`, `started_mono_ns`, `stream_mask`,
  record/duplicate/gap/io counters, and `time_base_attached`. Full conversion set
  (`to_string`/`from_string` for the enum, ADL JSON, formatter).
  Publication uses `com::Publisher<RecorderStatus>` + companion
  `com::EventNotifier` only on `Nexigen/<run_id>/RecorderStatus` and
  `Nexigen/<run_id>/RecorderStatusEvent` (no unscoped fallback in suite mode),
  with `PublishSubscribeOptions` of `max_subscribers=4`, `history_size=1`.
  First `Recording` is published after
  session creation, stream subscriptions, WaitSet readiness, and initial
  `TimeSync`; heartbeat every 500 ms from the maintenance cycle; consumers apply
  a 2 s TTL. EM readiness remains `ApplicationStateReporter`.
- **Late time base:** `recd` keeps its `WaitSet` loop; on the 100 ms tick it
  reads `TimeBaseReader` for `time_base_segment` and drives
  `TimeBaseSessionBridge` to append `TimeBase`/`TimeSnapshot` records to the
  open session. The first successful attach calls new
  `SessionWriter::bind_time_base_epoch`, which atomically rewrites
  `session.json` (preserving the rest of the manifest) so the common session
  names its time-base epoch. No `TimeBaseClientConfig` is required.
- **Frame dedup:** a fixed-size table keyed by `(stream_kind, publisher_id)`
  stores `{baseline, last_sequence}`. First sample sets baseline; `sequence <=
  last` increments `duplicates_skipped` and is skipped; `sequence > last + 1`
  writes `GapMarker{IoxRingOverflow}` before the record; `RecordHeader.sequence`
  is the transport sequence. `LogFrame::dropped_counter` deltas remain a
  separate `StreamDiscontinuity` gap (`lost_before()` is not a gap source).
  Replay frames keep the original header and are naturally deduplicated.
- **Event contract:** `Events` ingestion subscribes to run-scoped `Events` and
  `Schema`. `SchemaDescriptor` announcements are embedded as `SchemaDeclare`
  with per-type channels before the first record; event payloads are stored
  verbatim as `ComPayload` (header not re-serialized). Generic envelopes remain
  only as a one-time-warned legacy path. `EventGapTracker` keys by
  `(service, app_id, producer_epoch)`: new epoch resets baseline, duplicate
  sequences are skipped, gaps write `IoxRingOverflow`. `event_ns` is the
  canonical projection when present, else `ingest_timestamp_ns`; a sample whose
  header is shorter than `EventHeader` is skipped without breaking the drain.
  `events` defaults to `true`; `--no-events` opts out.

### D4. `nexigen-exec` and logging/metrics sinks

- **Telemetry profile:** EM reads `<artifacts_path>/<suite_id>/telemetry/logging.json`
  directly for its logging settings; `stop`/`status` reuse it or fall back to
  `<cwd>/.nexigen-exec/`; single-instance commands use the fallback. Its own
  metrics transport publishes on run-scoped `Nexigen/<run_id>/Metrics` with
  `app_id=exec_manager`. It preserves existing manifest-level/identity overrides
  and background-core logger placement.
- **Fork-safe composite mirror:** `FileLogger` and `Iceoryx2Logger` gain a
  non-terminal `suspend()`/`resume()` lifecycle (distinct from terminal
  `quiesce()`), and `CompositeLogger` folds them for members that support it:
  `suspend()` flushes accepted records, joins workers, releases transport
  handles; `resume()` recreates workers with the original config. The EM calls
  suspend before every `fork` and resumes in the parent. No worker or transport
  handle is inherited by children.
- **Log replay/live:** after heartbeat `Recording`, supervisor flushes
  `execution_manager.jsonl`, takes `cut` at the last complete line, replays
  `[0, cut)` as `LogFrame`s (`mono_ns`→`timestamp_ns`, `app_id=exec_manager`,
  `pid=current`, `thread_id`/level from JSON, payload ≤211 B, `context_id=0`,
  `version` current, `dropped_counter=0`, replay `publisher_id` fixed and
  `sequence` = line number) in bounded chunks on supervisor ticks, then enables a
  live `CompositeLogger<FileLogger, Iceoryx2Logger>` mirror with
  `app_id=exec_manager`. CLI records before the cut replay; later CLI records
  stay durable-only. Degradation/completion logs as specified.
- **Metrics:** keep `ExecutionManagerMetrics` on meter `exec`/`1.0.0`,
  zero-interval/single-threaded, provider capacities extended for the new
  aggregate counters (`app_launch`, `app_exit`, `app_failure`,
  `restart_scheduled`, `state_transition`, `state_transition_failure`,
  `suite_restart`, `suite_fail`, `telemetry_mirror_failures`,
  `telemetry_spool_dropped`). Early metrics use the common raw-frame format in
  `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` (16 MiB default,
  `app_id=exec_manager`), replayed in chunks after heartbeat and then live.
- **Traces/events:** T1 no spans; `tracing.json` ignored for EM telemetry;
  `ProcessLifecycleEvent` remains the PHM control channel, no EM
  `Events` stream.

### D5. `nexigen-chronod`

- `chronod` stops creating `SessionWriter`/`TimeBaseSessionBridge`; its durable
  history is `chrono.jsonl`. `record_session_path` stays parseable for
  compatibility, is marked deprecated, and logs one warning when non-empty.
- It receives `--app-id`/`--telemetry-settings`; it builds its logging and
  metrics providers from the suite profile via low-level adapters and binds the
  common spool tap. Meter `chronod`/`1.0.0` instruments are created before the
  transport opens: counters `publish_total`, `clock_read_failures_total`,
  `domain_bind_failures_total`, `history_entries_total`,
  `history_write_failures_total`, `telemetry_mirror_failures_total`,
  `telemetry_spool_dropped_total`, `telemetry_replay_records_total`; gauges
  `domains_bound`; histograms `publish_latency_ns`, `domain_uncertainty_ns`;
  state gauges `time_base_status` (`NotReady`/`Ready`/`Degraded`/`Lost`) and
  `sync_mode` (`Standalone`/`PtpSynced`/`Holdover`). History counts come from a
  small telemetry-free counter wrapper (`HistorySink`) in the daemon or
  counter accessors in `TimeBaseHistoryWriter`; uncertainty is read from the
  published block. Harvest/replay runs on the publish tick with zero-interval
  provider (no new RT thread).
- Telemeters/loggers/spool are created before `apply_daemon_runtime`/`mlockall`
  (or get background affinity); `mlockall` failure remains a warning. Logs use
  the defined lifecycle/domain/history/runtime/telemetry event names; OBS-BOOT
  before logger. `--once` creates no telemetry/spool. No spans and no `Events`
  stream; time-base status/history stay in shared memory and `chrono.jsonl`.

### D6. `nexigen-sm`

- `TransitionAudit` default path becomes `<instance_dir>/sm-audit.log` when
  `NEXIGEN_INSTANCE_DIR` is non-empty, else `/tmp/nexigen-sm-audit.log`, with
  explicit `--audit-log` winning. Each `TransitionRecord` is also encoded into
  a compact `LogFrame` (`event=transition group=... from=... to=... requester=...
  result=...`, payload clipped to 211 B, `app_id` = CLI identity, `pid`
  current) fed to `Iceoryx2Logger` + spool tap. The audit format is extended to
  journal final `drive_pending` outcomes (EM errors/timeouts, forced
  `SafeState`/`Off`) alongside the initial arbitration result.
- Metrics stay on meter `sm`/`1.0.0`. Existing `SmMetrics` fields map to
  `sm.last_transition_duration_us`/`sm.arbitration_latency_us` (Gauge) and the
  three counters; new counters `sm.transition_requests_total`,
  `sm.transition_failures_total`, `sm.audit_dropped_total`,
  `sm.telemetry_mirror_failures_total`, `sm.telemetry_spool_dropped_total`,
  `sm.telemetry_replay_records_total`. The daemon ticks its existing WaitSet
  with `metrics_flush_interval_ms` (bounded below by the 200 ms WaitSet
  timeout) and performs synchronous harvest/publish via low-level
  `MetricProvider`/`Iceoryx2MetricSink` from the suite profile; no new RT
  thread. Telemetry workers are initialized before `configure_realtime`/
  `mlockall` or get background affinity.
- `SmManifest` gets `telemetry_spool_path`/`telemetry_spool_max_bytes`
  (16 MiB default, validation). No spans, no `tracing.json` use, no typed SM
  `Events` stream; control-plane health/state/trigger/EM channels remain separate
  (run-scoped names in `run-scoped-platform-channels`, `SM/Status` snapshot in
  `platform-status-snapshots`).

### D7. `nexigen-phmd`

- `PhmManifest` gets the same spool fields with validation/serialization.
  Default fault log path is `<instance_dir>/phmd-faults.log` when
  `NEXIGEN_INSTANCE_DIR` is set else `/tmp/nexigen-phmd-faults.log`; explicit
  `--fault-log` wins; `--verify-fault-log` is offline and creates no telemetry.
  Fault storage failures (`open`/write) and `FaultStorage::dropped()` become
  warning logs and counters. Every `FaultRecord` is also mirrored as a
  `LogFrame` (`event=fault kind=... process_index=... checkpoint_id=...
  timestamp_ns=...`, `app_id=PHMD`) through the logging profile + spool.
- **SecurityEvent:** `phm` exposes `security_event_schema.hpp` with
  `security_event_schema()` returning `SchemaDescriptor`
  (`name="nexigen.phm.SecurityEvent"`, `encoding="nexigen.pod.v1"`, fields
  derived from `offsetof`/`sizeof`: `kind` u8 + padding, `process` char[32],
  `pid` u32, `uid` u32; CRC via `make_schema_descriptor`) and
  `security_event_code = 0x50484D01U`. `phmd` creates
  `com::EventProducer<SecurityEvent>` on run-scoped `Events` (`app_id=PHMD`)
  and `com::SchemaAnnouncer` on `Schema` at startup before any claim can be
  rejected. Legacy `Nexigen/PHM/Security`/`EventNotifier` code is removed.
  Every rejected claim also emits the S1 warning log `event=security_event
  kind=... process=... pid=... uid=...` through the logging/spool contour; a
  publish failure logs `security_event_publish_failed` and increments
  `phmd.security_event_publish_failures_total` without stopping supervision.
- Metrics on meter `phmd`/`1.0.0`, low-level provider/sink from suite
  `metrics.json`, synchronous harvest on the alive tick (no new RT thread):
  counters `supervision_ticks_total`, `checkpoints_accepted_total`,
  `checkpoint_rejections_total`, `faults_total` and per-kind
  `faults_alive/logical/deadline/unknown_group_total`, `faults_dropped_total`,
  `fault_log_write_failures_total`, `recovery_dispatches_total`,
  `recovery_failures_total`, `recovery_rejected_total`,
  `recovery_ack_timeouts_total`, `watchdog_feeds_total`,
  `watchdog_triggers_total`, `security_events_total`,
  `security_event_publish_failures_total`, `telemetry_mirror_failures_total`,
  `telemetry_spool_dropped_total`, `telemetry_replay_records_total`; gauges
  `processes_supervised`, `processes_expired`.
- Telemetry runtime, including the `SchemaAnnouncer` worker, is initialized
  before `configure_realtime` or gets explicit background affinity;
  `FaultStorage` keeps `effective_thread_spec(fault_storage_thread, bg_thread)`.
  Failed `configure_realtime` RT setup aborts startup before supervision; future
  configurable `main_thread`/`bg_thread`/`lock_memory` belongs to
  `rootfg-daemon-runtime-placement`. No spans, no `tracing.json` use;
  run-scoped claim/recovery/ack/EM commands/ExecutionState/watchdog remain
  control-plane and are not duplicated.

### D8. Layering, testing, and observability ownership

- **Module changes:** new public headers in `com` (`telemetry_spool*.hpp`,
  `telemetry_stream_kind.hpp`) are rank 2 and have no upward includes;
  `logging`/`metrics` add only optional pointers/callbacks to `com` types.
  `recorder` adds `recorder_status.hpp`/`recorder_state.hpp` (core-only POD;
  COM publication lives in COM-gated daemon/tool code), `phm` adds
  `security_event_schema.hpp` (includes `com/schema/schema_descriptor.hpp`,
  allowed because `phm` is COM-gated rank 4). No new module, no rank change,
  no `contracts` expansion.
- **Observability embedding:** tool/daemon runtime layers own logger/provider/
  sink/spool wiring; data-plane libraries (`chrono`, `recorder` storage, `phm`
  supervision) stay telemetry-free. Event/metric owners are unique per daemon:
  logs via logging frames, metrics via each daemon meter, events only `phmd`,
  spans none. Runtime failure paths count the metric first and then emit the
  bounded episode log.
- **Tests:** unit tests for spool format/queue/CRC/mode machine and allocation
  traps; sink tap/replay tests; recorder self-log/status/config/dedup/event
  contract/late-attach tests; per-daemon CLI/identity/metric/log tests;
  `tools/nexigen-phmd/identity_test.sh` and chronod smoke/cli updates; scenario
  bindings and coverage floors; layering/header-cost gates updated.

## Risks / Trade-offs

- **Frames lost at the heartbeat-loss edge** → detection TTL is 2 s; frames
  sent during that window may be lost and remain visible as sequence gaps /
  `IoxRingOverflow`; spool begins buffering immediately on stale heartbeat.
- **Replay duplication / gaps on recorder death** → `recd` dedups by
  `(publisher_id, sequence)` and records gaps; spool replays original headers
  without renumbering.
- **Always-on spool disk writes could slow telemetry workers** → spooling is
  inactive in `Live` mode; buffering writes happen on a background thread with
  fixed shards; the tap never blocks or allocates and drop counters make
  overflow observable.
- **Fork with transport handles** → both composite member workers and handles
  are suspended/released before `fork`; without this iceoryx2 handles/threads
  could be inherited. Suspend is tested with allocation traps and sanitizer
  fork tests.
- **`SecurityEvent` loss without event spool** → S1 warning log through
  logging/spool keeps the finding durable/replayable; typed event loss is
  visible via publish-failure counter and log. S2 event spool can be added later
  without changing the contract.
- **Schema drift / backward compatibility** → `SecurityEvent` descriptor derives
  offsets from the struct and is covered by a layout test; legacy PHM endpoints
  are removed with tests/docs updated; `RecorderDaemonConfig::events` default
  change is documented as breaking and `--no-events` restores old behavior.
- **COM-free regression** → five executable targets become COM-only; a COM-free
  configure/build test asserts they are absent while library cells still build.
- **Metric capacity/cardinality** → all instruments are registered at startup
  with fail-fast naming; low-cardinality names exclude dynamic labels except
  bounded group names; provider capacities are raised consistently.

## Migration Plan

1. Add `com` spool vocabulary/spool/queue/file driver with tests and packing.
2. Add `RecorderStatus`/`RecorderState`, `recorder.jsonl` accessor, config
   loader, `--no-events`, late time-base binding, dedup and typed event
   ingestion in `recorder`.
3. Add optional spool tap/replay to `Iceoryx2Logger` and `Iceoryx2MetricSink`,
   and suspend/resume to `FileLogger`/`Iceoryx2Logger`/`CompositeLogger`.
4. Extend `SuiteManifest` (`exec_manager`, `recorder`), telemetry profile
   generation, `recd.json`, RootFG args/segment, optional recorder tracker and
   StateClient gating; make infrastructure targets COM-only.
5. Wire `exec` logging profile/replay/live mirror, fork-safe suspension, and
   metrics catalogue/early spool.
6. Wire `chronod` telemetry, metric catalogue, spool, deprecated
   `record_session_path`, and telemetry-before-RT ordering.
7. Wire `sm` audit mirror/final outcomes, metric catalogue, spool, and
   WaitSet/tick publication.
8. Wire `phmd` fault log mirror/path, metrics catalogue, spool, and
   `SecurityEvent` EventProducer/schema/S1 fallback.
9. Update scenarios, CLI/smoke/identity tests, docs/GLOSSARY, quality gates;
   validate COM/COM-free matrices per repository build rules.

Rollback: each stage is independently revertible; `SecurityEvent` consumers
should switch to the run-scoped Events/schema path together with the PHM
change, and `chronod` session removal is paired with `recd` late binding so no
session dataset is lost.

## Open Questions

- Cross-level correlation (`run_id`/`instance_id`/`trace_id`/`span_id`/device)
  and HW observability boundaries remain outside this change (platform signaling
  already uses run-scoped services and existing frame identities).
- Final provider capacity defaults for the new metric instruments are an
  implementation calibration in tasks/specs; the fail-fast contract and exact
  metric names are fixed here.
