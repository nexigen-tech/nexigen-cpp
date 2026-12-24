# Design

## Context

See `proposal.md` for motivation. This design implements the prerequisite status, phase, freshness, live-tail, and accounting-cgroup contracts for the future read-only `nexigen-observe` application. It builds on the existing `com::Field`/`EventNotifier` primitives, `com::concepts::Message` fixed-size payloads, `PHM` `Supervisor`/`ClaimRegistry`/`FaultStorage`, `SM` `StatePublication`/`LsmRuntime`, `recorder::SessionReader`/`SessionTail` storage format, and `exec` resource-group launch code.

Constraints that shape the design:

- Modules keep their ranks and rules: `core 0`, `contracts/wire/runtime 1`, `chrono 2`, `logging/metrics/tracing 3`, `recorder/phm/sm 4`, `app 5`, `exec 6`. `recorder` stays COM-free; `phm`, `sm`, `exec`, and `app` snapshots use existing `com` wrappers. No new module or rank is introduced, but shared cross-module vocabulary (`ApplicationPhase`, `ApplicationLifecycleEvent`, `SmStatusSnapshot`, `SmGroupStatus`) is placed in `nexigen::contracts` (rank 1) because `app`, `exec`, `sm`, and `phm` all consume it and same-rank module includes are forbidden; the documented `app/` and `sm/` headers remain as aliases over those definitions, and `contracts` gains the corresponding compiled JSON/diagnostics units. Status snapshots remain fixed-size `com::Message` values.
- Hot paths stay wait-free, lock-free, allocation-free, and exception-free. `nlohmann::json`, `std::string`, filesystem access, and formatting stay on cold paths.
- Run-scoped service names (`Nexigen/<run_id>/...`) are used in all new contracts. `run-scoped-platform-channels` supplies the mandatory validated `run_id` and the run-scoped naming change for existing channels; this design does not duplicate that change.
- `rootfg-daemon-runtime-placement` owns `ThreadSpec`/`mlockall` changes for RootFG daemons; this design does not alter those fields.
- `platform-daemon-observability` already owns daemon telemetry spool/replay and `RecorderStatus`; this design does not re-specify them.

## Goals / Non-Goals

**Goals:**

- Bounded, self-describing live status snapshots published by EM, PHM, and SM as single-writer `com::Field` payloads with companion field events, transition-plus-heartbeat publication, and consumer TTL handling.
- Explicit application lifecycle phase reporting before telemetry initialization, using a typed publisher and companion event and keeping the EM as the final lifecycle authority.
- PHM per-process health listeners and checkpoint-freshness accounting without changing supervision/recovery/watchdog policy.
- A bounded live `.nxrec` tail reader separate from the offline converter reader.
- Run-scoped cgroup v2 accounting for every suite application with declared-limit compatibility, degraded accounting, fatal declared-budget failures, and cleanup.

**Non-Goals:**

- Implement `nexigen-observe` or `nexigen-probe`, their HTTP/SSE/UI contracts, or a second TSDB.
- Add separate application heartbeats, change PHM `ProcessLifecycleState`, or make health states affect recovery/watchdog.
- Re-specify `run-scoped-platform-channels`, daemon spool/replay, or RootFG thread placement.
- Change the `.nxrec`/`.nxidx`/`.nxvid` format, add converter live-follow, or alter `SessionReader` offline behavior.
- Remove non-budgeted `RLIMIT_AS`, `cpu.max`, `memory.max`, `cpus`, or `working_dir` behavior.

## Decisions

### D1. Common status-snapshot conventions

- Every status snapshot is a fixed-size, trivially copyable value (`com::concepts::Message`) with a `version` field, bounded fixed-capacity arrays instead of vectors/strings, and fixed-size name/text buffers copied with bounded helpers (NUL-filled, truncation never reads past the buffer).
- Each field has one writer thread (EM control thread, PHM WaitSet monitoring thread, SM arbitration thread). Writers keep a private plain-old snapshot value and call `com::Field<T>::set(snapshot)` only on transitions and a 1 Hz heartbeat. Transport provides publication ordering; no additional mutexes, spinlocks, or custom atomics guard snapshot contents.
- Snapshot timestamps use `CLOCK_MONOTONIC_RAW` nanoseconds (`chrono` clock sample) and heartbeat sequence numbers count successful/timed publications. Consumers apply a 3 s TTL since the last observed heartbeat/snapshot; stale never means current.
- Each snapshot type has cold-path `to_string() const`, free `to_string`, `std::formatter`, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; JSON readers inspect types and leave the destination untouched on hostile input.
- File-per-entity headers live in `include/nexigen/<module>/`: `suite_status_snapshot.hpp`, `suite_status_app.hpp`, `application_phase.hpp`, `application_lifecycle_event.hpp`, `application_lifecycle_reporter.hpp`, `phm_status_snapshot.hpp`, `phm_process_status.hpp`, `sm_status_snapshot.hpp`, `sm_group_status.hpp`, `session_tail_config.hpp`, `tail_gap.hpp`, `session_tail_status.hpp`, `session_tail.hpp`. The shared `application_phase.hpp`, `application_lifecycle_event.hpp`, `sm_status_snapshot.hpp`, and `sm_group_status.hpp` headers under `include/nexigen/app/` and `include/nexigen/sm/` are thin alias headers over the canonical `include/nexigen/contracts/` definitions, keeping the documented per-module include paths and namespaces while obeying the rank rule that shared payloads live in `contracts`.

### D2. EM suite status snapshot and application phase

#### D2.1 `SuiteStatusSnapshot` layout (`alignas(64)`)

Constants: `kSuiteStatusVersion = 1`, `kMaxSuiteStatusApps = 256`, `kSuiteStatusNameBytes = 32`, `kSuiteStatusRunIdBytes = 64`, `kSuiteStatusAppSize = 128`, `sizeof(SuiteStatusSnapshot) == 32896`, `alignof(SuiteStatusSnapshot) == 64`.

`SuiteStatusApp` (`alignas(8)`, 128 B):

| Offset | Size | Field |
|---|---|---|
| 0 | 32 | `char app[32]` (NUL-padded bounded display name) |
| 32 | 32 | `char instance[32]` |
| 64 | 16 | `core::AppId app_id` (authoritative identity) |
| 80 | 4 | `uint32_t pid` |
| 84 | 4 | `uint32_t attempt` |
| 88 | 4 | `uint32_t restarts_used` |
| 92 | 1 | `exec::ProcessLifecycleState lifecycle` |
| 93 | 1 | `contracts::AppState state` |
| 94 | 1 | `app::ApplicationPhase phase` |
| 95 | 1 | `uint8_t flags` bit 0 `phase_reported`, remaining reserved zero |
| 96 | 8 | `uint64_t start_ticks` (`/proc/<pid>/stat` starttime) |
| 104 | 8 | `uint64_t last_change_mono_ns` |
| 112 | 8 | `uint64_t last_phase_mono_ns` |
| 120 | 8 | `uint64_t reserved` |

`SuiteStatusSnapshot`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | `uint16_t version` |
| 2 | 2 | `uint16_t app_count` (`<=256`) |
| 4 | 4 | `uint32_t reserved0` |
| 8 | 16 | `core::AppId owner` (resolved `exec_manager` id) |
| 24 | 64 | `char run_id[64]` |
| 88 | 4 | `uint32_t pid` (EM pid) |
| 92 | 1 | `exec::SuiteState suite_state` |
| 93 | 3 | `uint8_t reserved1[3]` |
| 96 | 8 | `uint64_t start_ticks` |
| 104 | 8 | `uint64_t heartbeat_seq` |
| 112 | 8 | `uint64_t mono_ns` |
| 120 | 8 | `uint64_t reserved2` |
| 128 | 32768 | `SuiteStatusApp apps[256]` |

The snapshot is published by one `com::Field<SuiteStatusSnapshot>` on `Nexigen/<run_id>/EM/Status`; `Field::create` creates the companion `<name>/Event` service. The EM keeps one private snapshot value on the control thread, updates entries from its process table and accepted phase reports, and calls `Field::set` on every transition and from a 1 Hz control-tick timer. Field creation or publication failure is caught as a transition result, counted/logged once per episode (`event=suite_status_degraded`), and never fails launch/stop/restart/state transitions. A failed field creation is retried on the next control tick without blocking.

EM consumes `ApplicationLifecycleEvent` samples from typed subscribers opened on each application's `Nexigen/<run_id>/EM/State/<app>` service (with companion event wake) during the existing control-host poll. It matches `app`/`app_id` and pid, ignores events whose `sequence <= stored_sequence`, updates phase/timestamp/flags, logs `event=app_phase app=... app_id=... phase=... detail=...` through its existing logger (cold-path only, bounded payload), and publishes a snapshot transition. Reported phase never mutates EM-owned process lifecycle, exit classification, attempt, restart budget, or dependency gating; `ProcessLifecycleState` remains the EM's own vocabulary.

#### D2.2 `ApplicationPhase`, `ApplicationLifecycleEvent`, and early reporter

- `ApplicationPhase` is a `std::uint8_t` enum with `Created`, `Initializing`, `Initialized`, `Running`, `Terminating`, `Terminated`, `Failed`; `core::EnumTraits` provides canonical spellings and the full conversion set.
- `ApplicationLifecycleEvent` (`alignas(64)`, 192 B, `com::Message`):

| Offset | Size | Field |
|---|---|---|
| 0 | 32 | `char app[32]` |
| 32 | 16 | `core::AppId app_id` |
| 48 | 4 | `uint32_t pid` |
| 52 | 1 | `ApplicationPhase phase` |
| 53 | 3 | `uint8_t reserved0[3]` |
| 56 | 8 | `uint64_t sequence` |
| 64 | 8 | `uint64_t mono_ns` |
| 72 | 64 | `char detail[64]` (NUL-padded bounded reason) |
| 136 | 56 | `uint8_t reserved1[56]` |

- `ApplicationLifecycleReporter` owns `Publisher<ApplicationLifecycleEvent>` and `EventNotifier` handles created on the application node. It is constructed in `ApplicationImplState::initialize` after `std::make_unique<com::Node>(...)` and before `TelemetryCore::initialize`. The node is created first because all transport handles borrow it; no logger, metric provider, or signal watcher exists yet, so reporter creation/publication failures use `OBS-BOOT` stderr/diagnostics rather than requiring a logger. Reporter creation is best-effort: failure leaves reporting disabled, records a diagnostic, and does not fail `Application::create`.
- Initial bootstrap publishes `Created` on construction, `Initializing` immediately before telemetry initialization, `report_initialized()` publishes `Initialized`, and `report_ready()` publishes `Running` (the normal `Initialized`→`Running` transition; direct `report_ready()` from an earlier phase remains valid for existing applications). Normal `shutdown()` publishes `Terminating` and then attempts `Terminated`; a failure path publishes `Failed` with bounded detail. Each accepted publish increments the private `sequence` and stamps `clock_gettime(CLOCK_MONOTONIC_RAW)`. No timer/thread is created and no periodic phase event is published.
- `report_ready()` publishes lifecycle phase `Running` when the reporter is available and preserves the existing readiness gating when supervision is enabled; the lifecycle phase channel adds observability phase, not dependency gating. Readiness uses typed pub/sub on the same run-scoped per-application channel: `sm::ApplicationStateReporter` publishes `ApplicationLifecycleEvent` samples with `phase=Running` for `AppState::Running` (other states use `Failed` with detail `ready`), monotonic `sequence`, and `CLOCK_MONOTONIC_RAW` `mono_ns` via `com::Publisher<ApplicationLifecycleEvent>`; `StateClient` and the EM control host drain typed `com::Subscriber<ApplicationLifecycleEvent>` samples on `serve_once()`/`poll()` and accept a `Running` sample to release dependency gating. There is no separate numeric event-notifier readiness path; standalone mode without a run scope retains `Nexigen/EM/State/<app>` and legacy event services are not opened in suite mode. Observers consume phase via EM snapshot and `app_phase` log only and never open the app→EM channel.
- All reporter calls are serialized on the application's owning thread; no atomics are needed. If a future caller uses another thread, it must provide external synchronization rather than adding locks to the hot path.

### D3. PHM status snapshot, freshness, and health listeners

#### D3.1 `PhmStatusSnapshot` layout (`alignas(64)`)

Constants: `kPhmStatusVersion = 1`, `kPhmStatusMaxProcesses = 256`, `kPhmStatusNameBytes = 32`, `sizeof(PhmProcessStatus) == 96`, `sizeof(PhmStatusSnapshot) == 24640`, `alignof(PhmStatusSnapshot) == 64`.

`PhmProcessStatus` (`alignas(8)`, 96 B):

| Offset | Size | Field |
|---|---|---|
| 0 | 32 | `char name[32]` |
| 32 | 1 | `SupervisionStatus supervision` |
| 33 | 1 | `HealthState health` |
| 34 | 1 | `uint8_t health_reported` |
| 35 | 1 | `uint8_t claim_required` |
| 36 | 1 | `uint8_t claim_verified` |
| 37 | 1 | `uint8_t suspended` |
| 38 | 1 | `uint8_t has_checkpoint` |
| 39 | 1 | `uint8_t flags` bit 0 `has_fault`, bit 1 `has_recovery`, rest reserved |
| 40 | 4 | `uint32_t last_checkpoint_id` |
| 44 | 4 | `uint32_t reserved0` |
| 48 | 8 | `uint64_t checkpoints_accepted_total` |
| 56 | 8 | `uint64_t last_checkpoint_mono_ns` |
| 64 | 8 | `uint64_t last_fault_mono_ns` |
| 72 | 8 | `uint64_t last_recovery_mono_ns` |
| 80 | 1 | `FaultKind last_fault` |
| 81 | 1 | `contracts::RecoveryAction last_recovery` |
| 82 | 6 | `uint8_t reserved1[6]` |
| 88 | 8 | `uint64_t last_watchdog_mono_ns` |

`PhmStatusSnapshot`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | `uint16_t version` |
| 2 | 2 | `uint16_t process_count` (`<=256`) |
| 4 | 1 | `WatchdogState watchdog_state` |
| 5 | 1 | `uint8_t flags` bit 0 `truncated`, rest reserved |
| 6 | 2 | `uint16_t reserved0` |
| 8 | 16 | `core::AppId owner` (`--app-id`, default `PHMD`) |
| 24 | 8 | `uint64_t heartbeat_seq` |
| 32 | 8 | `uint64_t mono_ns` |
| 40 | 8 | `uint64_t watchdog_feeds_total` |
| 48 | 8 | `uint64_t last_watchdog_mono_ns` |
| 56 | 8 | `uint64_t reserved1` |
| 64 | 24576 | `PhmProcessStatus processes[256]` |

Publication uses one `com::Field<PhmStatusSnapshot>` on `Nexigen/<run_id>/PHM/Status` with companion `<name>/Event`. The PHM monitoring thread owns the private snapshot. It updates internal row counters directly in O(1) in the checkpoint drain (`checkpoints_accepted_total += accepted_count`, `last_checkpoint_id`, `last_checkpoint_mono_ns`, `has_checkpoint = true`) without calling `Field::set`. It builds/sets the Field only on transition events (supervision status, health state/reported change, claim verification, suspension, fault, recovery, watchdog, EM lifecycle) and on a 1 Hz timer driven by the existing WaitSet tick. Field creation or publish failures log/count `event=phm_status_degraded` and never abort supervision/recovery/watchdog.

Freshness semantics: `checkpoints_accepted_total` is cumulative for the daemon lifetime. On EM `Running`, the process incarnation starts with `has_checkpoint=false`, `last_checkpoint_id=0`, `last_checkpoint_mono_ns=0`, `suspended=false`; the cumulative total is preserved. On `Terminating`/`Terminated`, `suspended=true` and checkpoint age is not treated as a hang. A checkpoint is "accepted" only when the existing `ClaimRegistry::accepts` gate passes; unverified claims leave `claim_required=true`, `claim_verified=false`, don't advance freshness, and increment `checkpoint_rejections_total`. `claim_required` is true only when manifest `expected_uid` is present; `claim_verified` is true only while that requirement is verified (legacy ungated entries report `claim_required=false, claim_verified=false`). Absent entries/processes are interpreted by consumers as `not_supervised`/`unavailable`, never `dead`.

#### D3.2 Health listeners and manifest extension

- `SupervisedProcess` gains `std::string health_service{}` and its own `std::formatter<SupervisedProcess>` (alongside existing diagnostics/JSON); `resolve_health_service(process)` returns `health_service` when non-empty, otherwise `process.service_name + "/health"`; resolution is cold-path during manifest load/validation and daemon session open. Manifest validation rejects a non-empty value that cannot be a valid bounded `com::ServiceName` with `InvalidArgument`; JSON parsing is non-throwing and preserves the previous value on wrong types.
- `nexigen-phmd` opens, for each manifest process, a `com::EventListener` on the resolved health service (created as an event service shared with the app's `HealthChannel`) plus a WaitSet attachment in the existing monitoring WaitSet. Each `EventId` is interpreted as the existing `phm::HealthState` value. Drain updates the private row `health` and sets `health_reported=true`, logs `health_state_changed` on a change (`event=health_state_changed process=<name> previous=<state> health=<state>`), and marks a transition publication. An unavailable health channel logs/counts `event=health_listener_degraded` and leaves `health_reported=false`; it never fails daemon startup or affects supervision.
- Health handling is isolated from policy: it does not touch `Supervisor`, `ClaimRegistry`, `FaultStorage`, recovery dispatch, watchdog feeding, or `SupervisionStatus`. `HealthState::Error`/`Critical` therefore remains only state/notification data until a future explicit policy change.
- Claim gating remains unchanged and opt-in: only `SupervisedProcess::expected_uid` requires verified claims. `health_service` and the health listener never enable or publish claims; application supervision claim wiring remains controlled by the explicit `supervision.json` claim block, which stays empty/disabled by default.

### D4. SM status snapshot and removal of per-group fields

#### D4.1 `SmStatusSnapshot` layout (`alignas(64)`)

Constants: `kSmStatusVersion = 1`, `kSmStatusMaxGroups = 256`, `kSmStatusNameBytes = 32`, `kSmStatusStateBytes = 32`, `sizeof(SmGroupStatus) == 72`, `sizeof(SmStatusSnapshot) == 18496`, `alignof(SmStatusSnapshot) == 64`.

`SmGroupStatus` (`alignas(8)`, 72 B): offset 0 `char name[32]`, offset 32 `char state[32]`, offset 64 `uint64_t last_change_mono_ns`.

`SmStatusSnapshot`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | `uint16_t version` |
| 2 | 2 | `uint16_t group_count` (`<=256`) |
| 4 | 4 | `uint32_t reserved0` |
| 8 | 16 | `core::AppId owner` (`SM`, configurable app id) |
| 24 | 8 | `uint64_t heartbeat_seq` |
| 32 | 8 | `uint64_t mono_ns` |
| 40 | 8 | `uint64_t reserved1` |
| 48 | 8 | `uint64_t reserved2` |
| 56 | 8 | `uint64_t reserved3` |
| 64 | 18432 | `SmGroupStatus groups[256]` |

Offsets 64..18495 hold `groups[256]` (256 × 72 = 18432 B), ending at 18496 B; the 64-byte header and the 18,496-byte total are cache-line multiples.

- `StatePublication` is reworked as the writer of one `com::Field<SmStatusSnapshot>` on `Nexigen/<run_id>/SM/Status` (with `<name>/Event`), deriving the run-scoped service name from the suite run identity; it retains `to_string`/formatter and adds non-throwing diagnostic JSON. It seeds every manifest group with its first declared state and `last_change_mono_ns = now`, updates the group row and `last_change_mono_ns` on `publish(index, state)` (used by LSM `PublishState` and normal transitions), and sets the Field immediately on changes. Its existing per-group field vector is deleted; no `Nexigen/SM/State/<group>` service is ever created. `StatePublication::create` failure to create the snapshot Field fails SM creation/readiness before arbitration starts, because the snapshot is now the sole Function Group state publication; a later `set`/notify failure is logged/counted (`event=sm_status_degraded`) and arbitration continues.
- A fixed 1 s heartbeat timer on the existing WaitSet tick (independent of `metrics_flush_interval_ms`, no new thread) updates `heartbeat_seq` and `mono_ns` and sets the Field when idle. A late subscriber reads the latest snapshot from the Field blackboard immediately.
- Applications read the snapshot through a cached `FieldListener<SmStatusSnapshot>` opened on `Nexigen/<run_id>/SM/Status`. `group_state`/`current_group_state(group)` find the group row by bounded name, return its state payload when the snapshot is fresh (within 3 s), and report no valid state/unavailable without blocking when absent or stale. No per-group listener or polling of the state machine is used.
- Observers only open the snapshot Field (read/listen only), `sm-audit.log`/its log mirror, and logs/metrics; `TriggerIn`, `TransitionPreparation`, `StateCommand`, `RecoveryAck`, and other control channels remain control-plane and are not mirrored into the snapshot.
- Base-spec alignment: `sm/lsm-runtime` "EM action sink" is modified to update the single run-scoped snapshot; `sm/ipc` "Current state publication" channel naming is owned by `run-scoped-platform-channels`, and this change's `sm/status-snapshot` capability defines the snapshot payload and legacy-field removal; `app/supervision` channel naming is left to `run-scoped-platform-channels`.

### D5. `recorder::SessionTail`

- New types in `nexigen::recorder`:
  - `SessionTailConfig` (`alignas(8)`, 16 B): offset 0 `uint32_t max_records_per_poll{256}`, offset 4 `uint32_t max_bytes_per_poll{1048576}`, offset 8 `bool decode_payloads{true}`, offset 9 `bool follow_rotations{true}`, offset 10 `uint8_t reserved[6]`. `validate()` rejects zero/overflowing bounds.
  - `TailGap` (`alignas(8)`, 40 B): offset 0 `uint32_t segment_seq`, offset 4 `uint32_t channel_id`, offset 8 `uint64_t offset`, offset 16 `uint64_t first_lost_sequence`, offset 24 `uint64_t lost_count`, offset 32 `uint16_t reason` (`GapReason`), offset 34 `uint8_t reserved[6]`.
  - `SessionTailStatus` (`alignas(64)`, 128 B): offset 0 `char session_id[64]`, offset 64 `uint32_t current_segment_seq`, offset 68 `uint32_t flags` (bit 0 `closed`, bit 1 `corrupt`, bit 2 `unavailable`, bit 3 `end_reached`), offset 72 `uint64_t records_emitted`, offset 80 `uint64_t gaps_emitted`, offset 88 `uint64_t bytes_read`, offset 96 `uint64_t last_commit_mono_ns`, offset 104 `uint64_t pending_tail_bytes`, offset 112 `uint64_t polls`, offset 120 `uint64_t reserved`.
  - `SessionTail` class: opens a session directory (or bare `.nxrec` segment) and exposes `config` validation, `poll(...)`/bounded record+gap callbacks, `status()`, `to_string()`, formatter, and non-throwing diagnostic JSON delegating to `SessionTailStatus`.
- Open/scan: use the existing `SessionManifest`/`SegmentInfo`/`SegmentFooter`/`RecordHeader` definitions and CRC-32C from `recorder` storage internals; do not link COM or change format version. Follow active segment bytes by offset; on segment close/footer or new manifest segment entry, drain the closed segment and advance to the next segment (`seq+1`). Handle truncated/partial tail bytes by holding them in a bounded pending buffer no larger than `sizeof(RecordHeader) + StorageSettings::max_record_bytes` (the largest complete record; default payload 1 MiB); never treat them as complete. Cap each file-read append to the remaining capacity of that buffer. On a complete header/payload, verify header and payload CRC-32C before exposing records.
- Corruption/gaps: a bad header/payload CRC or a missing segment produces a `TailGap` (`GapReason::Unknown` for corrupt/unreadable data, stored reason for a stored `GapMarker`), leaves the invalid bytes unexposed, and advances by scanning to the next valid segment/record boundary allowed by the tail state machine; a pending partial tail is retried on the next poll. Stored `GapMarker` records decode via existing `GapMarkerPayload` and are emitted in place. Unknown schema/channel declarations return a named error/gap and never guess.
- Payload decoding: reuse the existing embedded schema/channel registry and `decode_payload`/built-in descriptors (same self-contained rules as `SessionReader`/converter), but on the cold tail path. `max_records_per_poll` and `max_bytes_per_poll` bound each poll's work; readers never hold a whole session in memory. `SessionTail` is single-consumer/single-writer internally; no locks/atomics, config is immutable per poll, and file offsets/status are plain members on the reader thread.
- `SessionReader` remains untouched and offline; `nexigen-export` does not use `SessionTail` and keeps rejecting follow/live mode.

### D6. Accounting cgroups

- Hierarchy (run-scoped, derived from validated `run_id`/`suite_id`; `run-scoped-platform-channels` makes `run_id` required and safe):
  - Suite slice: `<cgroup_root>/nexigen/<run_id>/<suite_id>/`
  - Resource-group parent: `<slice>/groups/<group>/` (created for declared groups and for groups used by an application; `cpu.max`/`memory.max` written only when declared)
  - Application leaf: `<slice>/groups/<group>/apps/<app>/<instance>/` when the app references that resource group, otherwise `<slice>/apps/<app>/<instance>/`.
  - All path components are validated single safe identifiers; a rejected component fails path derivation before any filesystem call.
- Preparation: top-down create directories, enable `+cpu +memory +io` in ancestor `cgroup.subtree_control` where available (best-effort for accounting; required when a descendant declares a limit), create leaves for every suite app including RootFG daemons, and keep paths in fixed cold-path `exec` bookkeeping. Every child writes `0` to its leaf `cgroup.procs` after the other privileged setup and before `exec`; restarts reuse the same leaf. The existing child setup handshake gains a distinct accounting-degraded outcome so an accounting-only join failure does not abort launch while a budgeted join failure returns setup failure.
- Limits preserved exactly: `ResourceGroupConfig` fields remain unchanged; `memory_limit_mb` -> `RLIMIT_AS` in the child, `cpus` -> affinity, `working_dir` -> chdir, `cpu_quota_us`/`cpu_period_us` -> group parent `cpu.max`, `memory_max_mb` -> group parent `memory.max`. Before enabling subtree controllers/create budgeted cgroups, failures are fatal (`SystemError`, no launch). Groups without declared budgets get no limit files; their subtree remains unlimited for accounting.
- Failure semantics: accounting-only hierarchy/leaf/join failures emit `event=cgroup_accounting_degraded` and increment `exec.cgroup_accounting_failures_total`; the app still starts (without accounting if needed). Any failure to satisfy a declared limit or join its budgeted cgroup is fatal and starts nothing. Cleanup failures emit `event=cgroup_cleanup_failed` and increment `exec.cgroup_cleanup_failures_total` without changing suite exit state.
- Accounting/PSI: readers use cgroup v2 files (`cpu.stat`, `memory.current`, `memory.stat`, `io.stat`, `cpu.pressure`, `memory.pressure`, `io.pressure`); missing optional files report that datum unavailable. `cpu.max` is documented/used as CFS-only; RT (`SCHED_FIFO`/`SCHED_RR`) is not throttled by it, remains accounted via `cpu.stat`/`/proc`, and consumer classification never labels RT use as `cpu.max` throttling. Existing `execution-time-supervision` reads `cpu.stat` only for groups with `cpu_quota_us`, now via the run-scoped group path.
- Cleanup: after all children are reaped and the suite is stopping/failed/stopped, the supervisor removes its own `<slice>` leaf/group directories deepest-first (retrying `rmdir` on `EBUSY` only in the stop path), never touches `<cgroup_root>` or other run/suite trees, and records success/failure. `cgroup_root` remains validated as absolute; default `/sys/fs/cgroup`.

### D7. Modified capability consistency

- `phm/manifest`: add `SupervisedProcess::health_service` with default derivation and validation; document explicit claim gating remaining opt-in (no new default claim channel or app claim wiring). Existing `platform-daemon-observability` spool fields/requirements are untouched.
- `sm/lsm-runtime` and the new `sm/status-snapshot` capability: publish/update the single `SmStatusSnapshot` Field and remove legacy per-group Fields; update tests/examples/docs that read per-group state.
- `exec/resource-groups`: update cgroup preparation/join requirements to the run-scoped hierarchy and accounting cooperation; stated limit behavior remains mandatory/fatal.
- `exec/application-state`: `ApplicationStateReporter` publishes typed `ApplicationLifecycleEvent` samples through `com::Publisher` on the run-scoped channel and EM readiness consumers (`StateClient` and control host) drain typed `com::Subscriber` samples; the previous numeric event-notifier path is replaced and covered by the change's delta requirement.

### D8. Concurrency, atomics, and memory order

| Component | Writer/reader ownership | Synchronization / `std::memory_order` |
|---|---|---|
| EM/PHM/SM status snapshots | One daemon control/monitoring/arbitration thread writes; `com::Field` blackboard publishes to readers | No custom atomics or locks around snapshot state. Single-writer plain fields; `Field::set` performs blackboard update plus event notify with the transport's internal synchronization. `heartbeat_seq` is a plain `uint64_t` owned by the writer. |
| Application lifecycle reporter/event | Application owning thread serializes `Created`→`Initializing`→... calls; publisher/notifier transport handles publish | No atomics/locks; `sequence` is a plain `uint64_t`; errors returned as `com::Status` without throwing. |
| PHM checkpoint freshness | PHM WaitSet monitoring thread only; accepted checkpoint increments plain counters O(1) | No atomic on the checkpoint path; `Field::set` only on transitions/1 Hz; health listener drains on same thread. |
| SM status snapshot | SM arbitration thread only (plus `LsmRuntime` on same thread); app readers use `FieldListener` | No atomics; `StatePublication` writes one Field; readers copy snapshot returned by transport. |
| SessionTail | Single caller/reader thread; no concurrent polling | No atomics/locks; config immutable per poll; bounded pending byte buffer owned by tail. |
| Accounting counters/metrics (`exec.cgroup_accounting_failures_total`, `exec.cgroup_cleanup_failures_total`) and any diagnostic counters | Incremented on supervisor/control path or child-result handling; read by metrics/telemetry | Metric counters use `std::atomic<uint64_t>` with `std::memory_order_relaxed` increments/loads (independent monotonic observations). Any shared one-way status flag uses `memory_order_release` on store and `memory_order_acquire` on load; no relaxed state handoff. No mutex/spinlock on hot paths. |

Cache-line isolation: `SuiteStatusSnapshot`, `PhmStatusSnapshot`, `SmStatusSnapshot`, `SessionTailStatus`, and `ApplicationLifecycleEvent` carry `alignas(64)`; pinned `static_assert(sizeof/alignof/offsetof)` checks fail the build on layout drift. No per-thread shard is introduced because every new writer is single-threaded; existing SPSC/ring structures remain unchanged.

## Risks / Trade-offs

- **Large bounded Field payloads:** EM 32,896 B, PHM 24,640 B, and SM 18,496 B snapshots copy more bytes than existing small fields. Mitigation: publish only on transitions and 1 Hz (not per checkpoint/hot path), pin layouts, and test service creation/read at full 256 entries. If a Field cannot be created, EM/PHM status publication degrades without breaking control; SM fails creation/readiness because its snapshot is now the sole group-state publication.
- **Breaking removal of per-group SM fields and cgroup path change:** Existing readers of `Nexigen/SM/State/<group>` and the old `<root>/nexigen/<suite>/<group>` path break. Mitigation: update app group-state readers, LSM, tests/examples/docs, and coordinate with `run-scoped-platform-channels`; no compatibility layer is kept by decision.
- **Early reporter before logger/telemetry:** Reporter creation happens after `Node` and before `TelemetryCore::initialize`, when no logger exists. Mitigation: construction/publication is best-effort, failures use `OBS-BOOT` stderr/diagnostics, and phase reporting never gates startup or readiness.
- **PHM health notifications are display-only in this change:** Operators may expect `Error`/`Critical` to trigger recovery, but the decision keeps policy unchanged. Mitigation: explicit spec/log wording and tests prove health does not become `Expired`; a future change can add policy.
- **cgroup v2 permissions/kernel variance:** Non-root or nested-container runs may lack writable cgroupfs or optional PSI files. Mitigation: accounting-only failures degrade observability and still launch; declared budget failures remain fatal; missing optional stat files are reported unavailable; cleanup is best-effort and scoped to the run/suite tree.
- **RT vs CFS semantics:** `cpu.max` does not throttle RT tasks; users could misinterpret throttling counters. Mitigation: document and test that CPU quota is CFS-only, keep RT accounted through `cpu.stat`/proc, and have consumers label sources separately.
- **Live-tail parse/corruption edge cases:** Rotating files with partial writes and CRC failures can produce ambiguous boundaries. Mitigation: retain partial bytes, validate CRC before exposing, report `TailGap` explicitly, resume at the next valid segment, and keep offline `SessionReader`/converter unchanged.
