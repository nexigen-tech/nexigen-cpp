# Tasks

## 1. Fixture helpers

- [x] 1.1 Add `tests/logging/logging_test_paths.hpp` with `<filesystem>`,
      `unique_path`, `reset_path(path)` and `fresh_path(prefix)`; include it from
      `logging_test_support.hpp` and the standalone `log_daemon_test.cpp`, and
      verify both logging targets compile.
- [x] 1.2 Add the stale-path regression test: pre-create a file/directory,
      call `reset_path`/`fresh_path`, and assert the stale entry is gone.

## 2. File and throughput fixtures

- [x] 2.1 Reset the file-logger per-run root in its one-time initializer and
      switch the soak fixture to `fresh_path("file-soak")` with end-of-test
      cleanup; verify the soak line count passes on a run after a pre-created
      `soak.jsonl`.
      Discovered while verifying: the burst also crosses the 100 MiB
      `max_file_size_bytes` default on this machine, so the sink starts
      `soak.1.jsonl` and a single-file line count reads short. The soak fixture
      now sets `max_file_size_bytes = 0` (one file for the whole run), matching
      its documented "clean accounting" intent; the assertion is unchanged.
      Also reset the nine sibling roots in `file_logger_test.cpp` that are not
      descendants of `file_logger_base()`: `nexigen-fl-batch-`, `nexigen-fs-skip-`,
      `nexigen-fs-stop-`, `nexigen-fs-rot-`, `nexigen-fs-size-`, `nexigen-fl-cont-`,
      and the `-tb-offset`/`-tb-uncal`/`-tb-wall` suffixes of the base.
- [x] 2.2 Switch `throughput_test.cpp` to `fresh_path("throughput-file")` and
      keep the end-of-test cleanup; verify the file benchmark still prints and
      passes its floor.

## 3. Remaining logging roots

- [x] 3.1 Apply `reset_path` to the one-time roots in
      `composite_logger_test.cpp`, `logger_core_test.cpp`,
      `quiescence_test.cpp`, `stress_test.cpp`, `suppression_test.cpp` and
      `worker_test.cpp`; the worker bases are per-test locals, so their reset
      runs once per test function rather than in a static initializer.
- [x] 3.2 Apply `reset_path` to `rotation_test.cpp`'s per-test base and to each
      `log_daemon_test.cpp` per-test root before use.
- [x] 3.3 Document in `logging_test_paths.hpp` that `fresh_path` is for
      PID-reuse-safe fixtures and that cleanup errors are intentionally ignored.

## 4. Integration verification

- [x] 4.1 Build and run the logging suite twice in Release; verify both runs are
      green and no per-PID fixture is required to be manually removed.
      Also replayed real PID reuse: a forked child was blocked before `exec`,
      every per-PID logging fixture was polluted with stale lines for that
      child's PID, and the suite then ran on that PID. The pre-change binary
      failed 15 assertions; the fixed binary passed with 0 failures.
- [x] 4.2 Build and run Debug plus TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures.
- [x] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 4.4 Run `openspec validate --strict fix-logging-test-fixtures` and verify
      the `skip_specs` change is valid.
- [x] 4.5 Run `graphify update .` after the changes and verify the graph refresh
      completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived change and the graph output.
