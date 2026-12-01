# Tasks

## 1. Uniform initializer and startup diagnostics

- [ ] 1.1 Add `startup_diagnostic_`, `startup_diagnostic()`,
      `clear_startup_diagnostic()`, `set_startup_diagnostic()` and the
      `fail(status, reason)` helper to `LoggerCore`; verify the header compiles
      for all three logger instantiations.
- [ ] 1.2 Change `ConsoleLogger::initialize` to
      `initialize(const Config&, M* meter = nullptr) noexcept`, update in-tree
      callers to pass `ConsoleLoggerConfig{}`, and add the compile-time
      initializer-shape checks.
- [ ] 1.3 Add file/console config-error reason helpers and route every
      `initialize()` failure through `fail()`; verify an empty `base_dir` reports
      `base_dir` and a successful initialization clears the diagnostic.
- [ ] 1.4 Move `Iceoryx2Logger` onto the inherited `startup_diagnostic()` and
      set the base view to its fixed shape-mismatch buffer; verify the existing
      incompatible-service text is unchanged.
- [ ] 1.5 Update the touched Doxygen and the logging article's initialization
      section; verify the documented console call passes an explicit config.

## 2. Skipped-record snapshots

- [ ] 2.1 Add `AsyncWorker::skipped_records()` with the sink-hook detection and
      forward it from `LoggerCore`; verify a logger without a counting sink
      reports zero.
- [ ] 2.2 Make `FileSink::malformed_` an atomic counter with
      `skipped_records()`; verify an unrepresentable line increments the count
      and still makes the next flush fail once.
- [ ] 2.3 Add `ConsoleSink` `line_truncated_`/`truncated_`, set the flag from the
      append helpers, count `render_truncated()`/line truncation once per record,
      and latch `pending_write_error_`; add long-message and long-line tests.
- [ ] 2.4 Update the console/file diagnostic specs and Doxygen references; verify
      a clean logger and `Iceoryx2Logger` report zero skipped records.

## 3. Defaults and batch-hook contract

- [ ] 3.1 Change `FileLoggerConfig::max_file_size_bytes` to `104857600`, update
      tests/docs, and verify explicit `0` still disables segmentation.
- [ ] 3.2 Tighten `AsyncWorker::call_batch_end` to require
      `{ sink.on_batch_end() } noexcept`; add a test sink with a non-noexcept hook
      and verify the worker treats it as absent.
- [ ] 3.3 Update the logging article/Doxygen for the new file default and the
      noexcept hook contract.

## 4. Integration verification

- [ ] 4.1 Build and run the full suite in Debug and Release (`-O3
      -march=native -flto`, latency/throughput gates) using
      `scripts/build.sh build-debug build-release` and `ctest`; verify 0
      failures.
- [ ] 4.2 Build and run under TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures, including the third-thread `skipped_records()` reads.
- [ ] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 4.4 Run `openspec validate --strict polish-logging-api-observability` and
      verify the change is valid.
- [ ] 4.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
