# Spec Delta

## REMOVED Requirements

### Requirement: Daemon renders Prometheus text exposition

**Reason**: Prometheus/OpenMetrics exposition is retired; all platform visualization is owned by the native `nexigen-observe` application and no external scrape endpoint is maintained.

**Migration**: Read the quota-bounded JSON-lines history (`metrics_history.jsonl`) or use `nexigen-observe` for metrics visualization; remove Prometheus scrape configuration from deployments.

### Requirement: Prometheus labels and metadata

**Reason**: Prometheus label emission and `# TYPE`/`# UNIT` metadata are part of the retired exposition renderer.

**Migration**: Use the history records or `nexigen-observe` API/UI; future bounded metric labels belong to the framed metrics/history contract, not to Prometheus text.

### Requirement: Daemon serves GET /metrics over HTTP

**Reason**: The metrics daemon has no HTTP/network surface after Prometheus retirement.

**Migration**: Stop scraping `GET /metrics`; use `nexigen-observe` or `metrics_history.jsonl`.

### Requirement: MetricsDaemon HTTP thread is configurable

**Reason**: There is no HTTP serving thread or exposition buffer after the HTTP front is removed.

**Migration**: Remove `http_thread` from daemon configuration; `bg_cpu_affinity` configures the remaining background worker.

### Requirement: Daemon aggregates the latest record per metric

**Reason**: The latest-wins aggregation table existed solely to render the current value for Prometheus scrapes; with the renderer and HTTP endpoint removed it has no consumer, while history records the received window directly.

**Migration**: Read received frames from `metrics_history.jsonl` or use `nexigen-observe`; do not depend on an in-daemon latest-value cache.

### Requirement: Aggregation capacity is explicit

**Reason**: The aggregation table capacity contract is retired together with `MetricAggregator`; `max_metrics` remains the bounded frame-window/subscriber capacity.

**Migration**: Configure `max_metrics` as the bounded window/subscriber capacity; the daemon no longer maintains or reports an aggregation table overflow count.

## MODIFIED Requirements

### Requirement: Daemon writes a quota-bounded JSON-lines history

The daemon SHALL append each received window as one JSON line to a file in the configured storage directory, and SHALL bound total storage so that exceeding the quota rotates or discards the oldest data. On shutdown the daemon SHALL flush and `fsync` pending history. The daemon SHALL NOT open an HTTP/TCP listener or expose Prometheus/OpenMetrics endpoints.

#### Scenario: Window is appended as JSON

- **WHEN** a window of frames is received
- **THEN** a parseable JSON line appears in the storage directory, and its timestamp and records match the received window

#### Scenario: Shutdown flushes history

- **WHEN** the daemon receives `SIGTERM` or a stop request
- **THEN** all buffered history is flushed and `fsync`ed before the daemon exits

#### Scenario: Daemon has no HTTP or Prometheus surface

- **WHEN** the daemon starts with a valid config
- **THEN** it opens no HTTP or network listener and exposes no Prometheus/OpenMetrics endpoint

### Requirement: MetricsDaemon configuration

`MetricDaemonConfig` SHALL carry the subscription service name, the storage directory and quota, the batch flush interval, the bounded frame-window/subscriber capacity (`max_metrics`), and the background worker thread affinity. Invalid values SHALL be rejected at startup.

#### Scenario: Valid config starts the daemon

- **WHEN** a valid config file is parsed
- **THEN** the daemon opens the subscription, creates the storage directory if needed, opens the history file, and starts processing

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty or the storage directory is not an absolute path
- **THEN** the daemon exits with a visible error before creating any thread, subscriber, or event listener

### Requirement: MetricsDaemon diagnostics

`MetricDaemonConfig` SHALL provide a cold-path `to_string()` member plus a free helper and a `std::formatter` specialization, and SHALL round-trip through `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. The daemon SHALL report its subscription service and active output directory at startup. Serialized configuration SHALL NOT contain HTTP bind, port, endpoint, HTTP enable, or HTTP thread fields.

#### Scenario: Config renders its state

- **WHEN** `to_string()`, the free `to_string`, and `std::format("{}", ...)` are evaluated on a `MetricDaemonConfig`
- **THEN** the text names the subscription service and the storage directory, and the formatter output equals the member output

#### Scenario: Config serialization round-trip

- **WHEN** a `MetricDaemonConfig` is serialized with `to_json` and parsed back with `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** all fields survive the round-trip unchanged

#### Scenario: Removed HTTP fields are absent

- **WHEN** a `MetricDaemonConfig` is serialized with `to_json` and a JSON document containing retired HTTP fields is parsed with `from_json`
- **THEN** the serialized object contains no `bind_address`, `port`, `endpoint`, `enable_http`, or `http_thread` keys, and the retired keys are ignored without affecting remaining fields
