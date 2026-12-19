# Spec Delta

## MODIFIED Requirements

### Requirement: Background harvesting and collection period

`MetricProvider` SHALL bind to a `MetricSink` and run a background harvester on a `std::jthread`, delivering a batch snapshot every configured `collect_interval` (a `std::chrono::nanoseconds` field of `MetricProviderConfig`). A zero interval SHALL disable the background thread and leave `collect_now()` as the sole collection trigger.

#### Scenario: Configured period is honored

- **WHEN** the provider is configured with a 10 ms interval and a counting sink, and the test waits for several periods
- **THEN** the sink observes multiple non-decreasing batches whose arrival spacing is consistent with 10 ms within a documented scheduling tolerance

#### Scenario: Zero interval disables background collection

- **WHEN** `collect_interval` is zero and the provider is otherwise initialized
- **THEN** no batch is delivered until `collect_now()` is called explicitly

#### Scenario: Manual collection is deterministic

- **WHEN** records are written and `collect_now()` is called once
- **THEN** exactly one batch containing every registered metric is delivered to the sink on the calling thread before the call returns

#### Scenario: Harvest snapshots are consistent

- **WHEN** a batch is delivered
- **THEN** every record carries the meter name, version, metric name, kind, policies, and the values observed for that collection window

### Requirement: Provider configuration serialization

`MetricProviderConfig` SHALL implement `to_string() const` plus a free `to_string(const T&)`, non-throwing `to_json`/`from_json` for its complete visible state under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization, including the complete worker thread spec.

#### Scenario: Configuration JSON round-trip

- **WHEN** a `MetricProviderConfig` with a 10 ms interval and a named worker on CPUs `{2, 70}` with FIFO priority 30 is serialized and parsed back
- **THEN** the JSON carries the interval in nanoseconds and every worker attribute, and the parsed configuration compares equal to the original

#### Scenario: Configuration renders diagnostics

- **WHEN** `to_string()` is called on a configuration and the free `to_string` is called on the same object
- **THEN** both return equal, non-empty strings describing the interval and worker spec

#### Scenario: Configuration formats

- **WHEN** `std::format("{}", config)` is evaluated
- **THEN** the result equals the configuration's `to_string()` text
