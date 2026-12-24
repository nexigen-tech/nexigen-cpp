# metrics/metrics-daemon Specification

## Purpose

Defines the central metrics daemon that subscribes to `MetricFrame` events across processes and writes a quota-bounded JSON-lines history for the platform observer.

## Requirements

### Requirement: Daemon subscribes and drains frames without polling

The `MetricsDaemon` SHALL open a `Subscriber<MetricFrame>` on the configured iceoryx2 service and process incoming frames through a `WaitSet` drain loop, sleeping in the kernel until a frame arrives or a batch timer fires. The loop SHALL consume the listener activation that woke it before draining the subscriber.

#### Scenario: Frame arrives and is processed

- **WHEN** an `Iceoryx2MetricSink` publishes frames
- **THEN** the daemon's subscriber receives them within one backoff window and hands them to the history window

#### Scenario: Idle daemon costs zero CPU

- **WHEN** no frames are published for an extended period
- **THEN** the daemon's service-core utilization is 0% (WaitSet sleep, no polling)

#### Scenario: Notification activation is consumed

- **WHEN** the listener wakes the wait set with no queued frame
- **THEN** the callback drains the activation and the wait set blocks again instead of spinning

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
