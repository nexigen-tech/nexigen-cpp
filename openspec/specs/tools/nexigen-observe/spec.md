# tools/nexigen-observe Specification

## Purpose

Defines the read-only `nexigen-observe` application contract: tool-local packaging, run modes and configuration vocabulary, loopback/token/TLS security, strict read-only and channel boundaries, headless snapshot and offline behavior, and bridge-metric availability without direct probe access.

## Requirements

### Requirement: Observe application and tool-local packaging

`tools/nexigen-observe/` SHALL build the read-only `nexigen-observe` executable from tool-local static libraries under the tool directory (not installed library headers), linking only public lower-rank modules. It SHALL embed an English static Web UI and a vendored chart library with no CDN, Node runtime, or build-time network access, SHALL have no dependency on the retired `nexigen-hub`/`nexigen_hub` target, headers or runtime, and SHALL serve one host with one backend per host in v1.

#### Scenario: Tool-local targets build without library headers

- **WHEN** a Linux COM-enabled build configures with observe enabled
- **THEN** the `nexigen-observe` target and its tool-local libraries build from `tools/nexigen-observe/`, and no observe header is installed under `include/nexigen/`

#### Scenario: Static UI assets are embedded

- **WHEN** the UI is requested from a running observer with outbound network access blocked
- **THEN** the page and vendored chart assets load from the binary origin without any external asset request

#### Scenario: Observer is independent of nexigen-hub

- **WHEN** the observer is built and run
- **THEN** no `nexigen_hub` target or hub header exists in the tree and the observer neither links nor starts a hub executable nor depends on hub files, services, or metadata

#### Scenario: One backend per host

- **WHEN** a second observer attempts to bind the same listen address on the host
- **THEN** startup fails with a bind diagnostic and no multi-host or federation endpoint exists
### Requirement: Run modes and configuration vocabulary

`nexigen-observe` SHALL support `Live`, `Offline`, and `Snapshot` modes selected by CLI or strict JSON `--config <path>` (`CLI > config > defaults`). `ObserveConfig` SHALL cover listen, optional token/TLS, run/session paths, sampling/window/series bounds, and nested `logging`/`threads`/`resources` sections with full `to_string`/formatter/non-throwing JSON conversions. Unknown keys, wrong types, invalid thread specs, or out-of-range values SHALL fail startup before creating logs or a listener.

#### Scenario: Run mode conversion round-trips

- **WHEN** every `ObserveRunMode` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical name round-trips and hostile JSON leaves the target unchanged

#### Scenario: Configuration conversion and diagnostics

- **WHEN** a populated `ObserveConfig` with logging, threads, and resources sections is serialized, parsed, rendered by `to_string() const` and free `to_string`, and formatted with `std::format("{}", value)`
- **THEN** every field round-trips, all diagnostic and formatter outputs match, and the authentication token is redacted from rendered text

#### Scenario: CLI overrides config and defaults

- **WHEN** a config file sets logging/threads/resources values and CLI flags override logging or listen values
- **THEN** effective configuration uses CLI values over config values over defaults

#### Scenario: Invalid configuration fails startup

- **WHEN** configuration names an unknown mode, unknown key, invalid limits, malformed worker thread spec, or malformed listen address
- **THEN** startup exits non-zero with a diagnostic, creates no log directory, and opens no listener

#### Scenario: Defaults are bounded and local

- **WHEN** no configuration overrides are supplied
- **THEN** the observer selects live mode on loopback with a 1 s sample interval, a 60 min live window, a bounded series budget, logging `./logs/observe`/`observe.jsonl`/level `info`, 64 MiB size rotation, 8 files/512 MiB retention, and `SCHED_OTHER` inherited thread attributes

### Requirement: Own log directory and file logging

`nexigen-observe` SHALL log JSON-lines through `logging::FileLogger`: `RotationSchedule::None`, segments `observe.jsonl`/`observe.N.jsonl` (default 64 MiB), retention `max_files=8`/`max_total_bytes=512 MiB`, time-base independent. `logging.directory` (default `./logs/observe`) SHALL be normalized and rejected under monitored run/session/artifact paths, `/`, `/proc`, `/sys`, `/proc/irq`, `/sys/fs/cgroup`, or a symlink; it is the sole write exception and retention deletes its own closed files.

#### Scenario: Default file log rotates and retains oldest-first

- **WHEN** the observer runs with default logging settings and produces more than 64 MiB of records
- **THEN** size segments rotate as `observe.N.jsonl`, closed files are pruned to the 8-file/512 MiB caps oldest-first, and the active segment is never deleted

#### Scenario: Custom directory is created and used

- **WHEN** `logging.directory` is configured to a safe path outside monitored paths
- **THEN** the observer creates that directory, writes its JSON-lines log there, and writes no observed run/session/`/proc`/`/sys` path

#### Scenario: Unsafe log directory fails startup

- **WHEN** `logging.directory` lies inside a monitored run/session/artifact directory, names a pseudo-filesystem, or is a symlink
- **THEN** startup fails non-zero with a diagnostic and no log file or directory is created

#### Scenario: Own log rotation is independent of time base

- **WHEN** the observer starts without a bound time base and UTC is unresolved
- **THEN** file records still use size-based rotation and retention and preserve monotonic timestamps/unresolved UTC indication

#### Scenario: Startup errors use stderr and stdout stays clean

- **WHEN** configuration/log initialization fails before the logger is running or `--snapshot-json` is used
- **THEN** startup diagnostics go to stderr, runtime logs never use stdout, and stdout carries only the snapshot JSON document

### Requirement: In-app bounded log console ring

`nexigen-observe` SHALL mirror runtime log records into a fixed preallocated 2 MiB per-role sharded `ObserveConsoleRing` (8 shards × 256 slots × 1024 B plus 64-byte aligned heads) with wait-free producer writes, seqlock slot reads, overwrite-oldest behavior, bounded UTF-8 message truncation, and no heap allocation after startup. No `ConsoleLogger` or separate console thread is used; the ring records `seq`, `mono_ns`, nullable `utc_ns`, level, source line, and message for the console API/UI.

#### Scenario: Runtime records reach both file and ring

- **WHEN** main, collector, or HTTP roles emit runtime logs
- **THEN** each record is written through `FileLogger` to the JSONL file and appears in its role shard ring with seq/level/timestamp/source/message fields

#### Scenario: Ring overflow is bounded and explicit

- **WHEN** producers emit more records than a shard's 256-slot window before clients read
- **THEN** oldest slots are overwritten, memory remains fixed at the 2 MiB layout, and readers receive an explicit gap/dropped indication for cursors older than the retained window

#### Scenario: Message truncation preserves valid UTF-8

- **WHEN** a record message exceeds the 960-byte slot payload
- **THEN** the stored message is truncated at a UTF-8 code-point boundary and the record remains readable

#### Scenario: Logging paths allocate nothing after startup

- **WHEN** records are enqueued in steady state while the ring and file writer operate
- **THEN** enqueueing performs no heap allocation and does not block on writer or reader progress

### Requirement: Thread placement and resource limits

`nexigen-observe` SHALL accept `ObserveThreadsConfig` (`main`/`collector`/`http`/`file_logger` `ThreadSpec`) and `ObserveResourceLimitsConfig` (`memory_limit_bytes`, `max_open_files`, `allow_rt_priority`, read-only `cgroup` audit). `Required` thread failures abort startup before workers; `BestEffort` logs a warning and continues inherited. `RLIMIT_AS`/`RLIMIT_NOFILE` lower only after plan/hard-limit checks; cgroup v2 audit-only; `FIFO`/`RR` require `allow_rt_priority` and unbounded `cpu.max`.

#### Scenario: Per-role thread specs are applied

- **WHEN** valid `threads.main`, `collector`, `http`, and `file_logger` specs are configured
- **THEN** each role applies its name/CPU/policy/priority/mode before its loop/body, with `Required` failures aborting before listener/partial workers and `BestEffort` failures logged

#### Scenario: Omitted thread roles keep inherited placement

- **WHEN** `threads` is omitted or individual roles are empty
- **THEN** those roles inherit process scheduling/affinity and perform no placement syscall

#### Scenario: RT requires explicit opt-in and unbounded cpu.max

- **WHEN** any role requests `FIFO` or `RR` while `allow_rt_priority` is false or inherited cgroup `cpu.max` has a finite quota
- **THEN** validation/startup fails non-zero before workers or listener start

#### Scenario: Resource limits lower only within plan and hard limit

- **WHEN** `memory_limit_bytes` or `max_open_files` is below the computed startup plan, above the inherited hard limit, or `setrlimit` fails
- **THEN** startup fails non-zero; valid values lower the corresponding rlimit before listener/workers and an unset/zero value leaves the inherited limit

#### Scenario: Inherited cgroup audit is read-only

- **WHEN** `resources.cgroup` specifies `expected_path` or `cpu.max`/`memory.max`/`pids.max` bounds that match inherited cgroup v2
- **THEN** audit succeeds and observe writes no cgroup file; mismatch or exceeded bound fails startup

### Requirement: Loopback listener and opt-in token/TLS security

`nexigen-observe` SHALL listen on loopback by default. Binding a non-loopback address SHALL require a configured authentication token and SHALL fail startup otherwise. Token authentication and TLS with a certificate/key pair SHALL be opt-in; when configured they SHALL apply to every HTTP and SSE endpoint, reject missing or invalid tokens with `401`, compare tokens without leaking timing, and never log, echo, or persist the token.

#### Scenario: Default listener is loopback

- **WHEN** the observer starts without an address override
- **THEN** it accepts connections on loopback only

#### Scenario: Non-loopback binding requires a token

- **WHEN** a non-loopback listen address is configured without an authentication token
- **THEN** startup fails non-zero and no socket is bound

#### Scenario: Missing or invalid token is rejected

- **WHEN** a token is configured and a JSON or SSE request omits or misstates `Authorization: Bearer <token>`
- **THEN** the response is `401` with `WWW-Authenticate: Bearer` and no data or token value is echoed

#### Scenario: Token is redacted

- **WHEN** startup, request, or error diagnostics are emitted while a token is configured
- **THEN** the token value never appears in logs, responses, or SSE events

#### Scenario: TLS is opt-in and strict

- **WHEN** both TLS certificate and key files are configured and valid
- **THEN** the server serves only HTTPS on the listener; when either file is missing, paired incorrectly, or TLS support is unavailable, startup fails non-zero

### Requirement: Strict read-only contract and no control writes

`nexigen-observe` SHALL be strictly read-only outside its configured `logging.directory`: every HTTP endpoint SHALL accept only `GET`; it SHALL expose no start/stop/restart/trigger/recovery/watchdog/configuration-write operation; and it SHALL never publish requests, call `TriggerIn`, or write to run/artifact directories, sessions, `/proc`, `/sys`, or `/proc/irq`. Only its own log files/retention and explicit snapshot output may be written.

#### Scenario: Non-GET methods are rejected

- **WHEN** a client sends `POST`, `PUT`, `PATCH`, or `DELETE` to any route
- **THEN** the server returns `405` with `Allow: GET` and performs no state change

#### Scenario: No control endpoint exists

- **WHEN** a client requests any start, stop, restart, trigger, recovery, or watchdog path
- **THEN** the response is `404` or `405` and no observed process or daemon is affected

#### Scenario: Observed files remain untouched

- **WHEN** the API and UI are exercised across live and offline sessions
- **THEN** run directories, session files, `/proc`, `/sys`, and `/proc/irq` entries keep their prior contents, mtimes, and checksums

#### Scenario: Only the configured log directory is written

- **WHEN** the observer runs with a valid `logging.directory` outside monitored paths
- **THEN** the only created/written/rotated/deleted paths are the observer's own log files under that directory and any explicit snapshot output path

#### Scenario: No publish or control handles are created

- **WHEN** the observer runs in live mode
- **THEN** it creates no publisher, requester, client, server, or trigger handle and sends no control message

### Requirement: Published read-channel boundary

Live collection SHALL subscribe only to published status fields/events (`EM/Status`, `PHM/Status`, `SM/Status`, `RecorderStatus`), read-only `Nexigen/<run_id>/Metrics` (+ `MetricsEvent`) for `MetricFrame` bridge/system metrics, and `TimeBaseReader`; it SHALL read durable artifacts and OS files, create no publisher/notifier, and never subscribe to `EM/State/<app>`, `SM/State/<group>`, readiness/checkpoint/health/claim/recovery channels, or internal daemon structures.

#### Scenario: Allowed subscriptions are the only live channels

- **WHEN** a live observer attaches to a run
- **THEN** its created live subscriptions are limited to the published EM, PHM, SM, and recorder status fields and their companion events, the read-only `Metrics` subscriber and `MetricsEvent` listener, and the shared-memory time-base reader

#### Scenario: Bridge metric frames reach the live model

- **WHEN** a bridge publishes a `MetricFrame` with bounded labels on `Nexigen/<run_id>/Metrics`
- **THEN** the observer receives it read-only and exposes its value, labels, and source freshness in live series

#### Scenario: Forbidden direct channels are not opened

- **WHEN** applications or daemons publish readiness, application state, checkpoint, health, claim, recovery, or per-group state channels
- **THEN** the observer creates no subscriber or listener for those channels and relies on the published status snapshots and logs

#### Scenario: Time base is read without writing

- **WHEN** the observer reads `TimeBaseBlock` through `TimeBaseReader`
- **THEN** it opens the segment read-only and does not modify its contents or generation

#### Scenario: Missing published status stays unavailable

- **WHEN** a published status or metrics channel is absent
- **THEN** the corresponding source renders unavailable or unknown and the observer does not fall back to direct internal or per-app channels

### Requirement: Headless snapshot JSON and offline mode

`nexigen-observe` SHALL provide headless `--snapshot-json` that collects one snapshot from live or offline sources, writes one versioned JSON document to stdout or an explicit output file outside monitored run directories, and exits without opening a listener. `Offline` mode SHALL read only durable suite/session/log artifacts and SHALL NOT create a COM node, subscribe to live services, or attach to shared memory.

#### Scenario: Snapshot JSON writes a document and exits

- **WHEN** `--snapshot-json` is invoked against live or offline subjects
- **THEN** the process writes one versioned JSON snapshot document, exits 0, and opens no HTTP listener or SSE stream

#### Scenario: Snapshot failure is diagnosed

- **WHEN** a snapshot source is unreadable or an output path lies inside a monitored run directory
- **THEN** the process exits non-zero with a diagnostic on stderr and writes no invalid or partial document

#### Scenario: Offline mode creates no COM node or attachment

- **WHEN** the observer starts in offline mode
- **THEN** it opens no iceoryx2 node, subscribes to no live service, and attaches to no shared-memory segment

#### Scenario: Offline snapshot reads durable artifacts

- **WHEN** `--snapshot-json` runs in offline mode against a session directory
- **THEN** the document is built from the session and durable logs without live daemons

### Requirement: Bridge metric availability and v1 boundaries

In v1 `nexigen-observe` SHALL require no `nexigen-probe` or `nexigen-metrics-bridge` binary and SHALL continue serving its L1 host detail and platform data when bridge metrics are absent or stale. It SHALL consume L2/probe health only through read-only `Metrics`/`MetricsEvent`, SHALL NOT link `nexigen_probe_protocol`, connect to probe sockets, or spawn/elevate any process, SHALL defer traces to Phase 2 with no trace collection/query endpoint, and SHALL NOT operate a second time-series database.

#### Scenario: Absent bridge degrades to L1

- **WHEN** the observer starts or runs without bridge metrics
- **THEN** its L1 host detail, platform, suite, and application status views work and bridge/probe metric series render unavailable or stale without failing startup

#### Scenario: Bridge metric loss keeps L1 available

- **WHEN** a bridge producer stops publishing metric frames beyond its freshness TTL
- **THEN** affected series show explicit stale/gap state while the observer's local L1 collector and other sources continue

#### Scenario: Observer does not spawn or elevate a probe or bridge

- **WHEN** the observer looks for optional L2/probe data
- **THEN** it neither spawns nor elevates probe/bridge processes, creates no probe socket connection, and holds no probe-protocol linkage

#### Scenario: Traces are deferred

- **WHEN** a client requests any trace collection or trace query route in v1
- **THEN** no trace data is collected and the route is absent

#### Scenario: No second time-series database exists

- **WHEN** the observer samples live data and is restarted
- **THEN** no persistent metrics database is created, the live ring restarts empty, and durable history is available only through read-through sources
