# Spec Delta

## ADDED Requirements

### Requirement: Iceoryx2 logger worker thread spec

`Iceoryx2LoggerConfig` SHALL accept optional `worker_thread` (`runtime::ThreadSpec`, empty = inherited) selecting worker name, CPU affinity, scheduling policy/priority, and apply mode. When `worker_thread` omits CPUs, `background_cpus` SHALL supply affinity; invalid specs fail initialization before worker start; JSON, `to_string`, and formatter include it; the worker SHALL apply it before its body, with `Required` aborting and `BestEffort` reporting failure.

#### Scenario: Worker spec applies to the logger worker

- **WHEN** `Iceoryx2LoggerConfig` carries a valid `worker_thread` with name, CPUs, policy/priority, and mode
- **THEN** initialization starts the worker with that spec applied before its publish loop and log frame layout/publication semantics remain unchanged

#### Scenario: Background pool fills missing worker CPUs

- **WHEN** `worker_thread` requests scheduling/name/mode but omits CPUs while `background_cpus` is non-empty
- **THEN** the worker receives `background_cpus` as affinity; when `worker_thread` is empty legacy `background_cpus` behavior remains

#### Scenario: Invalid or failed worker spec is bounded

- **WHEN** `worker_thread` has invalid fields or `Required` application fails
- **THEN** initialization fails with `InvalidArgument`/error and starts no worker; `BestEffort` failure reports warning and keeps the worker operating

#### Scenario: Logger config serialization includes worker spec

- **WHEN** an `Iceoryx2LoggerConfig` with `worker_thread` round-trips through JSON and `to_string`/formatter
- **THEN** every worker field is recovered and formatter output equals `to_string()`
