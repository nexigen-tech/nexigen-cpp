# Spec Delta

## Purpose

Defines the observer's read-only HTTP contract: versioned JSON envelopes and time-series arrays, the GET-only endpoint catalog, SSE event types with per-client backpressure and resync, bounded request handling, authentication and TLS behavior, and the health endpoint. No Prometheus/OpenMetrics endpoint exists.

## ADDED Requirements

### Requirement: Versioned JSON envelope and time-base metadata

The HTTP API SHALL serve read-only versioned routes under `/api/v1/...`; every successful JSON response SHALL be wrapped in `ObserveEnvelope` containing `schema_version`, `generated_mono_ns`, and `time_base` (`TimeBaseInfo` with resolved flag, UTC offset when resolved, status, and sync mode). `ObserveEnvelope` and `TimeBaseInfo` SHALL provide `to_string`, free `to_string`, `std::formatter`, and non-throwing JSON under `JSON_NOEXCEPTION=1`.

#### Scenario: Successful JSON responses carry the envelope

- **WHEN** a client requests any `/api/v1/...` JSON resource
- **THEN** the response contains `schema_version`, `generated_mono_ns`, and the `time_base` object alongside the resource payload

#### Scenario: Unresolved UTC is represented honestly

- **WHEN** the time base is lost or stale and UTC is unresolved
- **THEN** `time_base` reports the unresolved state and its UTC offset is null or absent rather than fabricated

#### Scenario: Envelope and time-base conversions round-trip

- **WHEN** `ObserveEnvelope` and `TimeBaseInfo` pass through `to_string() const`, free `to_string`, `std::format`, JSON round-trip, and hostile JSON
- **THEN** fields round-trip, diagnostic and formatter outputs match, and hostile input leaves targets unchanged without throwing

### Requirement: Time-series and gap representation

Every time-series response SHALL contain parallel `t_mono_ns`, `t_utc_ns`, `values`, and `gaps` arrays, with null `t_utc_ns` while UTC is unresolved and `SeriesGap` entries carrying mapped `GapReason` bounds. `DescriptiveStatistics` series SHALL add aligned optional `min_values`/`max_values`/`stddev_values`/`count_values` arrays with `values` = `last_value`; scalar series omit them. `TimeSeries`, `SeriesGap`, and `GapReason` SHALL provide the conversion/format set and non-throwing JSON.

#### Scenario: Series arrays stay aligned

- **WHEN** a metrics or resource series is returned
- **THEN** `t_mono_ns`, `t_utc_ns`, and `values` have equal length with each sample at the same index

#### Scenario: Statistics arrays stay aligned

- **WHEN** a DescriptiveStatistics series is returned
- **THEN** `min_values`, `max_values`, `stddev_values`, and `count_values` are present and have the same length as `values`/`t_mono_ns`, with `values` carrying `last_value`

#### Scenario: UTC-unresolved series uses null timestamps

- **WHEN** samples are collected while the time base cannot resolve UTC
- **THEN** each corresponding `t_utc_ns` entry is null while `t_mono_ns` and `values` remain populated

#### Scenario: Gaps carry reason and bounds

- **WHEN** live ring overflow, recorder loss, session CRC failure, metric validity gap, or client resync creates a discontinuity
- **THEN** `gaps` contains a `SeriesGap` with a mapped `GapReason` code and monotonic start/end bounds

#### Scenario: Series and gap conversions round-trip

- **WHEN** `TimeSeries`, `SeriesGap`, and `GapReason` pass through `to_string() const`, free `to_string`, `from_string` where applicable, `std::format`, JSON round-trip, and hostile JSON
- **THEN** values and stats arrays round-trip, diagnostic and formatter outputs match, and hostile input leaves targets unchanged without throwing

### Requirement: Read-only endpoint catalog

The API SHALL expose read-only GET endpoints for overview, host and hardware sections, suites, applications and instances (resources, metrics, logs, events, scheduling, attempts, manifest), scheduling and affinity, logs/timeline, sessions/offline, and `/healthz`. Non-GET methods SHALL return `405` with `Allow: GET`; unknown or control paths SHALL return `404`; no endpoint SHALL mutate state.

#### Scenario: Core read endpoints are available

- **WHEN** a client requests `/api/v1/overview`, host sections, suites, app/instance tabs, scheduling, logs, or sessions routes
- **THEN** each returns its read-only JSON resource inside the envelope

#### Scenario: Health route exists

- **WHEN** a client requests `GET /healthz`
- **THEN** `/healthz` returns JSON health inside the envelope

#### Scenario: Metrics scrape path is absent

- **WHEN** a client requests `GET /metrics`
- **THEN** the response is `404` with an `ApiError` body and no Prometheus/OpenMetrics text

#### Scenario: Non-GET methods are rejected

- **WHEN** a client sends any method other than `GET`
- **THEN** the response is `405` with `Allow: GET` and no state changes

#### Scenario: Unknown or control paths are not found

- **WHEN** a client requests an unknown path or any start, stop, restart, trigger, or write path
- **THEN** the response is `404` with an error body and no process or file is affected

### Requirement: SSE stream and event types

`GET /api/v1/stream` SHALL return `text/event-stream` and emit named SSE events `entity_delta`, `metric_batch`, `log_batch`, `event`, `app_phase`, `gap`, and `resync_required` with JSON data, monotonic event cursors, and periodic comments when idle. `SseEventType` SHALL provide `to_string`/`from_string`, `std::formatter`, and non-throwing JSON under `JSON_NOEXCEPTION=1`.

#### Scenario: SSE headers are correct

- **WHEN** a client opens `/api/v1/stream`
- **THEN** the response is `200` with `Content-Type: text/event-stream`, chunked streaming, and no static `Content-Length`

#### Scenario: Every event type is emitted with JSON data

- **WHEN** entities change, metric batches arrive, log batches arrive, events or phases occur, or source gaps/resync are detected
- **THEN** the stream emits the matching named event with JSON data and a monotonic cursor in the SSE `id` field

#### Scenario: Idle connection receives a heartbeat comment

- **WHEN** no SSE event is available for the heartbeat interval
- **THEN** the server sends an SSE comment that keeps the connection alive without adding a data event

#### Scenario: SSE event type conversion round-trips

- **WHEN** every `SseEventType` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical value round-trips and hostile JSON leaves the enum unchanged

### Requirement: Per-client SSE queues, gap, and resync

Each SSE client SHALL have its own bounded queue and cursor; a slow or stalled client SHALL NOT block the collector, other clients, or HTTP requests. When a client falls behind or a source gap occurs the server SHALL send `gap` and/or `resync_required` with the last delivered cursor, and the client SHALL resync from a snapshot or bounded replay without unbounded buffering. `Last-Event-ID` SHALL resume from a valid cursor.

#### Scenario: Slow client does not block others

- **WHEN** one SSE client stops draining its socket while other clients and requests continue
- **THEN** only that client's bounded queue overflows, it receives `gap`/`resync_required` or is closed, and other clients keep receiving events

#### Scenario: Source gap is signaled to each client

- **WHEN** a source gap is detected while streaming
- **THEN** each client receives a `gap` event with the gap bounds and its own cursor boundary

#### Scenario: Resync uses a fresh cursor

- **WHEN** a client receives `resync_required` and reconnects using the returned cursor or `Last-Event-ID`
- **THEN** it receives a consistent snapshot or bounded replay without silently missing or duplicating records

#### Scenario: Invalid resume header is ignored safely

- **WHEN** `Last-Event-ID` is malformed or outside the retained window
- **THEN** the server ignores the invalid value and starts a bounded fresh snapshot/resync instead of failing unboundedly

### Requirement: Request bounds, pagination, and backpressure

The HTTP server SHALL enforce bounded request line, header, URL, and concurrency limits, reject oversized or malformed requests with `400` or connection close, support HTTP/1.0 and HTTP/1.1 keep-alive, and bound pagination parameters (`limit`, `since`, `until`, cursor) to documented maxima. Exceeding the client limit SHALL return `503` without unbounded buffering or affecting live collection.

#### Scenario: Oversized request is rejected

- **WHEN** a request line, header block, or URL exceeds its configured bound
- **THEN** the server returns `400` or closes the connection without unbounded buffering

#### Scenario: Invalid or capped pagination parameters

- **WHEN** a client sends a malformed or out-of-range `limit`, `since`, or `until` value
- **THEN** malformed values return `400` and values above the maximum are capped to the bound

#### Scenario: Keep-alive handles sequential GETs

- **WHEN** a client sends two sequential GET requests on one HTTP/1.1 connection
- **THEN** both receive valid responses

#### Scenario: Client limit is enforced

- **WHEN** the maximum concurrent HTTP clients or SSE clients is reached
- **THEN** additional clients receive `503` or a bounded refusal while live collection and existing clients continue

### Requirement: Read-only error semantics and error type

API errors SHALL use JSON `ApiError` with `status`, `code`, and bounded `message` without stack traces or internal paths, and error responses SHALL leave all files and observed processes untouched. `ApiError` SHALL provide `to_string`, free `to_string`, `std::formatter`, and non-throwing JSON under `JSON_NOEXCEPTION=1`.

#### Scenario: Not-found and method errors use the error shape

- **WHEN** a request targets an unknown path or a non-GET method
- **THEN** the JSON error body carries `status`, `code`, and a bounded `message` without stack traces or internal paths

#### Scenario: Malformed query returns a bounded error

- **WHEN** a query parameter is malformed
- **THEN** the response is `400` with an `ApiError` body and no state changes

#### Scenario: ApiError conversions round-trip and render

- **WHEN** `ApiError` passes through `to_string() const`, free `to_string`, `std::format`, JSON round-trip, and hostile JSON
- **THEN** fields round-trip, diagnostic and formatter outputs match, and hostile input leaves targets unchanged without throwing

### Requirement: Authentication token and TLS behavior

When a token is configured, every JSON, SSE, and `/healthz` request SHALL require `Authorization: Bearer <token>`; missing or wrong tokens SHALL return `401` with `WWW-Authenticate: Bearer` and no data. When TLS is configured the server SHALL accept only HTTPS with the configured certificate/key pair and reject invalid files at startup. Tokens and keys SHALL never appear in responses, logs, or SSE events.

#### Scenario: Missing or wrong token is rejected

- **WHEN** a token is configured and a request omits or misstates the bearer token
- **THEN** the response is `401` with `WWW-Authenticate: Bearer` and no resource, SSE stream, or token value is returned

#### Scenario: Valid token works on JSON and SSE

- **WHEN** a request carries the valid bearer token
- **THEN** JSON routes and the SSE stream are served normally

#### Scenario: TLS prevents plaintext serving

- **WHEN** TLS is configured with a valid certificate/key pair
- **THEN** only HTTPS connections are accepted and plaintext requests are not served

#### Scenario: Invalid TLS files fail startup

- **WHEN** TLS is requested with missing, mismatched, or malformed files
- **THEN** startup fails non-zero and binds no listener

### Requirement: Health endpoint semantics

`GET /healthz` SHALL return JSON liveness/readiness with `status` and per-source checks, and SHALL return `503` only before the observer model is ready; it SHALL return `200` with degraded status when optional sources or a probe are unavailable. The observer SHALL NOT expose a Prometheus/OpenMetrics endpoint; `GET /metrics` SHALL return the ordinary `404` error response.

#### Scenario: Ready observer reports healthy or degraded

- **WHEN** the observer model is initialized
- **THEN** `/healthz` returns `200` with `status` healthy or degraded and names any unavailable optional sources

#### Scenario: Unready observer reports 503

- **WHEN** `/healthz` is called before initialization completes
- **THEN** it returns `503` with a bounded JSON status body

#### Scenario: Metrics endpoint is absent

- **WHEN** `GET /metrics` is requested
- **THEN** the response is a JSON `ApiError` with status `404` and no Prometheus/OpenMetrics text
