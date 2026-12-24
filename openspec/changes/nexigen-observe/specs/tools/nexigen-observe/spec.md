# Spec Delta

## Purpose

Defines the read-only `nexigen-observe` application contract: tool-local packaging, run modes and configuration vocabulary, loopback/token/TLS security, strict read-only and channel boundaries, headless snapshot and offline behavior, and bridge-metric availability without direct probe access.

## ADDED Requirements

### Requirement: Observe application and tool-local packaging

`tools/nexigen-observe/` SHALL build the read-only `nexigen-observe` executable from tool-local static libraries under the tool directory (not installed library headers), linking only public lower-rank modules. It SHALL embed an English static Web UI and a vendored chart library with no CDN, Node runtime, or build-time network access, SHALL be independent of `nexigen-hub`, and SHALL serve one host with one backend per host in v1.

#### Scenario: Tool-local targets build without library headers

- **WHEN** a Linux COM-enabled build configures with observe enabled
- **THEN** the `nexigen-observe` target and its tool-local libraries build from `tools/nexigen-observe/`, and no observe header is installed under `include/nexigen/`

#### Scenario: Static UI assets are embedded

- **WHEN** the UI is requested from a running observer with outbound network access blocked
- **THEN** the page and vendored chart assets load from the binary origin without any external asset request

#### Scenario: Observer is independent of nexigen-hub

- **WHEN** the observer is built and run
- **THEN** it neither links nor starts `nexigen-hub` and does not depend on hub files, services, or metadata

#### Scenario: One backend per host

- **WHEN** a second observer attempts to bind the same listen address on the host
- **THEN** startup fails with a bind diagnostic and no multi-host or federation endpoint exists

### Requirement: Run modes and configuration vocabulary

`nexigen-observe` SHALL support `Live`, `Offline`, and `Snapshot` modes selected by CLI/config, with `ObserveRunMode` and `ObserveConfig` providing `to_string`, free `to_string`, `std::formatter`, and non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Configuration SHALL cover listen address (default loopback), optional token/TLS files, run/session paths, 1 s sample interval, 60 min live window, and bounded series budget.

#### Scenario: Run mode conversion round-trips

- **WHEN** every `ObserveRunMode` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical name round-trips and hostile JSON leaves the target unchanged

#### Scenario: Configuration conversion and diagnostics

- **WHEN** a populated `ObserveConfig` is serialized, parsed, rendered by `to_string() const` and free `to_string`, and formatted with `std::format("{}", value)`
- **THEN** every field round-trips, all diagnostic and formatter outputs match, and the authentication token is redacted from rendered text

#### Scenario: Invalid configuration fails startup

- **WHEN** configuration names an unknown mode, invalid limits, or a malformed listen address
- **THEN** startup exits non-zero with a diagnostic and opens no listener

#### Scenario: Defaults are bounded and local

- **WHEN** no configuration overrides are supplied
- **THEN** the observer selects live mode on loopback with a 1 s sample interval, a 60 min live window, and a bounded series budget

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

`nexigen-observe` SHALL be strictly read-only: every HTTP endpoint SHALL accept only `GET`; it SHALL expose no start, stop, restart, trigger, acknowledge, recovery, watchdog, or configuration-write operation; and it SHALL never publish requests, call `TriggerIn`, or write to run/artifact directories, session files, `/proc`, `/sys`, or `/proc/irq`.

#### Scenario: Non-GET methods are rejected

- **WHEN** a client sends `POST`, `PUT`, `PATCH`, or `DELETE` to any route
- **THEN** the server returns `405` with `Allow: GET` and performs no state change

#### Scenario: No control endpoint exists

- **WHEN** a client requests any start, stop, restart, trigger, recovery, or watchdog path
- **THEN** the response is `404` or `405` and no observed process or daemon is affected

#### Scenario: Observed files remain untouched

- **WHEN** the API and UI are exercised across live and offline sessions
- **THEN** run directories, session files, `/proc`, `/sys`, and `/proc/irq` entries keep their prior contents, mtimes, and checksums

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
