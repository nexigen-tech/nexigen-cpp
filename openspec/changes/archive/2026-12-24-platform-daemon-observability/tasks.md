# Tasks

## 1. Common spool and sink hooks (`com/telemetry-spool`, logging/metrics hooks)

- [x] 1.1 Add `com::TelemetryStreamKind` with `to_string`/`from_string`, ADL JSON, formatter and conversion tests.
- [x] 1.2 Add `com::TelemetrySpoolConfig` (`path`, `max_bytes` default 16 MiB, validation) with JSON/diagnostics and hostile-input tests.
- [x] 1.3 Implement `com::TelemetrySpool` file header/record format, CRC-32C validation, ring eviction/drop accounting, scan/repair and record replay reader; run the file format walk with allocation traps on the tap path.
- [x] 1.4 Implement fixed per-producer SPSC shards (4 shards × 32 slots × 4608 B, `alignas(64)` indices, acquire/release ordering, relaxed counters) and background writer; add concurrency/sanitizer tests and static assertion that payloads stay within 4608 B.
- [x] 1.5 Implement the `Live`/`Buffering`/`Replaying` state machine with heartbeat readiness input, ordered chunked replay (≤64 records), append-during-replay, heartbeat-loss pause and counters; cover every scenario with unit tests.
- [x] 1.6 Add optional borrowed `com::TelemetrySpool*` tap and stored-header replay to `Iceoryx2Logger` and `Iceoryx2MetricSink`; verify null-tap compatibility, original `publisher_id`/`sequence` on replay, allocation-free tap path and single notify per chunk.
- [x] 1.7 Add `logging::FileLogger`/`Iceoryx2Logger`/`CompositeLogger` non-terminal `suspend()`/`resume()` lifecycle distinct from `quiesce()`; test accepted-record drain, released handles, worker recreation, diagnostics and fork safety (no inherited thread/handle).
- [x] 1.8 Add scenario tests/bindings for spool file/format, sink tap and composite suspend requirements.

## 2. Recorder self-observability and ingestion (`recorder/telemetry-capture`)

- [x] 2.1 Add `RecorderStatus`/`RecorderState` in `nexigen::recorder` with fixed POD layout, conversion set and round-trip/hostile JSON tests.
- [x] 2.2 Add `SessionWriter` session-directory accessor and `bind_time_base_epoch` atomic manifest update; test manifest preservation and epoch visibility.
- [x] 2.3 Implement `<session_dir>/recorder.jsonl` self-log, pre-session `OBS-BOOT` stderr diagnostics, internal counters and no self `MetricFrame` stream; test lifecycle/error/crash visibility scenarios.
- [x] 2.4 Implement `RecorderStatus` publisher + companion notifier on run-scoped services (`max_subscribers=4`, `history_size=1`), first `Recording` after initialization/TimeSync, 500 ms heartbeat/TTL 2 s; test readiness/status behavior (standalone no-config fallback remains per base spec).
- [x] 2.5 Add `--config` JSON loader with config→CLI precedence, `time_base_segment` field, `--no-events`, expanded `FlagOptions`, updated defaults (`events=true`) and failure-before-session tests.
- [x] 2.6 Implement late time-base attach via `TimeBaseReader` + `TimeBaseSessionBridge` on 100 ms tick and `time_base_attached` status; test attach/non-attach scenarios.
- [x] 2.7 Replace frame gap source with `(stream_kind, publisher_id)` sequence table (`record_header.sequence`, duplicate skip, `IoxRingOverflow`, `StreamDiscontinuity` from `dropped_counter`, no `lost_before`), preserving replay headers; add tests for every scenario.
- [x] 2.8 Implement typed event ingestion contract: schema-bearing verbatim `ComPayload`, `SchemaAnnouncer` schema embedding, legacy envelope warning once, dedup/gaps per `(service, app_id, producer_epoch)`, canonical/ingest event time, malformed short-header skip; update event capture tests and docs.
- [x] 2.9 Verify `recd` readiness/status tests and “No enabled stream” behavior with new `events` default and `--no-events`.

## 3. Suite identity/profile/optional recorder (`exec/app-suite`, `exec/root-function-group`, `exec/state-client`, `packaging`)

- [x] 3.1 Add `SuiteManifest.exec_manager` (default `exec_manager`, validation/round-trip/diagnostics) and include it in suite identifier uniqueness tests.
- [x] 3.2 Add `RecorderConfig`/required `recorder` section parsing/validation/defaults including `events=true`, `time_base_segment` resolution, dependency isolation rules and serde diagnostics tests.
- [x] 3.3 Generate `<artifacts_path>/<suite_id>/telemetry/{logging,metrics,tracing}.json` environment-isolated after `settings_digests` and before detached supervisor; ensure no RootFG app snapshot; add generation/isolation tests.
- [x] 3.4 Generate `<instance_dir>/settings/recd.json` (run-scoped names, `app_name`, `time_base_segment`, recorder fields), reject empty/invalid suite `run_id`, and launch recorder with `--config`; test defaults/error paths.
- [x] 3.5 Update RootFG launch arguments: `--app-id` for all, `--telemetry-settings` for non-recorder daemons, `--segment` for `time_base.process`, no `--settings`/`--app-name`; update strict CLI parsers and launch tests.
- [x] 3.6 Mark `recorder.process` optional/non-gating in `ExecutionStateTracker`, change StateClient RootFG start order/confirmation/stop behavior and background retry; add scenarios for launch failure, missing readiness, mandatory gating and stop.
- [x] 3.7 Make `nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd` COM-only targets; update CMake lists/tests and add COM-free configure/build check that omits them; leave global matrix untouched.

## 4. Execution manager observability (`exec/logging`, `exec/telemetry`)

- [x] 4.1 Read suite telemetry profile for execution_manager logging, implementing profile/fallback selection, level precedence, operational fields, identity override and suite background pool; update level/path tests.
- [x] 4.2 Implement durable log replay `[0, cut)` as `LogFrame` (field mapping, deterministic replay publisher/sequence, bounded supervisor-tick chunks, whole-line cut) and live `CompositeLogger<FileLogger, Iceoryx2Logger>` mirror with `app_id=exec_manager`; test pre-cut/post-cut records and degradation/completion events.
- [x] 4.3 Wire fork-safe composite suspend/resume into all supervisor fork paths; verify durable records, no inherited threads/handles and sanitizer fork tests.
- [x] 4.4 Extend `ExecutionManagerMetrics` provider capacities and register the new aggregate counters on meter `exec`/`1.0.0`; instrument launch/exit/failure/restart/state/suite/telemetry events; preserve zero-interval single-threaded harvest and fail-fast registration tests.
- [x] 4.5 Implement early metrics spool `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` using the common raw-frame format and replay-after-heartbeat then live; add overflow/degradation tests.
- [x] 4.6 Add exec identity/profile tests, trace/event boundary tests and scenario bindings.

## 5. `nexigen-chronod` observability (`chrono/chronod-observability`)

- [x] 5.1 Add `--app-id`/`--telemetry-settings`, `TimeBaseDaemonConfig.telemetry_spool_path`/`telemetry_spool_max_bytes` with validation/serde/diagnostics and `telemetry_spool` defaults; update CLI tests.
- [x] 5.2 Remove separate `SessionWriter`/`TimeBaseSessionBridge` from `chronod`, deprecate/ignore `record_session_path` with one warning, keep `chrono.jsonl`; update smoke/cli tests and docs.
- [x] 5.3 Wire low-level logger/metric provider/sink and spool tap to `chronod`; implement lifecycle/domain/history/runtime/telemetry log events, `OBS-BOOT` path, telemetry-before-`apply_daemon_runtime`/`mlockall` ordering, `mlockall` non-fatal warning and `--once` no-telemetry behavior.
- [x] 5.4 Register and publish the full `chronod`/`1.0.0` metric catalogue (counters/gauges/histograms/state gauges, history wrapper/accessor, uncertainty read, telemetry counters); add metric tests for each category.
- [x] 5.5 Implement spool/replay on the publish tick with bounded chunks and degradation logs/counters; test recorder outage/readiness/replay.
- [x] 5.6 Add tests proving no spans/`Events` from `chronod` and update scenario bindings.

## 6. `nexigen-sm` observability (`sm/telemetry`, `sm/manifest`)

- [x] 6.1 Add `SmManifest.telemetry_spool_path`/`telemetry_spool_max_bytes` (default 16 MiB, validation, serde/diagnostics, hostile JSON tests).
- [x] 6.2 Change audit default path to `<instance_dir>/sm-audit.log` fallback `/tmp/nexigen-sm-audit.log` with explicit `--audit-log` precedence; add audit mirror `LogFrame` compact encoding (≤211 B) through `Iceoryx2Logger`/spool and extent audit records with final `drive_pending` outcomes; test.
- [x] 6.3 Wire `--app-id`/`--telemetry-settings`, low-level logger/metric provider/sink, telemetry-before-`configure_realtime`/`mlockall` ordering and `OBS-BOOT` diagnostics; add lifecycle/degradation log events (`sm_started`, `sm_stopping`, `em_lifecycle_unavailable`, `audit_open_failed`, `telemetry_mirror_degraded`, `telemetry_replay_completed`).
- [x] 6.4 Register and publish full `sm`/`1.0.0` metric catalogue on the existing tick with `metrics_flush_interval_ms`, Gauges/Counters mapping, WaitSet 200 ms granularity, no new RT thread; add metric tests.
- [x] 6.5 Implement spool/replay on tick, overflow/degradation counters and logs; test recorder outage/readiness replay.
- [x] 6.6 Add tests for no spans/`Events`, control-plane channel preservation and update scenario bindings.

## 7. `nexigen-phmd` observability (`phm/observability`, `phm/identity`, `phm/manifest`)

- [x] 7.1 Add `PhmManifest.telemetry_spool_path`/`telemetry_spool_max_bytes` (default 16 MiB, validation, serde/diagnostics, hostile JSON tests).
- [x] 7.2 Change fault-log default path to `<instance_dir>/phmd-faults.log` fallback `/tmp/nexigen-phmd-faults.log` with explicit `--fault-log`; mirror each `FaultRecord` as `LogFrame` (`event=fault ...`, `app_id=PHMD`) through logging/spool; expose open/write/dropped warnings and counters; keep `--verify-fault-log` telemetry-free.
- [x] 7.3 Add `security_event_schema.hpp` with `security_event_schema()` (`nexigen.phm.SecurityEvent`, `nexigen.pod.v1`, layout-derived fields, CRC) and `security_event_code = 0x50484D01U`; test descriptor layout/CRC/decoding and conversion set.
- [x] 7.4 Replace legacy PHM security publisher/notifier with `EventProducer<SecurityEvent>` on run-scoped `Events` + `SchemaAnnouncer` on `Schema`; emit S1 warning log `event=security_event ...` through logging/spool and `security_event_publish_failed`/counter on publish failure; remove legacy service code and update `identity_test.sh`/tests.
- [x] 7.5 Wire `--app-id`/`--telemetry-settings`, low-level logger/metric provider/sink, spool tap, telemetry-before-`configure_realtime` ordering, schema announcer background affinity and `FaultStorage` effective thread spec; preserve fatal `configure_realtime` failure.
- [x] 7.6 Register and publish full `phmd`/`1.0.0` metric catalogue synchronously on alive tick (counters/gauges/fault per-kind/recovery/watchdog/security/telemetry); add metric tests.
- [x] 7.7 Implement spool/replay on alive tick with degradation logs/counters; add lifecycle/log-catalogue tests, no-spans test and control-plane boundary tests.

## 8. Docs, scenarios, quality gates

- [x] 8.1 Update `docs/architecture.md`, `docs/recorder.md`, PHM/SM/time-base docs, `GLOSSARY.md`/`GLOSSARY_RUS.md` for new terms (`telemetry spool`, `RecorderStatus`, `SecurityEvent` schema) and diagrams.
- [x] 8.2 Update/add scenario-tagged tests and bindings for every new/modified requirement; update quality coverage/ratchet rows as required by the coverage ladder.
- [x] 8.3 Run `python3 cmake/check_layering.py`, header-cost/JSON-free/public-surface checks, `clang-format`, targeted build/tests, then `scripts/validate.sh --tier ci`; run COM tree coverage gate (`scripts/validate.sh --tier coverage-com` or canonical matrix as required).
- [x] 8.4 Run `graphify update .` after code changes and verify no unintended spec/change artifacts.

## Workflow follow-up

- `run-scoped-platform-channels` extends the mandatory `run_id` and run-scoped naming to the remaining suite control-plane/status channels beyond the recorder/log/metrics paths implemented here.
- `platform-status-snapshots` adds EM/PHM/SM status snapshots, `ApplicationPhase`, PHM freshness/health listeners, `SessionTail`, and accounting cgroups; SM per-group `SM/State` Fields are replaced by `SmStatusSnapshot`.
- `rootfg-daemon-runtime-placement` owns future configurable RootFG `main_thread`/`bg_thread`/`lock_memory` and `required`/`best_effort` `ThreadApplyReport` semantics; this change keeps the existing CLI/`configure_realtime` contract.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
