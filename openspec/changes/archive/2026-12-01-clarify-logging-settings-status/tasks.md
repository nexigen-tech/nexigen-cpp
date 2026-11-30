# Tasks

## 1. Settings contract and presence flags

- [x] 1.1 Add `bool max_file_size_set{false}` to `logging::Settings`, document it
      next to the capacity flags, and verify the logging settings suite still
      compiles (`cmake --build build-debug -j 64 --target nexigen_logging_tests`).
- [x] 1.2 Extend the JSON sanitizer and environment overlay so
      `max_file_size_bytes` sets `max_file_size_set` only for an accepted value
      (including explicit `0`); add loader tests for file, environment, absent,
      rejected and zero values (`tests/logging/settings_test.cpp`).
- [x] 1.3 Remove the whole-block `valid` short-circuit in
      `sanitize_spam_protection_field`; accepted sibling subfields must still
      merge when one subfield is invalid. Add a test proving a valid quota
      survives an invalid `bypass_min_level`.
- [x] 1.4 Make `Settings::to_string()` and `to_json()` name every presence flag
      (`loaded`, all three capacity flags, `max_file_size_set`,
      `worker_thread_set`, `worker_cpus_set`); add the rendering test from the
      spec and verify `std::format("{}", settings)` still equals `to_string()`.
- [x] 1.5 Update `docs/articles/logging.md` for the presence-flag list,
      `loaded` as file presence only, and the fact that `apply_to` transfers
      `spam_protection` directly instead of synthesizing a file throttle.

## 2. ExecutionManager mapping

- [x] 2.1 Make `load_execution_manager_logging_settings("")` still apply the
      environment overlay (disable only the file source); add a test with
      `NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` and
      `NEXIGEN_LOG_CPU_AFFINITY` and assert the merged settings.
- [x] 2.2 Add the testable
      `make_execution_manager_logger_config(settings, primary_dir, app_name,
      level, logger_thread, out)` helper; verify it maps level, worker, poll
      interval, anti-spam and explicit size, and sets app/path/file/rotation.
- [x] 2.3 Use the helper from `start_logger`, remove the `settings.loaded`
      gates, stop synthesizing `FileLoggerConfig::throttle`, and keep
      `max_file_size_bytes == 0` when `max_file_size_set` is false. Add config
      tests for absent, explicit and zero size plus `throttle.enabled == false`.
- [x] 2.4 Remove the `loaded` gate from `resolve_logger_thread` so the merged
      canonical or legacy worker spec applies; verify the writer mask test still
      covers an explicit manifest spec and a settings-only spec.
- [x] 2.5 Update `init_suite_logging` to keep the best-effort settings, derive
      the level from `manifest.log_level` or the merged `initial_log_level`, and
      emit one warning per diagnostic. Add an exec/suite test for an invalid
      field next to a valid one.
- [x] 2.6 Update the `execution_manager_logging.hpp` Doxygen: empty path keeps
      environment sources, settings supply anti-spam (not throttle), and the
      config helper's override order.

## 3. App diagnostics

- [x] 3.1 In `App::load_or_default_settings`, print every non-empty logging,
      metrics, tracing and chrono diagnostic to standard error before returning
      the loader failure; keep the existing fail-fast return and the error-code
      line.
- [x] 3.2 Add an `app_runtime_test` that redirects stderr, calls `App::create`
      with an invalid `logging.json` field, and asserts the recorded field name
      appears while creation fails without initialization.

## 4. Integration verification

- [x] 4.1 Build and run the full suite in Debug and Release (`-O3
      -march=native -flto`, latency/throughput gates): `scripts/build.sh
      build-debug build-release` then `ctest --test-dir build-debug
      --output-on-failure` and the same for Release; verify 0 failures.
- [x] 4.2 Build and run under TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`) and verify 0
      failures.
- [x] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 4.4 Run `openspec validate --strict clarify-logging-settings-status` and
      verify it reports the change valid.
- [x] 4.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
