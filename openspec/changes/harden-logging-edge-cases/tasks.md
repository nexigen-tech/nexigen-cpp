# Tasks

## 1. Diagnostic string parity

- [ ] 1.1 Add `skipped=<n>` and conditional `startup=<text>` to
      `FileLogger::to_string()` and `ConsoleLogger::to_string()`; add
      `skipped=<n>` to `Iceoryx2Logger::to_string()`.
- [ ] 1.2 Extend the logger diagnostic tests to cover a non-zero skipped count,
      a failed-initialization startup text, and the absence of `startup=` after
      success.

## 2. UTF-8-safe console truncation

- [ ] 2.1 Add `utf8_safe_prefix()` to `logging/detail/fixed_text.hpp` and unit
      tests for ASCII, 2/3/4-byte sequences, cuts inside continuation bytes, and
      a completely filled buffer ending mid-sequence.
- [ ] 2.2 Use the helper in `ConsoleSink::append_sv()` and to normalize the
      rendered message length before appending; verify a long Cyrillic message
      ends on a code-point boundary and still increments `skipped_records()` and
      the next-flush error report.

## 3. File shutdown sync

- [ ] 3.1 Add `FileSink::dirty_`; set it on a successful batch write, clear it
      after a successful `fsync`, and reset it on rotation/descriptor switch.
- [ ] 3.2 Change `stop()` to drain the batch and call `fsync` only when dirty;
      add a direct-sink test proving `on_event()` without `flush()` still writes
      the line on `stop()`.

## 4. Cleanup and docs

- [ ] 4.1 Remove the unused `drained.notify_all()` from `publish_sync()` and
      verify the concurrent-flush tests still pass.
- [ ] 4.2 Update `docs/articles/logging.md` and the touched Doxygen for the
      diagnostic fields, UTF-8 truncation, and conditional shutdown fsync.

## 5. Integration verification

- [ ] 5.1 Build and run Debug and Release (`-O3 -march=native -flto`, strict
      latency/throughput gates): `scripts/build.sh build-debug build-release`
      and `ctest`; verify 0 failures.
- [ ] 5.2 Build and run TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures.
- [ ] 5.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 5.4 Run `openspec validate --strict harden-logging-edge-cases` and verify
      the change is valid.
- [ ] 5.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
