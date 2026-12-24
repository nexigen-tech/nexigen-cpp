# observe/probe-protocol Specification

## Purpose

Defines the versioned, authenticated, read-only local IPC contract between the privileged `nexigen-probe` and unprivileged clients (primarily `nexigen-metrics-bridge`), including restricted endpoint access, request/response and streaming batches, bounded backpressure, gap/resync/health messages, and probe-absence behavior.

## Requirements

### Requirement: Shared vocabulary type serialization

`ProbeSourceKind`, `ProbeSourceState`, `ProbeLifecycleState`, `ProbeDegradationReason`, `ProbeMessageKind`, `ProbeRequestKind`, `ProbeErrorCode`, and `ProbeGapReason` SHALL provide `to_string`/`from_string`, ADL `to_json`/`from_json`, and `std::formatter` specializations. Serialization SHALL operate without exceptions under `JSON_NOEXCEPTION=1`; unknown names or non-string JSON SHALL leave the destination unchanged.

#### Scenario: Every shared enum round-trips and renders

- **WHEN** every enumerator of `ProbeSourceKind` (`Pmu`, `Resctrl`, `Ebpf`, `Nvme`, `Gpu`), `ProbeSourceState` (`Disabled`, `Available`, `Degraded`, `Unavailable`), `ProbeLifecycleState` (`Disabled`, `Starting`, `Running`, `Degraded`, `Stopping`, `Stopped`, `Failed`), `ProbeDegradationReason` (`None`, `DisabledByConfig`, `CapabilityMissing`, `PermissionDenied`, `HardwareMissing`, `KernelUnsupported`, `ResourceExhausted`, `InternalError`), `ProbeMessageKind` (`Hello`, `HelloAck`, `Request`, `Response`, `Batch`, `Gap`, `Health`, `Bye`), `ProbeRequestKind` (`Status`, `Subscribe`, `Resync`, `Bye`, `ListMetrics`, `ListClients`, `QueryValues`), `ProbeErrorCode` (`Ok`, `InvalidRequest`, `Unauthorized`, `VersionMismatch`, `Unsupported`, `Overloaded`, `Unavailable`, `InvalidPayload`, `InternalError`), and `ProbeGapReason` (`BufferOverflow`, `SourceUnavailable`, `CounterReset`, `Backpressure`, `Resync`) passes through `to_string`, `from_string`, `to_json`/`from_json`, and `std::format`
- **THEN** each canonical name round-trips, JSON emits the canonical string, and formatter output equals `to_string(e)`

#### Scenario: Shared enum JSON rejects hostile input without throwing

- **WHEN** `from_json` receives an array, object, number, null, or unknown string for any shared enum pre-initialized to a fallback
- **THEN** the call returns normally, no exception escapes, and the enum keeps the fallback value

### Requirement: Handshake and request message serialization

`ProbeProtocolVersion`, `ProbeHello`, `ProbeHelloAck`, `ProbeRequest`, and `ProbeResponse` SHALL provide member and free `to_string()`, ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and `std::formatter` specializations rendering the same diagnostic text as `to_string()`. Deserialization SHALL be non-throwing and SHALL leave destinations unchanged for wrong-typed or hostile JSON; handshake authentication material SHALL never appear in diagnostics or JSON.

#### Scenario: Handshake and request structs round-trip and render

- **WHEN** each of `ProbeProtocolVersion`, `ProbeHello`, `ProbeHelloAck`, `ProbeRequest`, and `ProbeResponse` passes through member/free `to_string()`, `std::format`, and JSON `to_json`/`from_json`
- **THEN** every field is recovered, free `to_string` equals the member result, and formatter output equals `to_string()`

#### Scenario: Hostile request JSON is ignored without throwing

- **WHEN** `from_json` for any handshake or request struct receives an array, wrong-typed field, or unknown enum string under `-fno-exceptions`
- **THEN** the call returns normally and the destination keeps its previous value

#### Scenario: Handshake diagnostics omit authentication secret

- **WHEN** handshake diagnostics or JSON output are produced for an authenticated connection
- **THEN** the configured auth token value is absent and redacted from all strings and JSON fields

### Requirement: Health and series message serialization

`ProbeHealthStatus`, `ProbeSourceHealth`, `ProbePlacementStatus`, `ProbeResourceLimitsStatus`, `ProbeSeriesLabels`, `ProbeGapMarker`, `ProbeSeriesEnvelope`, and `ProbeBatch` SHALL provide member/free `to_string()`, ADL `to_json`/`from_json` (`JSON_NOEXCEPTION=1`), and `std::formatter` equal to `to_string()`. Deserialization SHALL be non-throwing and leave destinations unchanged for hostile JSON. `ProbeSeriesLabels` SHALL carry source, entity, cgroup, device, metric, and unit labels.

#### Scenario: Health and series structs round-trip and render

- **WHEN** each of `ProbeHealthStatus`, `ProbeSourceHealth`, `ProbePlacementStatus`, `ProbeResourceLimitsStatus`, `ProbeSeriesLabels`, `ProbeGapMarker`, `ProbeSeriesEnvelope`, and `ProbeBatch` passes through member/free `to_string()`, `std::format`, and JSON `to_json`/`from_json`
- **THEN** all fields including labels, timestamps, values, gaps, placement masks, and resource limits are recovered and formatter output equals `to_string()`

#### Scenario: Hostile health and series JSON is ignored without throwing

- **WHEN** `from_json` for any health or series struct receives an array, wrong-typed field, or out-of-range count under `-fno-exceptions`
- **THEN** the call returns normally and the destination keeps its previous values

### Requirement: Introspection query payload serialization

`ProbeMetricCatalogEntry`, `ProbeMetricCatalog`, `ProbeClientStatus`, `ProbeClientList`, `ProbeMetricValue`, and `ProbeValueSnapshot` SHALL provide member/free `to_string()`, ADL `to_json`/`from_json` (`JSON_NOEXCEPTION=1`), and `std::formatter` equal to `to_string()`. Deserialization SHALL be non-throwing and leave destinations unchanged for hostile JSON or out-of-range counts.

#### Scenario: Introspection payloads round-trip and render

- **WHEN** each of `ProbeMetricCatalogEntry`, `ProbeMetricCatalog`, `ProbeClientStatus`, `ProbeClientList`, `ProbeMetricValue`, and `ProbeValueSnapshot` passes through member/free `to_string()`, `std::format`, and JSON `to_json`/`from_json`
- **THEN** all fields including source state/reason, metric descriptors, client identity/counters, value timestamps/flags/gaps, and page cursors are recovered and formatter equals `to_string()`

#### Scenario: Hostile introspection payloads are ignored

- **WHEN** `from_json` for any introspection payload receives wrong-typed fields, out-of-range entry counts, or hostile arrays under `-fno-exceptions`
- **THEN** the call returns normally and leaves the destination unchanged

### Requirement: Read-only catalog and client queries

`ListMetrics` SHALL return the fixed metric catalog with per-source state/reason, source filters, and no fabricated series. `ListClients` SHALL return up to `max_clients` authenticated sessions with peer pid/uid/gid, flags, source mask, queue depth, timestamps, enqueued/sent/dropped batch and byte counters, gaps/resyncs, and mark the query connection with `self_query`; both reject invalid filters/cursors with `InvalidRequest` and have no host side effect.

#### Scenario: Catalog query reflects source state and filters

- **WHEN** an authenticated client sends `ListMetrics` with or without a source filter
- **THEN** the response is a bounded catalog with metric descriptors, flags, and current per-source state/reason, returning only matching sources and never fabricating series for disabled/unavailable sources

#### Scenario: Client query reports sessions and byte counters

- **WHEN** an authenticated client sends `ListClients` while multiple probe clients are connected
- **THEN** the bounded response lists authenticated sessions with peer identity, flags, subscription source mask, queue depth, timestamps, enqueued/sent/dropped batches and bytes, gaps/resyncs, and marks the querying connection `self_query`

### Requirement: Latest-value snapshot query

`QueryValues` SHALL return bounded pages (<=64 entries) from the dispatcher-owned latest-values cache with `cursor`/`limit`, `next_cursor`, and `total_matched`, using `ProbeMetricValue` labels/timestamps/value/flags/gap reason. It SHALL not trigger sampling or fabricate missing values; empty cache returns an empty valid response; invalid filters/cursors/limits return `InvalidRequest`; overflow is counted in health and never grows the cache.

#### Scenario: Paginated values include validity and gaps

- **WHEN** cached samples or gap markers exist and a client sends paged `QueryValues`
- **THEN** each response returns at most 64 matching entries with labels, timestamps, value/gap flags and reason, `next_cursor` until all pages are consumed, and `total_matched`

#### Scenario: Values query never samples or fabricates

- **WHEN** a source has no cached sample yet, is degraded, or the table reached its hard cap
- **THEN** the response contains only existing cached entries (or an empty valid page), reports no fabricated zero value, and overflow is visible in health counters

### Requirement: Restricted local endpoint and peer credentials

The probe SHALL serve the protocol only on a restricted local Unix domain socket (`AF_UNIX`) whose directory/socket permissions allow only the probe owner and configured client group/UIDs; it SHALL NOT create network listeners. Before accepting protocol data it SHALL verify `SO_PEERCRED`, reject peer UIDs outside the configured allowlist, require a non-world-writable parent directory, and refuse to bind a non-socket path. Allowed clients SHALL connect without extra kernel privileges.

#### Scenario: Only local Unix socket is exposed

- **WHEN** the probe starts with live IPC enabled
- **THEN** its listening descriptor is an `AF_UNIX` socket at the configured path with owner/group-restricted directory and socket modes, no network socket is opened, and `--status`/allowed client can connect locally

#### Scenario: Disallowed peer UID is rejected before data

- **WHEN** a process whose UID is not in the configured allowlist connects to the socket
- **THEN** the server closes the connection before handshake/data exchange and records no privileged data leak

#### Scenario: Insecure endpoint path is refused

- **WHEN** the configured socket directory is world-writable or the target exists as a non-socket file
- **THEN** the probe refuses to start the endpoint, reports `Failed`, and leaves the path untouched

### Requirement: Authenticated local handshake

Connections SHALL start with `ProbeHello` carrying `ProbeProtocolVersion`, client id, and nonce plus a bounded authentication token separate from JSON-diagnostic fields. The server SHALL compare the token in constant time against the operator-provisioned file and reject missing or wrong tokens with `Unauthorized`, closing before any health or series payload is sent.

#### Scenario: Valid peer completes handshake

- **WHEN** an allowlisted peer presents a valid token and supported protocol version
- **THEN** the server returns `ProbeHelloAck` with negotiated version, instance/session identity, supported source mask, and configured bounds before any series or health data

#### Scenario: Wrong token is rejected without leaking secrets

- **WHEN** a peer presents a missing or incorrect authentication token
- **THEN** the server returns `Unauthorized`, closes the connection, logs no token value, and sends no health or series payload

### Requirement: Protocol version negotiation

The protocol SHALL negotiate explicit major/minor versions: same major is accepted with the lower supported/requested minor, incompatible major returns `VersionMismatch` and closes, and `ProbeHelloAck` SHALL report the negotiated version, instance/session identity, supported source mask, and payload/queue bounds.

#### Scenario: Version negotiation is explicit

- **WHEN** a client requests an older supported minor version, or an unsupported major version
- **THEN** older compatible minor negotiates the lower minor and proceeds, while major mismatch returns `VersionMismatch` and closes

### Requirement: Query-only read-only request contract

Protocol requests SHALL be limited to `ProbeRequestKind` values `Status`, `Subscribe`, `Resync`, `Bye`, `ListMetrics`, `ListClients`, `QueryValues`, with client-generated `request_id` and bounded query filters; responses SHALL correlate by `request_id` and `ProbeErrorCode`. The protocol SHALL expose no control, config-write, reload, mount, sysctl, signal, suite/application actuation, or host-mutating command; invalid request kinds/payloads SHALL be rejected with zero host effect.

#### Scenario: Status returns probe health

- **WHEN** a handshaken client sends a `Status` request
- **THEN** the server replies with a correlated `ProbeResponse`/health payload describing lifecycle, per-source state/reasons/counters, placement/resource status, and client aggregate counters

#### Scenario: Subscribe selects only read-only series

- **WHEN** a client sends `Subscribe` with source and entity/cgroup/device filters
- **THEN** the server validates the filters, returns a correlated acknowledgement or `InvalidRequest`, and streams only matching read-only series

#### Scenario: Control or malformed request has no effect

- **WHEN** a client sends an unknown kind, oversized payload, invalid selector, or control-like command
- **THEN** the server rejects it with `Unsupported`, `InvalidRequest`, or `InvalidPayload` as applicable, closes or continues safely, and changes no host/suite/application state

### Requirement: Streaming batches aligned with client series envelope

After subscription the probe SHALL stream bounded `ProbeBatch` messages carrying `ProbeSeriesEnvelope` entries: `schema_version`, source/entity/cgroup/device/metric/unit labels, ordered `t_mono_ns` (`CLOCK_MONOTONIC_RAW`), nullable `t_utc_ns`, numeric `values`, and explicit `gaps`. `batch_seq` SHALL increase monotonically per connection, per-series timestamps SHALL preserve order, and unsupported schema versions SHALL be rejected or trigger resync.

#### Scenario: Series envelope carries complete labels and gaps

- **WHEN** a subscribed client receives a `ProbeBatch` for a supported source
- **THEN** every envelope carries `schema_version`, complete labels, monotonic `t_mono_ns`, nullable `t_utc_ns`, numeric values, and any gap markers needed by the unprivileged bridge converter

#### Scenario: Unresolved UTC remains explicitly nullable

- **WHEN** UTC alignment is unavailable or a clock read fails for a sample
- **THEN** `t_utc_ns` is marked invalid/null while `t_mono_ns` and values are still emitted correctly without fabricating UTC

#### Scenario: Ordering and schema mismatch handling

- **WHEN** multiple batches are delivered on one connection or a batch carries an unsupported `schema_version`
- **THEN** `batch_seq` increases monotonically with per-series timestamp ordering preserved, and an unsupported schema version is rejected or resynchronized without misinterpreting values

### Requirement: Bounded payloads and slow-client backpressure

Every frame SHALL obey configured `max_payload_bytes`, max points per envelope, and max series per batch; the server SHALL reject oversized frames before parsing and split outbound series into bounded batches. Each client SHALL have a bounded outbound queue so a slow client never blocks collection, other clients, or the probe loop. Overflow SHALL drop batches, record gaps, emit gap/resync messages when space allows, and disconnect persistently overloaded clients with `Overloaded`.

#### Scenario: Oversized frame is rejected with bounded memory

- **WHEN** a client sends a frame larger than `max_payload_bytes` or a batch exceeding per-envelope/series bounds
- **THEN** the server rejects or closes it without allocating beyond the configured bound and without affecting other clients

#### Scenario: Slow client does not block collection or peers

- **WHEN** one subscribed client stops reading while batches arrive
- **THEN** its bounded queue fills, further batches are dropped into an observable gap/resync sequence, collection and other clients continue without blocking, and persistent overflow disconnects that client

#### Scenario: Dropped batch produces an explicit gap

- **WHEN** a batch is dropped due to client backpressure or probe buffer overflow
- **THEN** the stream exposes a gap marker with lost time/count range and `resync_required` where continuity cannot be reconstructed

### Requirement: Health, availability, gap, and resync messages

The protocol SHALL deliver health/availability updates on lifecycle/source changes and at least once per sampling interval, gap markers when a source drops samples or counters reset (`ProbeGapReason`), and `resync_required` when a client cannot recover from dropped deltas. A `Resync` request SHALL return a fresh bounded baseline of current health and series state, is read-only, and SHALL resume ordered streaming without changing probe configuration or host state.

#### Scenario: Source availability change is streamed

- **WHEN** a subscribed source changes between `Available`, `Degraded`, and `Unavailable`
- **THEN** clients receive an availability/health update naming the source, state, typed reason, and counters

#### Scenario: Resync yields a bounded baseline without control

- **WHEN** a client sends `Resync` after a gap or `resync_required`
- **THEN** the server returns a bounded fresh baseline/health response correlated to the request and resumes ordered streaming without altering probe collection or host state

#### Scenario: Gap markers explain missing samples

- **WHEN** a source buffer overflows, a source is unavailable, backpressure drops a batch, or a counter resets
- **THEN** the affected stream includes a `ProbeGapMarker` with `ProbeGapReason`, start/end monotonic times, and lost count instead of silently closing the interval

### Requirement: Client behavior when probe is absent or unavailable

`nexigen-metrics-bridge` SHALL treat `nexigen-probe` as optional L2 input: when binary, socket, enablement, permission, token, or compatible version is unavailable, the bridge starts/publishes L1 without blocking, reports probe availability via `StateGauge`/validity-gap metrics, never fabricates L2, and reconnects with bounded backoff. Probe loss/degradation SHALL NOT break bridge L1 or suite observation; observer gets this via `Metrics` without direct probe access.

#### Scenario: Bridge starts with no probe present

- **WHEN** `nexigen-metrics-bridge` starts while no probe binary or socket exists
- **THEN** L1 host metrics and bridge self-metrics publish normally and probe availability is reported as `absent`/`unavailable` with no fabricated L2 series

#### Scenario: Bridge reports every probe availability state

- **WHEN** the probe is disabled, unauthorized, version-mismatched, unavailable, degraded, or absent
- **THEN** the bridge surfaces the matching typed availability state through `probe.lifecycle`/`probe.source.state` and validity/gap metadata without substituting fabricated L2 values

#### Scenario: Probe disappears and returns without bridge restart

- **WHEN** a connected probe stops or loses its socket and later returns
- **THEN** the bridge marks L2 unavailable/gapped during the loss without affecting L1, then reconnects and resumes L2 series after handshake without restarting the bridge

#### Scenario: Handshake or version failure stays isolated

- **WHEN** the bridge's token is rejected or the probe reports a major version mismatch
- **THEN** the bridge reports the corresponding probe availability reason without secrets, keeps L1 functional, and does not attempt privilege escalation

#### Scenario: Partial degradation is shown per source

- **WHEN** the probe runs with some L2 sources unavailable
- **THEN** the bridge publishes available L2 series and separately marks missing source availability/reasons without substituting zero values
