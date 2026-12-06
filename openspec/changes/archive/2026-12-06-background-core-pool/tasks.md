# Tasks

## 1. Core: configurable worker stack size

- [x] 1.1 Add an optional stack size to `core::WorkerThread::start` applied via `pthread_attr_setstacksize`, defaulting to a small 256 KiB stack; verify the new `core/worker-thread` scenarios (default small stack, explicit size, zero = default) pass in `tests/core/core_test.cpp`
- [x] 1.2 Update the `core/worker-thread` Doxygen comments and spec, and verify `nexigen_core` unit tests still pass

## 2. Manifest and EM: background pool declaration and delivery

- [x] 2.1 Add `background_cpu_affinity` (`core::CpuSet`) to `SuiteManifest` (suite pool) and `AppSpec` (per-app override) with `to_string`/`to_json`/`from_json`; verify the `exec/app-suite` round-trip scenario passes in `tests/exec`
- [x] 2.2 Resolve the pool per application (app override wins, else the suite pool) and validate `background_cpu_affinity ⊆ cpus` (or resource-group `cpus`); verify a manifest with a background CPU outside the application CPUs is rejected with `InvalidArgument` and starts nothing
- [x] 2.3 Emit the resolved pool into a new per-instance `application.json` (`AppSettingsPaths::application` + `write_suite_settings`); verify the generated settings file contains the `background_cpus` set

## 3. App: `background_cpus` and central application

- [x] 3.1 Replace `app::Settings::signal_thread` with `background_cpus` (`core::CpuSet`) and add its loader plus JSON/diagnostic coverage; verify the `app/settings` scenarios pass in `tests/app`
- [x] 3.2 Apply `background_cpus` from `TelemetryCore::initialize` to the logger, metrics, tracing, and signal-watcher starts; verify the `app/runtime` scenarios (every background thread inherits the pool, the run thread is unchanged, empty pool requests nothing) pass in `tests/app`

## 4. Remove per-subsystem `worker_thread`

- [x] 4.1 Remove `worker_thread` from logging (`LoggerOptions` and the file/console/iceoryx2 configs, the merge flags, and the apply helpers); verify `tests/logging` passes and the removed `logging/logging-settings` requirement no longer applies
- [x] 4.2 Remove `worker_thread` and the legacy affinity inputs from metrics settings; verify `tests/metrics` passes
- [x] 4.3 Remove `worker_thread` and the legacy affinity inputs from tracing settings; verify `tests/tracing` passes
- [x] 4.4 Remove the EM logger-thread `worker_thread` override path in `execution_manager_logging` in favor of the shared pool; verify `tests/exec` passes

## 5. Background pool budget

- [x] 5.1 Verify the background pool's CPU is budgeted through the application's existing resource-group `cpu_quota_us` and document the operator workflow in the exec docs; verify a suite example with a budgeted resource group caps background CPU

## 6. Integration and quality gates

- [x] 6.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`)
- [x] 6.2 Update Doxygen comments (`/// @brief`, `@param`, `@return`, `@tparam`) across every touched header in `include/nexigen/{core,app,exec,logging,metrics,tracing}/`
- [x] 6.3 Update the Mermaid diagrams in `docs/architecture.md` to reflect the new background-pool flow (manifest → settings → application) and the removal of per-subsystem worker placement

## Workflow follow-up

- Archive the change after review, then open the separate `SCHED_DEADLINE` change for `core/thread-management`.
