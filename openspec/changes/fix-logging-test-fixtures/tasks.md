# Tasks

## 1. Fixture helpers

- [ ] 1.1 Add `<filesystem>`, `reset_path(path)` and `fresh_path(prefix)` to
      `tests/logging/logging_test_support.hpp`; verify the logging test target
      compiles.
- [ ] 1.2 Add the stale-path regression test: pre-create a file/directory,
      call `reset_path`/`fresh_path`, and assert the stale entry is gone.

## 2. File and throughput fixtures

- [ ] 2.1 Reset the file-logger per-run root in its one-time initializer and
      switch the soak fixture to `fresh_path("file-soak")` with end-of-test
      cleanup; verify the soak line count passes on a run after a pre-created
      `soak.jsonl`.
- [ ] 2.2 Switch `throughput_test.cpp` to `fresh_path("throughput-file")` and
      keep the end-of-test cleanup; verify the file benchmark still prints and
      passes its floor.

## 3. Remaining logging roots

- [ ] 3.1 Apply `reset_path` to the one-time roots in
      `composite_logger_test.cpp`, `logger_core_test.cpp`,
      `quiescence_test.cpp`, `stress_test.cpp`, `suppression_test.cpp` and
      `worker_test.cpp`.
- [ ] 3.2 Apply `reset_path` to `rotation_test.cpp`'s per-test base and to each
      `log_daemon_test.cpp` per-test root before use.
- [ ] 3.3 Add a comment in `logging_test_support.hpp` documenting that
      `fresh_path` is for PID-reuse-safe fixtures and that cleanup errors are
      intentionally ignored.

## 4. Integration verification

- [ ] 4.1 Build and run the logging suite twice in Release; verify both runs are
      green and no per-PID fixture is required to be manually removed.
- [ ] 4.2 Build and run Debug plus TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures.
- [ ] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 4.4 Run `openspec validate --strict fix-logging-test-fixtures` and verify
      the `skip_specs` change is valid.
- [ ] 4.5 Run `graphify update .` after the changes and verify the graph refresh
      completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived change and the graph output.
