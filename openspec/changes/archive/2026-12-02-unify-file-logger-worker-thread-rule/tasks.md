# Tasks

## 1. Unify the worker-thread mapping

- [x] 1.1 In `src/logging/file_logger_config.cpp`, replace `out.worker_thread = options.worker_thread;` with `detail::apply_canonical_worker_thread(settings, out.worker_thread);`, and update the affinity tests that asserted the old direct-copy behavior (`tests/logging/worker_test.cpp` and `tests/logging/settings_test.cpp`). Verify: a file config built from settings with only legacy affinity yields an empty worker CPU set, and the logging suite passes.

- [x] 1.2 Add the `logging/file-logger` delta spec (`specs/logging/file-logger/spec.md`) with the "Legacy affinity does not implicitly pin the file writer" requirement and its two scenarios. Verify: `openspec validate "unify-file-logger-worker-thread-rule"` accepts the delta.

## 2. Verification

- [x] 2.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including `nexigen_complexity_gate`. Verify: 100% pass.

- [x] 2.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the logging + exec suites in each (`ctest -R 'logging|exec'`). Verify: all pass.

- [x] 2.3 `openspec validate "unify-file-logger-worker-thread-rule"` clean. Verify: change valid with the delta spec.

## Workflow follow-up

- Archive the change after review; the archive syncs the `logging/file-logger`
  delta into the main spec.
