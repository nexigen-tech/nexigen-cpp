# Tasks

## 1. File benchmark and compile-time guard

- [ ] 1.1 Add `static_assert(json_scratch_capacity <= batch_capacity)` beside the
      `FileSink` capacity constants; verify the logging test target compiles.
- [ ] 1.2 Replace the raw `/tmp/opencode/...` fixture in
      `tests/logging/throughput_test.cpp` with `unique_path("throughput-file")`
      and remove stale output before/after the run; verify no directory remains.
- [ ] 1.3 Raise the strict Release file floor to `1'000'000` records/s and keep
      Debug/sanitizer builds print-only; verify a Release run prints the number
      and passes the gate.

## 2. Console benchmark

- [ ] 2.1 Add a console throughput case with `ConsoleLogger<131072, 128, 1>`,
      fd-1 redirection to `/dev/null`, a scoped restore, warmup, `kRecords`
      records and `flush()`.
- [ ] 2.2 Add a conservative strict Release console floor of `100'000`
      records/s and print `throughput: console <n> records/s` in every
      configuration; verify the logging suite restores stdout and exits cleanly.

## 3. Iceoryx2 benchmark

- [ ] 3.1 Add a COM-gated `test_throughput` suite to
      `tests/logging/iceoryx2_logger_test.cpp` using a unique service and the
      default `Iceoryx2Logger<131072, 128, 1>` with no subscribers.
- [ ] 3.2 Emit `kRecords`, `flush()`, `quiesce()`, print
      `throughput: ice <n> records/s (no subscribers)`, and leave it
      non-gated; verify `nexigen_logging_com_tests` passes in Release and under
      sanitizers.

## 4. Batch-size decision and documentation

- [ ] 4.1 Keep the worker batch at 64 and document the measured baseline; do not
      change the batch size without a separate measured change.
- [ ] 4.2 Update `docs/articles/logging.md` with the file/console/ice benchmark
      commands, the new floor values, and the 64-record rationale.

## 5. Integration verification

- [ ] 5.1 Build and run Debug and Release (`-O3 -march=native -flto`, strict
      latency/throughput gates): `scripts/build.sh build-debug build-release`
      and `ctest`; verify 0 failures and record all three throughput numbers.
- [ ] 5.2 Build and run TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify the
      benchmarks print without gating and 0 tests fail.
- [ ] 5.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 5.4 Run `openspec validate --strict logging-throughput-followups` and
      verify the `skip_specs` change is valid.
- [ ] 5.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived change and the graph output.
