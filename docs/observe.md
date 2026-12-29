# nexigen-observe — read-only observability console

`nexigen-observe` is a Linux/COM-only, read-only observability application built
from tool-local libraries under `tools/nexigen-observe/`. It exposes host L1
facts, suite/application status, desired-versus-actual placement, bounded live
series, own-log console records, durable history, and offline snapshots through
a versioned HTTP/JSON/SSE API and an embedded English Web UI. Host/hardware
parsing, caching, source statuses and warning evaluation are delegated to the
shared build-tree-only `tools/host-facts/` layer (`nexigen_host_facts`,
ADR 0106); `nexigen_observe_host` is the thin `HostSnapshot`/JSON adapter and
preserves the `HostSnapshot` sections, source ids/statuses, warning kinds and
HTTP/SSE/UI/offline output unchanged. It never starts,
stops, restarts, triggers, or configures observed processes, files, or
daemons.

## Build and modes

The tool is built only when `NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_BUILD_TOOLS=ON`,
and Linux are active; `NEXIGEN_BUILD_OBSERVE` defaults to `ON` on that
configuration. Forcing `NEXIGEN_BUILD_OBSERVE=ON` with COM disabled fails
configuration with a clear diagnostic, and COM-free builds omit every observe
target. The observer does not link `nexigen_probe_protocol` or any probe binary,
and is the sole observability console after `nexigen-hub` was retired
(ADR 0133); the retired hub-only raw-file stream replay, multi-root
`--run-dir` discovery and COM-free console are intentionally not replicated. OpenSSL 3 is auto-detected with `find_package(OpenSSL 3
QUIET)`: when found, `NEXIGEN_OBSERVE_HAS_TLS` enables HTTPS on the HTTP target
only; otherwise the HTTP-only build remains valid and TLS flags fail startup
clearly.

Run modes are `live` (default), `offline`, and `snapshot`.

```bash
nexigen-observe --help
nexigen-observe --snapshot-json --offline --run-dir /run/suite --session /run/suite/sessions
nexigen-observe --listen 127.0.0.1:8090 --run-dir /run/suite
```

## Configuration

Configuration precedence is `CLI > --config <path> > defaults`. JSON
configuration is strict: unknown keys, wrong types, invalid thread specs,
out-of-range values, malformed listen addresses, or non-loopback binds without
a token fail startup before creating the log directory or opening a listener.
Diagnostics redact authentication tokens.

Defaults: `listen=127.0.0.1:8090`, sample interval 1000 ms, live window 60 min,
`max_series=128`, `logging.directory=./logs/observe`,
`logging.file_name=observe.jsonl`, `logging.level=info`, 64 MiB size segments,
8 retained files / 512 MiB retention, inherited `SCHED_OTHER` thread placement,
no memory/fd limit override, and `allow_rt_priority=false`.

CLI flags: `--config`, `--listen`, `--auth-token-file`, `--tls-cert`,
`--tls-key`, `--run-dir`, `--session`, `--snapshot-json`, `--snapshot-out`,
`--sample-interval-ms`, `--live-window-minutes`, `--max-series`, `--log-dir`,
`--log-level`, `--log-max-file-size-bytes`, `--log-max-files`,
`--log-max-total-bytes`, `--offline`, and `--help`.

Nested configuration sections:

- `logging`: `directory`, `file_name`, `level`
  (`verbose|debug|info|warning|error|fatal`), `max_file_size_bytes`,
  `max_files` (`0` unlimited), `max_total_bytes` (`0` unlimited).
- `threads`: optional `main`, `collector`, `http`, `file_logger`
  `runtime::ThreadSpec` values. Omitted roles inherit process attributes.
  `BestEffort` failures log a warning; `Required` failures abort before
  listeners or partial workers start. `FIFO`/`RR` require
  `resources.allow_rt_priority=true` and unbounded inherited `cpu.max`.
- `resources`: `memory_limit_bytes` (`0` unlimited), `max_open_files` (`0`
  unlimited), `allow_rt_priority`, and read-only `cgroup` audit
  (`expected_path`, `cpu_quota_us`, `cpu_period_us`, `memory_max_bytes`,
  `pids_max`). Limits are validated against the startup memory/fd plan and
  inherited hard limits, then lowered only; limits are never raised and
  cgroups are never written.

## Security

The default listener is loopback `127.0.0.1:8090`. Binding a non-loopback
address requires an authentication token, loaded from `--auth-token-file`
(which wins) or `NEXIGEN_OBSERVE_TOKEN`. Requests must send
`Authorization: Bearer <token>`; comparison is constant-time and missing or
wrong tokens receive `401` with `WWW-Authenticate: Bearer`. Tokens never appear
in URLs, responses, logs, or stored client preferences.

TLS is opt-in and requires both `--tls-cert` and `--tls-key`. Invalid,
mismatched, or unavailable TLS support fails startup before binding. A TLS
listener serves only HTTPS (plaintext requests are not served).

## Own logging and Console

`nexigen-observe` writes JSON-lines through `logging::FileLogger` using
`RotationSchedule::None`, size segments (`observe.jsonl`, `observe.1.jsonl`,
...), nested `FileLogPolicy` retention fields (`file().max_files`,
`file().max_total_bytes`) and canonical `worker_thread()` placement. The
observe file logger constructs a `ValidatedFileLoggerConfig` through its nested
`Builder` (and validated settings mapping) before `FileLogger::initialize`
(ADR 0120). The configured
`logging.directory` is the single explicit
server-side write exception; it is validated to be outside monitored run,
session, and artifact paths, outside `/`, `/proc`, `/sys`, `/proc/irq`, and
`/sys/fs/cgroup`, and not a symlink.

Runtime records are also mirrored into a fixed preallocated 2 MiB
`ObserveConsoleRing` (8 shards × 256 slots × 1024 B with cache-line-aligned
heads). Producers write wait-free into their role shard; readers validate
seqlock slots, get bounded UTF-8-safe truncation (960-byte payload), and
receive explicit gap/dropped state when the cursor predates the retained
window. Startup `OBS-BOOT` errors go to structured stderr before the logger is
available; stdout stays clean for `--snapshot-json`. No `ConsoleLogger` is
used.

## JSON contracts

The external JSON and SSE payloads are registered in `quality/json-schemas.tsv`
(ADR 0107): `observe-http-api` (`schemas/observe/observe-http-api.schema.json`),
`observe-sse-events` (`schemas/observe/observe-sse-events.schema.json`),
`observe-host-snapshot` (`schemas/observe/observe-host-snapshot.schema.json`),
`observe-ui-preferences` (`schemas/observe/observe-ui-preferences.schema.json`)
and `observe-config` (`schemas/observe/observe-config.schema.json`). Golden
valid/invalid examples under `schemas/examples/observe-*/` are validated by
`cmake/check_json_schema_compatibility.py`; generated build-tree-only C++
descriptors are checked by `cmake/check_json_contract_generated.py` and
`nexigen_observe_json_schema_conformance_tests` validates real `ObserveEnvelope`,
`ApiError`, all eight SSE events, `HostSnapshot`, UI preference profiles and
strict `ObserveConfig` loading through them. `nexigen-observe` runtime behavior
and production C++ have no dependency on schema files or the descriptor
support library. Breaking contract changes require a higher schema version and
a new accepted ADR (`docs/agents/json-schemas.md`,
`docs/agents/json-schema-conformance.md`). `ObserveConfig` strict JSON parsing
runs the owner-local generated production validator
(`tools/nexigen-observe/src/generated/json_schema_validation.hpp`) before
staged projection; its field-coverage emitter/parser probes are registered in
`quality/json-schema-field-coverage.tsv` and
`tests/contracts/fixtures/field-coverage-probes.tsv`, including the
`parser-partial` profile probe enforced by
`cmake/check_json_schema_enforcement.py`
(`docs/agents/json-schema-production-validation.md`,
`docs/agents/json-schema-enforcement.md`, ADR 0110, ADR 0111).

## Endpoints

All API responses carry the `ObserveEnvelope` (`schema_version`,
`generated_mono_ns`, `time_base`). GET-only dispatch returns `405` with
`Allow: GET` for other methods; unknown paths and `/metrics` return `404` with
`ApiError`. `/metrics` is not a Prometheus/OpenMetrics endpoint.

- `GET /healthz`
- `GET /api/v1/overview` (includes read-only `sources` summary)
- `GET /api/v1/host`, `/host/interrupts`, `/host/sensors`, `/host/inventory`
- `GET /api/v1/suites`, `/suites/<suite_id>`, `/suites/<suite_id>/apps/<app>`
  and suffixes `/resources`, `/metrics`, `/logs`, `/events`, `/scheduling`,
  `/attempts`, `/manifest`
- `GET /api/v1/scheduling`, `/api/v1/logs`, `/api/v1/observe/logs`
- `GET /api/v1/sessions`, `/sessions/<id>`, `/sessions/<id>/history`
- `GET /api/v1/stream` (SSE)
- Static embedded assets at `/`, `/index.html`, `/app.js`, `/style.css`,
  `/vendor/uplot/*`, and other embedded UI modules.

SSE emits named events `entity_delta`, `metric_batch`, `log_batch`, `event`,
`app_phase`, `observe_log`, `gap`, and `resync_required`, with monotonic
cursors, `Last-Event-ID` resume, 15 s heartbeat comments, bounded per-client
SPSC queues (32 × 16 KiB), and slow-client `gap`/`resync_required` without
blocking other clients. Limits: 4 KiB request line, 8 KiB headers, 2 KiB URL,
32 HTTP clients, 8 SSE clients, 64 KiB output buffers; excess clients receive
`503`.

`GET /api/v1/observe/logs` supports `after_seq`, minimum `level`, and `limit`
(default 200, max 1000), returning `next_seq`, `dropped`, optional `gap`, and
bounded `ObserveLogRecord` entries.

## Web UI

The embedded UI is written in vanilla ES2022 modules with no framework, Node
runtime, CDN, external fonts, or outbound requests. Vendored chart assets are
pinned uPlot 1.6.32 (MIT; pinned SHA-256 hashes and `LICENSE`) and served from
the binary origin under a same-origin CSP.

Pages and panels: Overview; Host & Hardware (Interrupts & IRQ, Sensors /
Power, Inventory); Suites; App/Instance (Overview, Resources, Metrics, Logs,
Events, Scheduling, Attempts, Manifest); Scheduling & Affinity; Logs /
Timeline; Sessions / Offline; Console (observe-own logs with level filter,
pause/autoscroll, explicit overflow/resync state); and Settings (Appearance,
Layout, Console, Connection, Reset to defaults). Every page is read-only: there
are no start, stop, restart, trigger, delete, edit, or configuration-write
controls, and the browser issues only GET requests. The Console page has no
clear/delete/edit controls.

Status presentation keeps sources separate: EM state and snapshot freshness,
`/proc` identity, PHM supervision/health/claim and checkpoint freshness
(`last_checkpoint_age_ms`, `checkpoints_accepted_total`, `suspended`, using
`CLOCK_MONOTONIC_RAW`), and derived liveness (`alive`/`stale`/`absent`/
`unknown`/`conflict`). There is no invented `stalled` state and no application
heartbeat. Application phase comes only from EM; a missing or stale EM phase
shows unknown and never replaces PHM `ProcessLifecycleState`. PHM unavailable
never renders as healthy. Desired-versus-actual scheduling and limits show
desired/actual values, their sources, and mismatch highlighting; missing actual
sources render unavailable; `cpu.max` is labeled CFS-only with RT accounting
separate.

### Responsive layout, 4K, and UI scaling

Desktop/laptop viewports ≥1024 CSS px are supported with CSS Grid/Flex,
`minmax(0, 1fr)`, `clamp()`, `rem`, `100dvh`, container queries, sticky table
headers, wrapped toolbars, and horizontal scrolling only inside tables/code.
Breakpoints are `ultrawide` ≥2560 px (auto-fit grids up to 4 columns),
`wide` 1600–2559 px, `standard` 1280–1599 px, and `compact` 1024–1279 px
(collapsible sidebar/overlay drawer). Below 1024 px the layout degrades
best-effort without a separate mobile/touch design. System fonts and
`prefers-reduced-motion` are used.

`ui.scale` accepts `"auto"` or a number `0.8..2.0` in `0.05` steps (presets
100/125/150/175/200%). It applies through root font scale and `rem`/`em`/CSS
variables to typography, spacing, controls, tables, sidebar, and inline SVG
icons (`currentColor`, `1em`), never page-level `transform: scale()`. Auto
computes `clamp(width/2560, 1.0, 1.5)` only when `devicePixelRatio <= 1.0` and
width ≥2560, otherwise 1.0, and recomputes on resize/DPR change while auto.
Charts attach `ResizeObserver` and coalesce size changes with
`requestAnimationFrame` `setSize` on actual CSS-size changes, defer zero-size
or hidden containers, disconnect on teardown, and redraw theme/scale colors
without reloading data.

### Themes and client-local preferences

Theme `auto|dark|light` defaults to `auto` (`prefers-color-scheme`). An
external CSP-compatible `/theme-init.js` in `<head>` applies persisted theme and
`ui.scale` before first paint; there are no inline scripts or styles. UI
preferences live only in browser `localStorage` key `nexigen.observe.ui.v1`
(versioned JSON ≤16 KiB): theme, density, `ui.scale`, sidebar mode, chart
columns, table page size, console minimum level, and console autoscroll.
Invalid fields fall back per-field to defaults; corrupt JSON or unknown versions
fall back to all defaults; blocked storage or quota errors degrade to in-memory
preferences with a dismissible `settings not saved` notice. Writes are debounced
and synchronized across tabs via `storage` events. Reset to defaults clears only
UI preferences; logout clears only the auth token. Auth tokens, secrets, paths,
usernames, and server configuration are never stored in `localStorage`.
URL hash/history owns page, entity, panel, and filter state with precedence
`URL/deep-link > saved preference > auto/default`; the last page/entity is not
auto-restored beyond deep links.

### Live indicators and counters

An always-visible header shows browser↔observer SSE state (`connecting`,
`connected`, `reconnecting` with attempt/delay/cursor, `disconnected`,
`unauthorized`, `offline/snapshot`), a compact source summary for
EM/PHM/SM/Recorder/Metrics/TimeBase/Host L1/optional Bridge/Probe with existing
fresh/stale/absent/unavailable/conflict/degradation semantics and server
mono/UTC last-update age (mono when unresolved), and client-side counters since
page open (not persisted): `log_records`/`log_batches`,
`metric_frames`/`metric_points`, `status/events`/`entity_deltas`,
`observe_logs`, `gaps`, `resyncs`, `reconnects`, last update, totals, and a
5-second rate using `performance.now()` only for metering. Counters survive
reconnects without reset; gap/resync/reconnect stay separate; absent data shows
`—`; DOM updates are throttled (~1–2 Hz) and `aria-live` announces only state
or gap transitions with text+icon+color.

## Time semantics

UTC timestamps are displayed only from server-supplied time-base values and
sample UTC fields. When `time_base.resolved` is false (time base lost,
degraded, stale, or unavailable), the UI labels `UTC unresolved` and shows
monotonic `mono_ns` and ages without deriving wall-clock time from the browser
clock. Raw monotonic values remain visible in tooltips/details. Events, logs,
and series timestamps never use `Date.now()`.

## Offline and snapshot

Offline mode reads only durable suite/session/log artifacts and never creates a
COM node, subscribes to live services, or attaches to shared memory. It uses
the same API envelopes and pages, marks live-only sources offline/unavailable,
and lists durable sessions read-only with gaps/boundaries.

`--snapshot-json` builds one versioned document containing
`schema_version`, `generated_mono_ns`, `time_base`, `mode`, `overview`, `host`,
`suites`, `apps`, and `sessions`, writes it to stdout or `--snapshot-out`, and
exits without opening a listener. Output paths under monitored run/session
directories are refused with a stderr diagnostic and exit non-zero, leaving no
partial file. `--offline --snapshot-json` builds from durable artifacts only.

## Privacy and read-only guarantees

Every observed file is opened read-only; `/proc`, `/sys`, `/proc/irq`, run
directories, sessions, and artifacts are never written. The observer creates no
publisher, requester, client, server, or trigger handle, publishes no metrics,
and sends no control message. Allowed live subscriptions are limited to
published EM/PHM/SM/Recorder status fields and companion events, the read-only
`Metrics` subscriber/event listener, and `TimeBaseReader`; forbidden direct
channels such as `EM/State/<app>`, `SM/State/<group>`, readiness, checkpoint,
health, claim, and recovery channels are never opened. The only server-side
write exception is the validated own log directory plus explicit snapshot
output.

## Probe/L2 and Phase 2 limits

In v1 no `nexigen-probe` or `nexigen-metrics-bridge` binary is required. L1
host/hardware collection works without them; bridge/probe/L2 data is consumed
only as read-only labeled `MetricFrame`/`StateGauge` frames on `Metrics` and
renders unavailable/stale/degraded when absent, with `ProbeUnavailable`
degradation. The observer never links `nexigen_probe_protocol`, connects to
probe sockets, or spawns/elevates any process. L3 (Redfish/IPMI/BMC/DCGM) and
trace collection/query endpoints are Phase 2 non-goals and have no v1 collector
or route. There is no second time-series database: the live ring is bounded and
in-memory, restarts empty, and longer history is read through durable artifacts.
