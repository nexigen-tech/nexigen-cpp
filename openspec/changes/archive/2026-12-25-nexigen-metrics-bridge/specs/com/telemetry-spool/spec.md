# Spec Delta

## ADDED Requirements

### Requirement: Spool worker placement

`TelemetrySpoolConfig` SHALL accept optional `worker_thread` (`nexigen::runtime::ThreadSpec`, empty = inherited) for the spool background writer. The writer SHALL apply name, CPU affinity, scheduling policy/priority, and apply mode before its drain/replay loop; invalid specs fail `open` before worker start; `Required` apply failure fails `open` and `BestEffort` reports a warning; JSON, `to_string`, and formatter include it; existing spool semantics remain unchanged.

#### Scenario: Worker spec applies before drain and replay

- **WHEN** `open()` is called with a valid `worker_thread` CPU/scheduler/name spec
- **THEN** the spool writer applies the spec before its loop, and buffering/replay ordering and original transport headers remain unchanged

#### Scenario: Empty worker spec preserves inherited behavior

- **WHEN** `worker_thread` is omitted or empty
- **THEN** the worker preserves inherited affinity/scheduling and existing live/buffering/replaying behavior

#### Scenario: Invalid or failed worker spec is bounded

- **WHEN** `worker_thread` has invalid names/CPU ids/policy/priority/mode or `Required` application fails
- **THEN** `open()` fails before the worker starts; `BestEffort` failure logs/reports a warning and the spool continues

#### Scenario: Spool config serialization includes worker spec

- **WHEN** a `TelemetrySpoolConfig` with `worker_thread` round-trips through JSON and `to_string`/formatter
- **THEN** every worker field is recovered and formatter output equals `to_string()`
