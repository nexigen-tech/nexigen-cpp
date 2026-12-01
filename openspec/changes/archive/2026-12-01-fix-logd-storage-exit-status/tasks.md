# Tasks

## 1. Storage-aware exit status

- [x] 1.1 In `run_session()`, keep `flush_and_close()` and the final `stopped`
      summary in place, then return `sink.storage_errors == 0 ? 0 : 1`; verify the
      existing clean SIGTERM smoke still exits 0.
- [x] 1.2 Add `tools/nexigen-logd/storage_exit_test.sh`: a regular file as
      `log_directory`, wait for startup, send SIGTERM, assert exit 1, a
      `nexigen-logd: storage:` diagnostic, and a non-zero `storage_errors` in the
      summary.
- [x] 1.3 Register the new shell test in `tools/CMakeLists.txt` beside
      `nexigen_logd_smoke` with `TIMEOUT 60 LABELS "tools"`; verify CTest lists
      and runs it.
- [x] 1.4 Extract the session counters into `tools/nexigen-logd/session_counters.hpp`
      and add `session_counters_test.cpp` covering clean, skipped-only,
      storage-failure and mixed sessions; register it in `tools/CMakeLists.txt`.

## 2. Documentation

- [x] 2.1 Update the `nexigen-logd` section of `docs/articles/logging.md`: storage
      failures are counted during the session and a graceful stop with a
      non-zero counter now exits non-zero; skipped lines remain reported but do
      not change the status.
- [x] 2.2 Update the touched Doxygen in `tools/nexigen-logd/main.cpp` so
      `run_session()` documents the shutdown exit-status rule.

## 3. Integration verification

- [x] 3.1 Build Debug and Release with `scripts/build.sh build-debug
      build-release` and run the tools/logging CTest suites; verify
      `nexigen_logd_smoke`, `nexigen_logd_storage_exit`, `nexigen_logd_required_spec`
      and the existing log-daemon tests pass.
- [x] 3.2 Build and run the affected tests under TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures.
- [x] 3.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 3.4 Run `openspec validate --strict fix-logd-storage-exit-status` and verify
      the change is valid.
- [x] 3.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived spec and the graph output.
