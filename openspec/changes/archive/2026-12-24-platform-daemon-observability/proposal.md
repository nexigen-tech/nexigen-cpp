# Proposal

## Why

The platform daemons (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd`) currently publish observability through incompatible channels: RootFG daemons receive neither a stable `app_id` nor a shared telemetry profile, `chronod` owns a separate recorder session, `sm` metrics never reach the metrics transport, `phmd` `SecurityEvent` bypasses the `EventHeader`/schema contract, and there is no fail-open buffering when the optional recorder is absent. This change promotes the platform portion of the `platform-hw-apps-observability` idea into an implementable contract so one `.nxrec` session holds a uniform, correlated platform timeline without gating suite startup on `recd`.

## What Changes

- **RootFG identity and telemetry configuration.** `SuiteManifest` gains `exec_manager` (default `exec_manager`, included in suite identifier uniqueness) and a required `recorder` section. The EM generates one suite telemetry profile at `<artifacts_path>/<suite_id>/telemetry/` (`logging.json`, `metrics.json`, `tracing.json`, environment-isolated), passes `--app-id` to every RootFG daemon and `--telemetry-settings` to non-recorder RootFG daemons, passes `--segment` automatically to the `time_base` process, and writes `<instance_dir>/settings/recd.json` launched as `recd --config <path>`.
- **Fail-open `recd`.** `recorder.process` remains required and must be a RootFG application, but is optional for RootFG readiness: it is launched first best-effort, dependency edges to/from it are rejected, `RootFG:Startup` does not wait for it, and `chronod` does not depend on it. Infrastructure executables become COM-only.
- **Common raw-frame spool and replay.** A new bounded ring spool in `com` records raw `LogFrame`/`MetricFrame` frames with their original `TransportHeader` when `recd` is unavailable (or during replay), replays them in `spool_seq` order once `RecorderStatus` reports a fresh `Recording` heartbeat, and resumes live publication after drain. `Iceoryx2Logger` and `Iceoryx2MetricSink` gain an optional tap/replay hook; overflow drops are counted and visible, and `recd` deduplicates by `(publisher_id, sequence)`.
- **`nexigen-recd` self-observability and ingestion.** Durable `<session_dir>/recorder.jsonl`, run-scoped `RecorderStatus` heartbeat (500 ms, TTL 2 s), `--config` loader with CLI precedence, `events` enabled by default with `--no-events`, frame dedup/gap accounting per `(stream_kind, publisher_id)`, typed event ingestion via `EventProducer`/`EventHeader`/`SchemaAnnouncer`, legacy envelope warning, and late time-base binding via `TimeBaseReader` + `TimeBaseSessionBridge`.
- **`nexigen-exec` observability.** Suite profile consumption, log replay of `[0, cut)` as `LogFrame` followed by a live `CompositeLogger<FileLogger, Iceoryx2Logger>` mirror with fork-safe suspend/resume, early metrics spool, the expanded `exec.*` metric catalogue, no spans, and no `Events` stream.
- **`nexigen-chronod` observability.** Remove the separate `chronod` `.nxrec` session; `record_session_path` is deprecated and ignored with a warning; add the full `chronod.*` metric catalogue, bounded spool/replay, telemetry initialization before RT setup/`mlockall`, and no spans or `Events` stream.
- **`nexigen-sm` observability.** Durable `sm-audit.log` with default `<instance_dir>/sm-audit.log` (fallback `/tmp/nexigen-sm-audit.log`), `LogFrame` mirror of each `TransitionRecord`, final `drive_pending` outcomes in the audit, the full `sm.*` metric catalogue published on the tick through the low-level provider/sink, and no spans or duplicate control-plane streams.
- **`nexigen-phmd` observability.** Durable `phmd-faults.log` with default `<instance_dir>/phmd-faults.log` (fallback `/tmp/nexigen-phmd-faults.log`), `LogFrame` mirror of `FaultRecord`, `SecurityEvent` migrated to `EventProducer<SecurityEvent>` + `EventHeader` + `SchemaAnnouncer` with a public schema descriptor helper and canonical event code, S1 warning-log fallback through the logging/spool contour, the full `phmd.*` metric catalogue, and unchanged control-plane channels.
- **BREAKING:** legacy `Nexigen/PHM/Security`/`Nexigen/PHM/SecurityEvent` publisher+notifier is removed in favour of run-scoped `Events`/`Schema`; `RecorderDaemonConfig::events` default changes to `true`; `chronod` no longer creates its own session; RootFG foundation argv now includes `--app-id`/`--telemetry-settings`; infrastructure executables are no longer built in COM-free configurations.

## Capabilities

### New Capabilities
- `com/telemetry-spool`: bounded binary raw-frame spool format, wait-free capture tap, `RecorderStatus`-gated replay/drain state machine, and sink/logger hook contract.
- `exec/telemetry`: execution manager metric catalogue, early metrics spool, telemetry profile consumption, and explicit no-spans/no-events boundary.
- `chrono/chronod-observability`: time-base daemon telemetry profile, metric catalogue, logs, spool/replay, removal of the separate session, and no-spans/no-events boundary.
- `phm/observability`: PHM daemon telemetry profile, fault log path and mirror, metric catalogue, spool/replay, and control-plane boundary.

### Modified Capabilities
- `exec/app-suite`: `exec_manager`, required `recorder` section, suite telemetry profile, RootFG identity/telemetry arguments, automatic `--segment`, and COM-only foundation executables.
- `exec/root-function-group`: optional non-gating recorder process, dependency validation, launch ordering, and RootFG readiness rules.
- `exec/state-client`: best-effort recorder launch/stop and non-gating readiness handling.
- `exec/logging`: suite telemetry profile path, durable log replay/live mirror, and fork-safe composite logger suspension.
- `logging/iceoryx2-logger`: optional raw-frame spool tap and replay publication.
- `metrics/iceoryx2-metric-sink`: optional raw-frame spool tap and replay publication.
- `logging/composite-logger`: suspend/resume across fork for mirrored members.
- `recorder/telemetry-capture`: self-log, `RecorderStatus`, config loader, late time-base binding, frame dedup, and typed event contract.
- `sm/telemetry`: audit mirror/final outcomes, metric publication catalogue, spool/replay, and trace/event boundary.
- `sm/manifest`: `telemetry_spool_path` and `telemetry_spool_max_bytes`.
- `phm/identity`: `SecurityEvent` moves to `EventProducer`/run-scoped `Events` with schema announcement and S1 fallback.
- `phm/manifest`: `telemetry_spool_path` and `telemetry_spool_max_bytes`.
- `packaging`: platform infrastructure executables are COM-only and omitted from COM-free configurations.

## Impact

- **Modules/executables:** `com` gains the spool type and hook; `logging` and `metrics` gain the optional spool tap and replay path; `recorder` exports `RecorderStatus` and `recorder.jsonl` session-directory access; `exec`, `chronod`, `sm`, and `phmd` tools gain telemetry wiring and metric instruments; `chrono`, `phm`, `sm`, and `recorder` libraries stay free of direct telemetry dependencies where they are today (`phm` adds only a pure schema descriptor helper). A COM-enabled build is required for all five infrastructure executables.
- **Wire/contracts:** `RecorderStatus`/`RecorderState` PODs in `nexigen::recorder`; `SecurityEvent` schema descriptor + canonical event code in `nexigen::phm`; no `contracts` expansion; run-scoped services `Nexigen/<run_id>/RecorderStatus` (+ event), `Nexigen/<run_id>/Events`/`Schema`; legacy PHM security services removed.
- **Performance/latency:** hot paths remain wait-free/allocation-free. Spool enqueue is a bounded SPSC ring push (no allocation, locks, formatting, or virtual dispatch) on existing telemetry worker threads; disk writes and replay run on background threads with `bg_thread` affinity. Metric recording stays wait-free at existing instruments; harvesting runs synchronously on existing daemon ticks or provider workers (zero-interval providers remain single-threaded where required). Memory footprint adds one 16 MiB default spool budget per daemon, fixed per-shard queue storage (4 shards × 32 entries × max 4608-byte frames), and the existing logger/provider capacities extended with the listed instruments.
- **Tests/docs:** new/updated capability tests (`com` spool, `recorder`, `exec`, `chrono`, `sm`, `phm`), scenario bindings, identity/smoke/CLI tests (`tools/nexigen-phmd/identity_test.sh`, `time-base` smoke/cli tests), and docs (`docs/architecture.md`, `docs/recorder.md`, PHM/SM/time-base docs, `GLOSSARY.md`/`GLOSSARY_RUS.md`).

See amendment.md for successor archive fact corrections.
