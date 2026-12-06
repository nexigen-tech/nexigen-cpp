# Proposal

## Why

An application today carries four independently-configured background threads — logger writer, metrics harvester, tracing worker, and signal watcher — whose CPU placement is declared per-subsystem through three separate `worker_thread` settings plus a `signal_thread` that has no settings-file source at all. There is no way to express a single, suite-wide "background core pool" shared by every application, so operators must duplicate the same affinity across `logging.json`/`metrics.json`/`tracing.json`, and the hot/background split is left entirely to each application's own pinning. With many applications this produces inconsistent placement and no platform-level control over the shared background cores.

## What Changes

- Add `background_cpu_affinity` (a `core::CpuSet`) to the suite manifest: a suite-wide background core pool plus an optional per-application override.
- The Execution Manager resolves the pool per application and validates it is a subset of the application's `cpus`; a violation fails the manifest with `InvalidArgument`. The resolved set is written into the generated per-instance settings (a new `application.json`).
- `app::Settings` gains `background_cpus` (`core::CpuSet`), replacing the unloaded `signal_thread` field. `Application`/`TelemetryCore` resolve it once and apply it centrally to all four background threads.
- **BREAKING** — Remove the per-subsystem `worker_thread` `ThreadSpec` from logging, metrics, and tracing settings/configs. Background-thread placement now comes only from the app-level `background_cpus`.
- Background threads remain `SCHED_OTHER`; affinity is their only placement attribute. Hot-thread policy/priority stays application-owned (unchanged, via `allow_rt_priority` + `apply_thread_spec_self`).
- Harden the background pool: a cgroup CPU budget for the pool and smaller worker-thread stacks.

## Capabilities

### New Capabilities

_(none — this change modifies existing placement/configuration behavior across modules rather than introducing a new subsystem.)_

### Modified Capabilities

- `exec/app-suite`: the suite manifest gains `background_cpu_affinity`; the EM validates `background_cpu_affinity ⊆ cpus` and emits the resolved set.
- `exec/logging`: the EM logger worker takes placement from the suite background pool; `execution_manager_logger_thread` remains a compatibility record.
- `app/settings`: `Settings` gains `background_cpus` (`CpuSet`), replacing `signal_thread`.
- `app/runtime`: `Application` configures every background thread from `background_cpus`.
- `logging/logger-options`: `worker_thread` is removed from `LoggerOptions`.
- `logging/logging-settings`: the `worker_thread` merge flags are removed.
- `logging/file-logger`: the writer placement is `background_cpus`; the `worker_thread` config field is removed.
- `logging/config-json`: logger config JSON validates `background_cpus` instead of `worker_thread`.
- `metrics/metrics-settings`: `worker_thread` is removed from metrics settings.
- `metrics/snapshot-format`: `MetricProviderConfig` reads `background_cpus` and ignores legacy affinity inputs.
- `tracing/tracing-settings`: `worker_thread` is removed from tracing settings.
- `tracing/record-format`: `TracerProviderConfig` reads `background_cpus` and ignores legacy affinity inputs.
- `core/worker-thread`: `WorkerThread` accepts a configurable stack size for small background stacks.

## Impact

- **Code**: `SuiteManifest`/`suite_manifest.cpp`; `write_suite_settings` in `execution_manager.cpp`; `app::Settings`/`load_app_settings`; `TelemetryCore::initialize`; `core::WorkerThread`; logging/metrics/tracing config and settings headers (`logger_options`, `file_logger_config`, `console_logger_config`, `iceoryx2_logger_config`, `metric_provider_config`, `tracer_provider_config`); `execution_manager_logging` (the EM logger-thread override); `core/settings_io` (`read_worker_spec`).
- **Performance / latency / memory**: no producer or worker hot path changes — affinity is applied once per background thread at startup (cold path). Memory shrinks: the three per-subsystem `ThreadSpec` objects are removed in favor of one `CpuSet` per application, and smaller worker stacks (default ~256 KiB vs 8 MiB) reduce per-thread virtual/resident memory. No allocation is added to any hot path.
- **Dependencies**: none new (continues to use `nlohmann/json` 3.12.0 only).
- **Breaking**: settings schema (removal of `worker_thread`). Manifest change is additive (new optional field).

### Open reconciliation (design)

- The `chrono` subsystem also starts an optional background thread (`ChronoWorker` when `collect_interval > 0`) whose placement is currently configured through `chrono-settings`. Whether it joins the same `background_cpus` pool or keeps a separate setting is resolved in `design.md`.
