# Design

## Context

See `proposal.md` for motivation. This change adds a new read-only application, `nexigen-observe`, built from tool-local libraries under `tools/nexigen-observe/`. It consumes contracts delivered by separate planned changes and does not modify them:

- `run-scoped-platform-channels`: mandatory `SuiteManifest.run_id`, all suite control-plane and observability channels under `Nexigen/<run_id>/...`, removal of legacy global names without compatibility.
- `platform-status-snapshots`: `exec::SuiteStatusSnapshot`, `phm::PhmStatusSnapshot`, `sm::SmStatusSnapshot`, `ApplicationPhase`/`ApplicationLifecycleEvent`, PHM checkpoint-freshness and health listener/`health_state_changed`, `recorder::SessionTail`, accounting cgroups for all applications.
- `rootfg-daemon-runtime-placement`: uniform `ThreadSpec` (`main_thread`/`bg_thread`/`lock_memory`), `ThreadApplyReport` checking, resolved `background_cpus`, external limits and accounting cgroups.
- `platform-daemon-observability` (existing change): daemon telemetry/logging/spool contracts and `RecorderStatus` at 500 ms/TTL 2 s.
- `retire-prometheus-exposition` (prerequisite applied before observer): removes the existing `metricsd` Prometheus renderer, `/metrics` HTTP front and HTTP config fields; the observer reads durable `metricsd` JSONL history only and exposes no Prometheus/OpenMetrics endpoint.
- `metrics-observable-labels` (prerequisite): bounded labels, `ObservableCounter`, gap/validity metadata, `DescriptiveStatistics::last_value`, breaking `MetricFrame`/`.nxrec`/spool layout.
- `nexigen-metrics-bridge` (prerequisite applied before observer): suite-managed unprivileged bridge converts L1/L2/probe health into labeled `MetricFrame`s on run-scoped `Metrics`; observer consumes them read-only and never connects to `nexigen-probe` for series.
- Coordination with `nexigen-metrics-bridge`: the bridge's generated `metrics_bridge.json` carries `sample_interval_ms` and `publish_interval_ms`; the observer derives its bridge freshness TTL from `max(3 × suite.json metrics_bridge.publish_interval_ms, 5 s)` (15 s fallback), decodes `DescriptiveStatistics` stats arrays (`min`/`max`/`stddev`/`count`), validity and gap bounds, and treats shared spool payload layout/version (metrics format 4, spool version 2) as owned by the metrics/spool contracts. Probe protocol types remain tool-only in `nexigen_probe_protocol`, consumed by the bridge and never linked by the observer.
- `nexigen-probe` (separate change applied before bridge): owns `tools/probe-protocol/` (`nexigen_probe_protocol`) and the privileged L2 server; `nexigen-metrics-bridge` is its unprivileged client and never duplicates protocol types. The observer does not link `nexigen_probe_protocol`.

Repository constraints that shape this design:

- C++23, `-fno-exceptions`, no RTTI constructs, `core::Result`/`Status`, `nlohmann/json` pinned 3.12.0 with `JSON_NOEXCEPTION=1`.
- Library modules keep their ranks from `cmake/layering.tsv` (`core 0`, `runtime/wire/contracts 1`, `chrono/com 2`, `logging/metrics/tracing/diagnostics/hw 3`, `recorder/phm/sm/canopen 4`, `app/synchro 5`, `exec 6`, `hub 7`). Tools are not modules; a tool-local library under `tools/` is not installed, has no rank row, and may include only public headers of lower-rank modules. `nexigen-observe` does not link `hub` and does not include any foreign `detail/` header.
- Tool-local precedents: `tools/can-support/` (`nexigen_can_tool_support`) and viewer model libraries under `tools/nexigen-logview/` and `tools/nexigen-canview/`. Tool headers live under the tool directory, not `include/nexigen/`.
- `cmake/check_layering_review_rules.py` requires every `tools/nexigen-*` directory in its `DAEMON_MODULES` table; adding `"nexigen-observe"` there is part of this change.
- All public/tool-local value types follow the serialization mandate: `to_string()` member plus free `to_string`, `std::formatter`, `to_json`/`from_json` safe under `JSON_NOEXCEPTION=1`; enums also provide `from_string`.

## Goals / Non-Goals

**Goals:**
- One read-only console that correlates host/hardware L1 facts, platform daemon status/health, suite/application lifecycle and desired-versus-actual placement, and durable history.
- Strict source boundaries: only published status snapshots/events, `TimeBaseBlock`, OS/procfs/sysfs, and durable artifacts; no control path and no second TSDB.
- Clear source-separated liveness and health model with derived liveness, explicit staleness/conflict/unavailability, and PHM checkpoint freshness without an invented `stalled` threshold.
- Bounded, preallocated live ring with explicit concurrency/memory-order specification; bounded SSE client queues with gap/resync; same API and UI in offline mode.
- Secure defaults (loopback, GET-only, no writes) with opt-in token/TLS and redaction.

**Non-Goals:**
- Any code or artifact in prerequisite changes (`run-scoped-platform-channels`, `platform-status-snapshots`, `rootfg-daemon-runtime-placement`) or modification of `platform-daemon-observability` and existing modules/channels.
- Traces in v1 (Phase 2); any control/write endpoint or message; `nexigen-hub` dependency or merge; a second time-series database.
- L2 probe server/collector implementation (`tools/nexigen-probe` is a separate change); L3 Redfish/IPMI/BMC/DCGM (Phase 2); new library module/rank; installed public headers; COM-free build of the observer. Observer consumes bridge `MetricFrame`/`StateGauge` data via `Metrics` and does not link or redefine probe-protocol types/codecs.

## Decisions

### D1. Tool-local packaging, layering, and build

`tools/nexigen-observe/` owns all headers, sources, assets, and tests:

```
tools/nexigen-observe/
  CMakeLists.txt
  main.cpp
  include/nexigen/observe/        # tool-local headers, namespace nexigen::observe
  src/model/                     # config, envelope, series, value types + JSON units
  src/host/                      # L1 collector, procfs/sysfs parsers, warnings
  src/live/                      # status listeners, liveness, ring, history, offline, metrics
  src/http/                      # epoll HTTP/SSE server, router, auth, TLS adapter
  src/assets/                    # generated embedded asset translation unit
  ui/                            # index.html, app.js, style.css, vendor/uplot/{LICENSE,...}
  scripts/embed_assets.py        # build-time byte-array generator (Python, no Node)
  tests/                         # C++ unit/integration tests + proc/sys fixtures
```

Tool-local STATIC targets (not installed, no `include/nexigen/` public surface):

| Target | Responsibility | Links |
|---|---|---|
| `nexigen_observe_model` | `nexigen::observe` value types, config, envelope/series/gap/error JSON, shared bounded parsers | `nexigen_core`, `nexigen_chrono`, `nlohmann_json::nlohmann_json` |
| `nexigen_observe_host` | L1 host collector over injectable read-only roots (`/proc`, `/sys`), warnings, host snapshot | `nexigen_observe_model`, `nexigen_core`, `nexigen_runtime` |
| `nexigen_observe_live` | status/metrics subscriptions, liveness, ring, time-base reader, durable read-through, offline, desired/actual | `nexigen_observe_model`, `nexigen_observe_host`, `nexigen_com`, `nexigen_chrono`, `nexigen_exec`, `nexigen_phm`, `nexigen_sm`, `nexigen_recorder`, `nexigen_logging`, `nexigen_metrics`, `nexigen_tracing`, `nexigen_core`, `nexigen_runtime` |
| `nexigen_observe_http` | bounded HTTP/1.1 server, SSE queues, router, auth, optional TLS, static serving | `nexigen_observe_model`, `nexigen_observe_live`, `nexigen_core`, optional `OpenSSL::SSL`/`OpenSSL::Crypto` |
| `nexigen_observe_ui_assets` | generated embedded static asset constants | none |
| `nexigen-observe` | thin executable: parse CLI/config, wire mode, start collector/offline/snapshot, signal handling | above tool targets, `Threads::Threads` |

- Namespace is `nexigen::observe` (no `detail` namespace; rule 3.4 only permits `detail` under ranked modules). Internal subdirectories use source organization, not namespace nesting.
- Add `NEXIGEN_BUILD_OBSERVE` option (default ON), Linux-only and `NEXIGEN_ENABLE_COM=ON`; enabling it with COM off or non-Linux fails configuration with a clear message. Under `NEXIGEN_BUILD_TOOLS && NEXIGEN_ENABLE_COM` it is added by `tools/CMakeLists.txt`; COM-free builds omit it entirely. `JSON_NOEXCEPTION=1` is a target compile definition; `-fno-exceptions` and build-mode RTTI come from `nexigen_options`.
- Add `"nexigen-observe": "hub"` to `DAEMON_MODULES` in `cmake/check_layering_review_rules.py` (the read-only observatory domain; no `TOOL_MODULES` entry because it does not include hub detail). No row in `cmake/layering.tsv`, no `include/nexigen/` headers, no link-target table row, no new module/ADR. It links only downward public modules and never `nexigen_hub` or `nexigen_probe_protocol`; building with `NEXIGEN_BUILD_OBSERVE=ON` must not require `NEXIGEN_BUILD_PROBE=ON` or any privileged binary.
- Headers declare JSON pairs with `<nlohmann/json_fwd.hpp>`; definitions compile in `src/model/*.cpp` under `JSON_NOEXCEPTION=1`. `to_string()`/formatter are cold diagnostics. No `try/catch/throw`, `.value()`, `dynamic_cast`, `typeid`, or any JSON library other than pinned nlohmann 3.12.0.

### D2. Configuration, modes, security, and read-only enforcement

- Value types: `ObserveRunMode` (`Live`, `Offline`, `Snapshot`, canonical strings `live`/`offline`/`snapshot`), `ObserveConfig` (listen host/port default `127.0.0.1:8090`, optional auth token, optional TLS cert/key paths, optional run directory/session path, snapshot output path, sample interval default 1000 ms, live window default 60 min, max series default 128). Validation bounds: port 1–65535, sample interval 100–60000 ms, window 1–1440 min, max series 1–1024. Diagnostics redact the observer authentication token; JSON round-trips non-secret fields and token inputs for config persistence/serialization tests.
- CLI flags: `--listen <host:port>`, `--auth-token-file <path>` (also `NEXIGEN_OBSERVE_TOKEN`; file wins), `--tls-cert <path>`, `--tls-key <path>`, `--run-dir <path>`, `--session <path>`, `--snapshot-json` (stdout), `--snapshot-out <path>`, `--sample-interval-ms`, `--live-window-minutes`, `--max-series`, `--offline`, `--help`.
- Security rules: loopback default; non-loopback bind without token fails startup; token comparison uses `CRYPTO_memcmp` (or a constant-time loop over fixed-size digest) and never appears in logs, errors, responses, or URLs; TLS requires both cert and key, fails startup if missing/invalid or if built without OpenSSL; TLS mode binds only a TLS listener. Compile-time `NEXIGEN_OBSERVE_HAS_TLS` gates the OpenSSL adapter; no OpenSSL types leak into non-HTTP targets or installed headers.
- UI authentication: UI uses `fetch` streaming for SSE so it can send `Authorization: Bearer`; token kept in memory or `sessionStorage`, never placed in a URL/query.
- Read-only enforcement by construction:
  - Router table contains only GET handlers; method dispatch rejects everything else before routing (`405`, `Allow: GET`); no control route exists.
  - Live layer creates only `com::Node`, read-only `FieldListener<...>`/event subscriptions, and `chrono::TimeBaseReader`; it has no `Publisher`, `Client`, `Server`, `EventNotifier` creation or request/response API. Static/source tests assert no publisher/control creation in `src/live`/`src/http`.
  - All artifact, `/proc`, `/sys`, session, and config opens use `O_RDONLY`/`std::ifstream` read mode; no `mkdir`, truncate, chmod, or write call exists in the observer sources except stdout/snapshot output. `--snapshot-out` refuses paths under the monitored run directory or session directory.
  - Offline mode never constructs `com::Node`, never opens shared memory, and never links runtime code that starts a COM participant. Live snapshot uses the same model as the HTTP API.

### D3. Live status subscriptions, liveness model, and degradation matrix

Subscriptions are fixed and run-scoped:

| Source | Service / path | Payload | Cadence / TTL | Observer behavior |
|---|---|---|---|---|
| EM | `Nexigen/<run_id>/EM/Status` (+ companion `/Event`) | `exec::SuiteStatusSnapshot` (≤256 apps) | transitions + 1 Hz / 3 s | latest value + event wake; stale/absent explicit |
| PHM | `Nexigen/<run_id>/PHM/Status` (+ `/Event`) | `phm::PhmStatusSnapshot` | transitions + 1 Hz / 3 s | supervision, health, claim, checkpoint freshness |
| SM | `Nexigen/<run_id>/SM/Status` (+ `/Event`) | `sm::SmStatusSnapshot` | transitions + 1 Hz / 3 s | bounded group states |
| Recorder | `Nexigen/<run_id>/RecorderStatus` (+ `/Event`) | `recorder::RecorderStatus` | 500 ms / 2 s | optional; state/counters/session |
| Metrics | `Nexigen/<run_id>/Metrics` (+ `MetricsEvent`) | `MetricFrame` with bounded labels/gap metadata/statistics | per producer (bridge default 5 s; TTL `max(3×publish_interval,5 s)`, fallback 15 s) | read-only subscriber; live series with optional min/max/stddev/count, explicit gap/stale/absent/missing-producer state |
| Time base | POSIX shm `/nexigen-timebase-<suite_id>` via `chrono::TimeBaseReader` | `chrono::TimeBaseBlock` | block heartbeat/generation | status, sync mode, offsets, uncertainty; read-only |
| Durable | `suite.json`, `state/`, session dirs, logs, metrics artifacts | files | cold read-through | offline and history; never mutated |

Forbidden direct subscriptions (never opened): `Nexigen/<run_id>/EM/State/<app>`, `Nexigen/<run_id>/SM/State/<group>`, app readiness/checkpoint/health/claim/recovery channels, `SM/TriggerIn`, and any internal daemon structure. The `Metrics` subscription is strictly read-only (`Subscriber<MetricFrame>` + `EventListener`); the observer creates no publisher/notifier and never writes a telemetry frame. Application phase is read only from EM snapshot/log; PHM `ProcessLifecycleState` stays a separate field.

Liveness model uses three independent source records per application/daemon:
1. **EM**: state, `pid`, `start_ticks`, attempt, snapshot freshness (`age <= ttl`).
2. **OS `/proc`**: matching process identity `(pid, start_ticks)`, threads, cgroup, resources.
3. **PHM**: `SupervisionStatus`, `HealthState` + reported flag, `claim_verified`, checkpoint freshness (`has_checkpoint`, `suspended`, `checkpoints_accepted_total`, `last_checkpoint_id`, `last_checkpoint_mono_ns` on `CLOCK_MONOTONIC_RAW`, `last_checkpoint_age_ms = now_raw - last_checkpoint_mono_ns` when active).

Derived `LivenessState` precedence (highest first), with no `stalled` threshold and no separate app heartbeat:

1. `Conflict`: current sources contradict each other (e.g. fresh EM `starting`/`running` with no matching `/proc` identity, terminal EM state with matching live `/proc`, or PHM reporting expired/dead supervision while EM+/proc say alive).
2. `Absent`: EM terminal state (`exited`/`stopped`/`failed`) or `/proc` has no matching identity with EM not live/current.
3. `Alive`: `/proc` identity matches and EM snapshot is fresh with `starting`/`running` and PHM (when supervised) does not contradict.
4. `Stale`: evidence exists only from a stale EM/PHM snapshot or status.
5. `Unknown`: no usable source (EM absent, `/proc` unreadable, PHM not supervised/unavailable).

`last_checkpoint_age_ms` is shown with `checkpoints_accepted_total`; `suspended` suppresses hang implication; unverified claims never update freshness; missing supervision is `not_supervised`, never `dead`.

Infrastructure daemons share this model with source-specific rows:

- EM: `EM/Status` + `/proc` + `suite.json/state/exit`, `execution_manager.jsonl`, `exec` logs/metrics; unavailable => suite/attempt stale, app liveness from `/proc`/PHM, no invented phase.
- `recd`: `RecorderStatus` + `/proc` + `recorder.jsonl`/session/.nxrec/metrics; absent/stale => `recorder: unavailable (optional)`, never gating RootFG/apps; state != Recording, `io_errors`, `gaps_written`, session gaps, spool overflow visible.
- `chronod`: `TimeBaseBlock` via reader + `/proc` + `chrono.jsonl`/`.nxrec` time-base records/logs/metrics; lost/degraded/stale => `TimeBaseLost`/`UtcUnresolved`; UTC unresolved while `mono_ns` remains.
- SM: `SM/Status` + `/proc` + `sm-audit.log`/logs/metrics; unavailable/stale => group states stale/unavailable, last values not current.
- PHM: `PHM/Status` + `/proc` + `phmd-faults.log`/logs/metrics/health events; unavailable/stale => supervision/health/checkpoint-freshness unavailable, never `Ok`.
- `ObserveDegradation` codes: `TimeBaseLost`, `UtcUnresolved`, `SmUnavailable`, `SmStale`, `PhmUnavailable`, `RecorderUnavailable`, `EmUnavailable`, `EmStale`, `ProbeUnavailable`.

Desired-versus-actual extraction:

| Category | Desired source | Actual source |
|---|---|---|
| CPU affinity | `suite.json` `AppSpec.cpus`/`resource_group.cpus`, demon `ThreadSpec.cpus`, resolved `background_cpus` | `/proc/<pid>/task/*/status` `Cpus_allowed_list` |
| RT policy/priority/nice | daemon `main_thread`/`bg_thread`, `allow_rt_priority`, legacy overrides | `/proc/<pid>/task/*/stat`/sched fields; `ThreadApplyReport`/service flags when published |
| Memory/CPU limits | `resource_group` limits (`memory_limit_mb`, `cpu_quota_us`/`cpu_period_us`, `memory_max_mb`) | `/proc/<pid>/limits` `RLIMIT_AS`, `/proc/<pid>/status` `VmLck`, cgroup `cpu.max`/`memory.max`/`cpu.stat` |
| cgroup/lock memory | session/manifest/daemon config (`lock_memory`, run cgroup path) | `/proc/<pid>/cgroup`, `mlock_applied`/status flags |

Missing actual source renders unavailable, never a match. `cpu.max` is labeled CFS-only; RT is accounted via `cpu.stat` and `/proc`.

### D4. Bounded live ring, concurrency, and exact memory layout

**Thread model.** One background `observe-collector` thread is the single writer of all live model state: it drives a `com::WaitSet` for status events, a 1 s `CLOCK_MONOTONIC_RAW` timer, and the host collector (with per-source cache intervals: interrupts/softirqs/CPU 1 s, sensors 5 s, inventory/DMI 60 s). HTTP/SSE runs on one `observe-http` epoll thread plus bounded per-client queues; snapshot-json reads a consistent snapshot. There is more than one consumer but exactly one writer per ring/point; **no per-thread multi-producer sharding is used (`shards = 1`)**, eliminating CAS contention and cross-shard ordering. Workers are ordinary named background threads (best-effort affinity via `runtime::ThreadSpec`, no RT priority, no `mlockall`).

**Fixed allocation** (all allocated once at startup; default `kMaxSeries = 128`, `kWindowSamples = 3600`, `kEventSlots = 2048`, `kGapSlots = 32` per series):

| Structure | Exact layout / size | Count | Total |
|---|---|---|---|
| `RingHeader` | `alignas(64) { std::atomic<uint64_t> tail; std::atomic<uint64_t> dropped; std::atomic<uint64_t> resync_epoch; uint8_t pad[40]; }` = 64 B | 1 | 64 B |
| `EventRingSlot` | `alignas(64) { std::atomic<uint64_t> seq; uint64_t mono_ns; uint64_t utc_ns; uint16_t kind; uint16_t flags; uint32_t payload_size; std::byte payload[992]; }` = 1024 B | 2048 | 2,097,152 B (2.00 MiB) |
| `SeriesMeta` | `alignas(64) { std::atomic<uint64_t> write_seq; std::atomic<uint64_t> gap_epoch; uint64_t first_mono_ns; uint64_t reserved[5]; }` = 64 B | 128 | 8,192 B (8 KiB) |
| `MetricPointSlot` | `alignas(8) { std::atomic<uint64_t> seq; int64_t t_mono_ns; int64_t t_utc_ns; double value; double min_value; double max_value; double stddev; uint64_t count; }` = 64 B (`t_utc_ns == INT64_MIN` encodes null; `values` is last_value/current, stats fields zero/`count=0` when absent) | 128 × 3600 | 29,491,200 B (28.13 MiB) |
| `SeriesGapSlot` | `alignas(16) { int64_t start_mono_ns; int64_t end_mono_ns; uint8_t reason; uint8_t pad[7]; }` = 24 B | 128 × 32 | 98,304 B (96 KiB) |
| `StatusCell` | `alignas(64) { std::atomic<uint64_t> seq; uint8_t pad[56]; std::byte data[16384]; }` = 16,448 B | 8 (EM, PHM, SM, Recorder, TimeBase, Derived, Bridge, Probe) | 131,584 B |
| `HostCell` | same layout with `data[65536]` = 65,600 B | 1 | 65,600 B |
| **Live model subtotal** | | | **31,984,512 B (≈ 30.5 MiB)** |
| `SseClientQueue` | `4 × alignas(64)` atomics (`head`, `tail`, `resync_requested`, `dropped` = 256 B) + `32 × SseQueueSlot` (`alignas(64) { std::atomic<uint64_t> seq; uint32_t len; uint32_t kind; std::byte payload[16368]; }` = 16,384 B) = 524,544 B (≈512 KiB) | ≤ 8 SSE clients | 4,196,352 B (4.00 MiB) |
| HTTP per-client output buffer | 65,536 B | ≤ 32 clients | 2,097,152 B (2.00 MiB) |
| **Worst-case bounded total** | | | **38,278,016 B (≈ 36.5 MiB)** |

Host parser scratch, JSON serialization working memory, and offline page buffers are bounded cold-path allocations separate from the preallocated model; they are capped per request (e.g. 1 MiB response page / 16 KiB SSE batch) and freed after use. `EventRingSlot` payload is a compact binary event (log record, status delta, host summary), not pre-rendered JSON; `metric_batch`/`log_batch` are chunked so each SSE `data:` payload fits the 16,368-byte slot.

**Atomic protocol and memory orders:**

- `EventRing` single-writer overwrite ring: producer increments logical `seq`, writes `seq` odd (`memory_order_relaxed`), copies fields, writes `seq` even (`memory_order_release`), then advances `RingHeader::tail` (`memory_order_release`). Readers load `tail` (`memory_order_acquire`) to compute the valid window, read a slot with `seq` load (`memory_order_acquire`), copy payload, and re-load `seq` (`memory_order_acquire`) to verify it stayed even and unchanged. On mismatch/changes, 64 bounded retries then report a gap/resync. `dropped`/`resync_epoch` updates use `fetch_add(1, memory_order_relaxed)`; `resync_epoch` is read with `memory_order_acquire`.
- `MetricPointSlot` per-point seqlock (single writer): `seq` odd `memory_order_relaxed`, write `t_mono_ns`/`t_utc_ns`/`value`, `seq` even `memory_order_release`; ring overwrite follows `write_seq` and advances slot index modulo 3600. Reader: load `seq` (`memory_order_acquire`), require even, copy fields, re-load `seq` (`memory_order_acquire`); mismatch retries (≤64) then gap marker. `SeriesMeta::write_seq`/`gap_epoch` use store `memory_order_release` / load `memory_order_acquire`; gap appends use slot release/acquire same as event slots.
- `StatusCell` snapshot seqlock: writer stores `seq` odd (`memory_order_relaxed`), encodes bounded snapshot bytes, stores `seq` even (`memory_order_release`); reader loads even with `memory_order_acquire`, copies, re-verifies `seq` with `memory_order_acquire`; retry limit 64 then returns stale/unavailable.
- `SseClientQueue` SPSC: producer (dispatcher thread) loads `head` (`memory_order_acquire`), checks free slots, writes slot with `seq` odd/even `relaxed`/`release` and payload, stores `tail` (`memory_order_release`). Consumer (socket writer) loads `tail` (`memory_order_acquire`), reads slot, advances `head` (`memory_order_release`). On full queue producer increments `dropped` (`memory_order_relaxed`) and stores `resync_requested` (`memory_order_release`); consumer clears it with `exchange(false, memory_order_acq_rel)` and emits `resync_required` with last cursor. `head`/`tail` live on separate 64-byte cache lines; every `SseQueueSlot` is 64-byte aligned; `std::atomic<bool> stop` uses relaxed load/store where only liveness is required.
- Collector start/stop uses `std::atomic<bool>` with release store/acquire load; no mutex or condition variable is on the sampling/publish path. HTTP active-client count uses `fetch_add`/`fetch_sub` with `memory_order_acq_rel`; configuration is immutable after startup except an atomic stopped flag.

**Ring overflow/eviction policy:** ring overwrite drops the oldest slot, increments `dropped`, records a `SeriesGap` with `GapReason::LiveRingOverflow` (or event-ring overflow marker), and bumps `resync_epoch` so SSE clients can be told to resync; excess series beyond `max_series` are rejected from admission with an explicit gap/diagnostic rather than unbounded allocation.

**Live sampling and history:** default sample interval 1000 ms; window 60 min = 3600 samples; `LiveRingConfig` validates these bounds. Metrics frames append points on arrival at the frame timestamp (no 1 s duplicate), with `DescriptiveStatistics` `last_value` in `values` and optional min/max/stddev/count arrays; gap/validity frames produce `SeriesGap` entries. Bridge freshness TTL is `max(3 × suite.json metrics_bridge.publish_interval_ms, 5 s)` (fallback 15 s). No files are written for the live ring; restart yields an empty live window. Read-through adapters page by source cursor/offset, never copy an entire session: `recorder::SessionTail` for live `.nxrec` (rotation, CRC, incomplete tail, schema decoding, gap markers), `recorder::SessionReader` for offline, tailers for `execution_manager.jsonl`, `chrono.jsonl`, `sm-audit.log`, `phmd-faults.log`, and bounded readers for `metricsd` history JSONL, `logd` JSONL, and `traced` artifact inventory (trace spans themselves deferred Phase 2). Malformed/CRC-failed records produce explicit gaps and skipped counts, not abort.

**Offline and snapshot-json format:** `--offline`/`--session`/`--run-dir` discover `suite.json`, session manifests, logs, and artifacts with read-only opens; source records are tagged `offline` and live-only sources render `unavailable`. `--snapshot-json` builds one document using the same envelope/value builders: `{"schema_version":"observe.v1","generated_mono_ns":...,"time_base":{...},"mode":"snapshot"|"offline"|"live","overview":{...},"host":{...},"suites":[...],"apps":[...],"sessions":[...]}`. Key order and field presence are deterministic for golden tests; output goes to stdout or `--snapshot-out` (rejecting paths under monitored run/session directories). Snapshot mode never opens a listener; failures exit non-zero with a stderr diagnostic and no partial file (write via temp+rename only for explicit output path? To remain strictly read-only outside monitored dirs, write once after successful build; no temp in run dirs).

### D5. Host/hardware L1 collector

- The L1 collector accepts injectable read-only roots (`proc_root = "/proc"`, `sys_root = "/sys"`) for fixture tests; production reads read-only under those roots. A bounded source reader returns `Result`/`HostSourceStatus` and never throws. Missing (`ENOENT`), permission (`EACCES/EPERM`), malformed, and transient (`EINVAL`, `EIO`) files degrade only that source and rate-limit diagnostics. Parser loops have fixed capacities (CPUs, IRQs, sensors, devices) with deterministic overflow counts, no per-sample heap growth.
- Sources and paths:
  - CPU: `/proc/cpuinfo`, `/sys/devices/system/cpu/online|present|possible`, `/sys/devices/system/cpu/cpu*/topology/*`, `/sys/devices/system/cpu/cpu*/cache/index*/{level,type,size,ways_of_associativity,coherency_line_size}`, `/sys/devices/system/cpu/cpu*/cpufreq/*`, `/sys/devices/system/cpu/cpu*/cpuidle/state*/*`, `/sys/devices/system/cpu/cpu*/microcode/version`, `/sys/devices/system/cpu/vulnerabilities/*`, `/sys/devices/system/node/node*/*`.
  - Interrupts/IRQs: `/proc/interrupts`, `/proc/softirqs`, `/proc/irq/*/smp_affinity_list`, `/proc/irq/*/effective_affinity_list`, `/proc/irq/*/affinity_hint`, `/sys/bus/pci/devices/*/{irq,link/*}` and `/proc/irq/*` mapping; warnings computed from per-sample deltas over elapsed 1 s (`CLOCK_MONOTONIC_RAW`): high IRQ rate (default >20,000/s per CPU or >50,000/s total), high softirq rate (default >50,000/s per CPU), imbalance (busiest CPU >4× median and >100/s), RT-core overlap (IRQ effective/smp affinity intersects RT CPUs from desired suite `ThreadSpec`/`allow_rt_priority` or `/proc/<pid>/task/*/stat` RT tasks); thresholds are validated tool-local constants with defaults; no writes to `/proc/irq` or affinity.
  - Sensors/power/reliability: `/sys/class/thermal/*`, `/sys/class/hwmon/hwmon*/*`, `/sys/class/powercap/intel-rapl*/*`, `/sys/class/power_supply/*`, `/sys/devices/system/edac/*`, `/sys/bus/pci/devices/*/aer_dev_*`, `/sys/kernel/iommu_groups/*`, `/sys/class/nvme/nvme*/*`, `/sys/bus/iio/devices/*`, `/sys/class/ptp/*`, `/sys/bus/usb/devices/*`, `/sys/block/*`, `/sys/class/net/*`, `/sys/class/dmi/id/*` (or `/sys/devices/virtual/dmi/id/*`), PCIe link speed/width. Sensor warnings compare value against `*_max`/`*_crit`/hwmon limits; EDAC/AER non-zero counters warn. Caching intervals: 1 s CPU/interrupts/softirqs, 5 s sensors/power, 60 s inventory/DMI.
- L2/bridge: `nexigen-probe` and its unprivileged `nexigen-metrics-bridge` are separate changes; the observer never connects to probe sockets or links `nexigen_probe_protocol`. L2 series and probe health arrive as labeled `MetricFrame`s/`StateGauge` on `Metrics` (with validity/gaps/freshness); the observer associates them by labels/source and reports `ProbeUnavailable` when the bridge/probe state or freshness indicates absence. L3 is an explicit unsupported/Phase 2 non-goal with no collector/route. The observer's own L1 collector remains for host detail/inventory/warnings; bridge metrics are canonical for numeric metric series.

### D6. HTTP/SSE API, static serving, auth/TLS

- Tool-local epoll HTTP/1.1 server (not hub's server): nonblocking sockets, bounded request line 4 KiB, headers 8 KiB, URL 2 KiB, max 32 concurrent HTTP clients, max 8 SSE clients, 64 KiB per-client output buffer, 503 on client limit; HTTP/1.0 and HTTP/1.1 keep-alive; malformed/oversized requests return bounded 400 or close. No request body is consumed for GET; anything non-GET returns 405 `Allow: GET`.
- Version `observe.v1`; envelope always `{schema_version, generated_mono_ns, time_base, ...payload}` where `time_base` is `TimeBaseInfo {resolved, utc_offset_ns?, status, sync_mode, generation}`. Time series always `{t_mono_ns:[], t_utc_ns:[...], values:[], gaps:[{reason,start_mono_ns,end_mono_ns}]}`; `t_utc_ns[i]` is `null` while unresolved. `DescriptiveStatistics` series additionally carry aligned optional `min_values`, `max_values`, `stddev_values`, `count_values` arrays while `values` carries `last_value`; scalar series omit/leave them empty. `GapReason` includes `IoxRingOverflow`, `StreamDiscontinuity`, `LiveRingOverflow`, `RecorderUnavailable`, `ClientResync`, and mapped metric validity/gap reasons. `ApiError {status, code, message}` with bounded message (≤256 bytes, no paths/stacks).
- Routes:
  - `GET /healthz` (no `GET /metrics` route: `/metrics` returns ordinary 404; no Prometheus/OpenMetrics export exists)
  - `GET /api/v1/overview`
  - `GET /api/v1/host`, `/host/interrupts`, `/host/sensors`, `/host/inventory`
  - `GET /api/v1/suites`, `/suites/<suite_id>`
  - `GET /api/v1/suites/<suite_id>/apps/<app>` and suffixes `/resources`, `/metrics`, `/logs`, `/events`, `/scheduling`, `/attempts`, `/manifest`
  - `GET /api/v1/scheduling`, `GET /api/v1/logs` (timeline/filter pagination)
  - `GET /api/v1/sessions`, `/sessions/<id>`, `/sessions/<id>/history`
  - `GET /api/v1/stream` (SSE; query filters `since`, `suite`, `app`, `kinds`)
  - static `GET /`, `/index.html`, `/app.js`, `/style.css`, `/vendor/uplot/*`
- SSE: `text/event-stream`, `id:<monotonic cursor>`, `event:<type>`, `data:<json>`; event types `entity_delta`, `metric_batch`, `log_batch`, `event`, `app_phase`, `gap`, `resync_required`; heartbeat comment every 15 s when idle. Each client has a cursor; `Last-Event-ID` (or `since`) resumes within the retained ring, otherwise starts with a consistent snapshot/resync. Dispatcher renders bounded batches ≤16 KiB and pushes into each client's SPSC queue; overflow sets `resync_requested`, consumer emits `resync_required {last_cursor, reason}` (and a `gap` if source gap bounds are known), then a client reconnect refetches a consistent snapshot; no unbounded server buffering. Slow clients never block collector/other clients and are closed after repeated no-progress writes.
- Pagination/limits: `limit` default 200, max 1000 (capped); `since`/`until` monotonic bounds validated; cursor opaque bounded string; malformed -> 400. Errors never mutate state.
- Auth/TLS: token file/env loaded once; constant-time comparison; every non-static route (and static if configured, consistent policy: all routes) requires bearer token when configured; 401 + `WWW-Authenticate: Bearer` with no body leak; token never logged/echoed. TLS adapter uses OpenSSL 3 when available, wraps accepted sockets, supports cert/key pair validation at startup, rejects plaintext by serving only TLS listener; missing TLS support with TLS flags fails startup. Security headers on UI: `Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, API `Cache-Control: no-store`.
- Static assets: `scripts/embed_assets.py` reads `ui/` at build time and generates `src/assets/generated_assets.cpp` as byte arrays with content types and hashes; CMake custom command depends on asset list; no runtime filesystem lookup and no Node. Vendored `uPlot` (MIT, minimal JS/CSS) with `LICENSE`; chart rendering uses only embedded assets. Same-origin only; no inline script except the embedded app.js allows CSP `script-src 'self'`.

### D7. Web UI behavior and time policy

- Single-page app with hash/history routes for: Overview; Host & Hardware (Interrupts & IRQ, Sensors/Power, Inventory); Suites; App/Instance (Overview, Resources, Metrics, Logs, Events, Scheduling, Attempts, Manifest); Scheduling & Affinity; Logs/Timeline; Sessions/Offline. Navigation preserves entity selection; unknown/empty states are explicit.
- Rendering model: source cards show EM, `/proc`, PHM, derived liveness separately with freshness badges; health causes/degradations are distinct chips; desired vs actual fields show desired source, actual source, and mismatch highlight; checkpoint age and accepted count shown without any `stalled` string/derived state; PHM unavailable never styled healthy; app phase only from EM source with unknown when missing. UI has no mutation controls.
- Time module: uses only server `time_base` + series/log/event `t_mono_ns`/`t_utc_ns`; when `time_base.resolved` is false (or time base lost/stale) shows `UTC unresolved` and monotonic `mono_ns`/ages; never computes event time from `Date.now()` or browser locale for unresolved samples. Resolved UTC is formatted from server-supplied UTC; raw `mono_ns` visible in detail/tooltip.
- Offline: same pages/API; offline badge; live-only panels render unavailable; Sessions/Offline lists artifacts and opens read-only with gaps/boundaries.
- SSE client uses `fetch` streaming to send bearer token header; reconnect with bounded exponential backoff and `Last-Event-ID`; on `gap`/`resync_required` refetches consistent snapshot before resuming; 401 prompts for token; token stored in memory/sessionStorage, removed on logout/disconnect, never in URL.

### D8. Testing, verification, and documentation strategy

- Unit tests (`tools/nexigen-observe/tests/`, registered in CTest, scenario annotations where applicable): conversion round-trips/hostile JSON for every value type and enum (`ObserveRunMode`, `ObserveConfig`, `LivenessState`, `ObserveDegradation`, `LivenessAssessment`, `LiveRingConfig`, `HostWarningKind`, `HostWarning`, `HostSourceStatus`, `HostSnapshot`, `ObserveEnvelope`, `TimeBaseInfo`, `TimeSeries` with stats arrays, `SeriesGap`, `GapReason`, `SseEventType`, `ApiError`); golden JSON fixtures for envelopes, series, snapshot documents; proc/sys fixture trees for host parsers, missing/permission/malformed files, warnings; status/TTL/liveness derivation table with mock publishers and forbidden-channel assertions; mock `MetricFrame` publisher covering bounded labels, statistics `last_value`/min/max/stddev/count, gap/validity, TTL derived from suite publish interval, producer loss/staleness, and no-publish assertion; ring capacity/atomic stress under TSan/ASan and allocation-trap tests on ring publish/sample update; SSE slow-client gap/resync, cursor resume, queue bound; HTTP parser bounds/keep-alive/404-for-`/metrics`/405/503; auth/TLS integration; read-only filesystem check (mtime/checksum after crawl) and source scan for banned write/publish symbols and probe-protocol linkage; offline/session-tail/read-through fixtures; snapshot stdout/output-path refusal.
- Build gates: Debug, Release (`-O3 -march=native -flto` with existing latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`), ASan (`-DNEXIGEN_ENABLE_ASAN=ON`); 100% unit tests; canonical COM matrix `scripts/run-test-matrix.sh -j 64` sequentially (never parallel heavy builds) plus COM-free configure/build assertion that `nexigen-observe` is absent; static gates (`check_layering.py`, `check_layering_review_rules.py`, `check_rtti_policy.py`, `check_result_value.py`, `check_complexity.py`, `check_naming.py`, `clang-format`, `check_docs_links.py`, `check_architecture_docs.py`, scenario map/traceability/coverage ratchets).
- Docs: Doxygen (`/// @brief`, `@param`, `@return`, `@tparam`) on all touched/new headers (tool-local headers and any `include/` if ever touched); `docs/architecture.md` updated tool/module tables and Mermaid diagrams showing the new application/tool-local architecture (tool-local libraries, live/host/HTTP/SSE/UI paths, read-only boundaries); `GLOSSARY.md`/`GLOSSARY_RUS.md` terms (`nexigen-observe`, liveness source, derived liveness, live ring, snapshot JSON, UTC unresolved); new `docs/observe.md` operator guide; `docs/agents/architecture-rules.md` rule 3.7 note for tool-local observability libraries; verified by `check_architecture_docs.py` and docs-link checks.

### D9. Semantics of serialization types

All tool-local value types in D2/D3/D5/D6 are cold-path diagnostics/serialization types under `nexigen::observe`:

- Enums: `[[nodiscard]] constexpr std::string_view to_string(E) noexcept`, `from_string(std::string_view, E&) noexcept -> bool`, ADL `to_json`/`from_json` inspecting strings without throwing, and `std::formatter<E>` delegating to `std::string_view`.
- Structs: member `std::string to_string() const`, free `to_string(const T&)`, ADL `to_json`/`from_json` (replacing/restoring only on valid shape; arrays/wrong types leave target unchanged), `std::formatter<T>` output equal to `to_string()`.
- Internal non-serializable mechanisms (rings, slots, HTTP server, collector state) are intentionally not public/value types and have no JSON surface; their correctness is covered by concurrency/unit tests.

## Risks / Trade-offs

- **Prerequisite contract drift** (`SuiteStatusSnapshot`, `PhmStatusSnapshot`, `SmStatusSnapshot`, `SessionTail`, `ThreadApplyReport`) → isolate each producer in a tool-local adapter that compiles only against the public prerequisite headers; add contract/compile tests when prerequisites land; no duplicate prerequisite types in observe.
- **Kernel-variant `/proc`/`/sys` formats** → source reader reports availability/error per path; fixtures cover missing/permission/malformed/partial trees; never fabricate zeros; cache slow sources.
- **Concurrency/seqlock bugs** → single-writer invariant documented and enforced; explicit `relaxed`/`acquire`/`release` orders; TSan stress + ASan + bounded retry/gap behavior; no shared `std::mutex` on rings.
- **Slow SSE or many clients consuming memory** → fixed per-client 512 KiB queue and client caps; overflow emits `resync_required`; no per-client unbounded buffer; HTTP client cap returns 503.
- **Read-only/security violation** → GET-only router, no publish/client symbols in live code, read-only opens, snapshot output-path refusal, token redaction, loopback default, TLS pair validation; static and integration tests enforce.
- **Memory budget with many series** → fixed default 16.3 MiB live model, max series validated 1–1024 and the ring allocation scales predictably (about 115 KiB per admitted series); admission over budget yields explicit gap/diagnostic instead of heap growth.
- **TLS dependency availability** → optional OpenSSL 3 adapter target; enabling TLS without it fails startup clearly at runtime/flag validation; COM-free and non-TLS builds unaffected.
- **Prerequisite recorder fallback names** → this change reads run-scoped services only once `run-scoped-platform-channels` lands; tests use run-scoped names and assert no legacy fallback subscription.
- **UI vendored chart drift/security** → pin exact vendored file hashes/license in repo, CSP restricts to self, no external requests.

## Migration Plan

1. Land prerequisites (`run-scoped-platform-channels`, `platform-status-snapshots`, `rootfg-daemon-runtime-placement`, `retire-prometheus-exposition`, `metrics-observable-labels`), then `nexigen-probe` (stabilizes `tools/probe-protocol`/`nexigen_probe_protocol` and the probe server) and `nexigen-metrics-bridge` (the sole probe client publishing labeled L1/L2/probe-health series to `Metrics`), relying on existing `platform-daemon-observability`; do not modify them in this change.
2. Add `tools/nexigen-observe/` scaffolding, CMake option/targets, tool registration, value types/serialization, and offline/snapshot foundations.
3. Implement host L1 collector and fixtures; implement live subscriptions, liveness model, ring/atomics, read-through/offline, and desired-vs-actual (no Prometheus/OpenMetrics exporter).
4. Implement HTTP/SSE server, auth/TLS, static assets, and embedded UI pages.
5. Add tests, scenario bindings, sanitizer/latency/matrix verification, and docs/architecture/glossary updates.

Rollback: the change is additive and isolated under `tools/nexigen-observe/` plus build/registration/docs edits; removing the `NEXIGEN_BUILD_OBSERVE` option and tool directory reverts it without touching existing modules, wire contracts, or prerequisite changes. No existing channels or files are modified by runtime behavior.
