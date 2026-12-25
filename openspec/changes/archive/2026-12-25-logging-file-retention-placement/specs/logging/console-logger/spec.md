# Spec Delta

## MODIFIED Requirements

### Requirement: Console writer accepts a thread specification

`ConsoleLoggerConfig` SHALL carry an optional `worker_thread` (`runtime::ThreadSpec`) for its existing writer in addition to `background_cpus`. The writer SHALL apply the effective spec before the drain loop without changing stream routing, backoff, or flush behavior. An omitted/default spec SHALL preserve legacy behavior: `background_cpus` supplies affinity-only placement (inherited when empty), `SCHED_OTHER` is kept, and no name/policy/priority is requested; legacy file-logger affinity settings SHALL NOT implicitly pin the console writer. When `worker_thread` requests name/scheduler/priority/mode but omits CPUs, non-empty `background_cpus` SHALL supply affinity; explicit worker CPUs SHALL override the pool. Invalid specs SHALL fail initialization with `InvalidArgument` before the worker starts; a `Required` application failure SHALL prevent console output, while `BestEffort` failure SHALL report the warning/diagnostic and continue with inherited attributes. JSON, `to_string`, and formatter SHALL include the field.

#### Scenario: Console writer applies valid attributes

- **WHEN** a console config supplies `worker_thread` with a name, CPUs, and FIFO/RR attributes
- **THEN** their application follows the common required/best-effort contract before the first console line

#### Scenario: Default console behavior is unchanged

- **WHEN** no worker thread spec is supplied
- **THEN** the console writer starts with inherited attributes when `background_cpus` is empty (or legacy affinity-only placement when it is non-empty) and performs no new steady-state work

#### Scenario: Background pool fills missing CPUs

- **WHEN** `worker_thread` requests scheduling/name/mode while omitting CPUs and `background_cpus` is non-empty
- **THEN** the console writer receives the pool as affinity, and explicit `worker_thread` CPUs override the pool

#### Scenario: Required failure prevents console output

- **WHEN** a required worker attribute cannot be applied or the spec is invalid
- **THEN** console initialization fails and its writer does not enter the output loop

#### Scenario: Console config serializes the worker spec

- **WHEN** a `ConsoleLoggerConfig` with `worker_thread` passes through JSON and `to_string()`/formatter under `JSON_NOEXCEPTION=1`
- **THEN** every worker field round-trips and formatter output equals `to_string()`
