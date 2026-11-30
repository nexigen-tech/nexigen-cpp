# Tasks

## 1. Shared fixed-text helper

- [ ] 1.1 Add `include/nexigen/logging/detail/fixed_text.hpp` with
      `valid_required_text`, `valid_optional_text` and the fixed-buffer
      `copy_into`; add focused unit tests for empty/long/embedded-NUL inputs and
      NUL-terminated truncation.
- [ ] 1.2 Replace `FileLogger`'s private `copy_into`/`valid_path`/
      `valid_optional_text` with the shared helper; verify the file logger
      configuration tests still accept/reject the same paths.
- [ ] 1.3 Replace `Iceoryx2Logger`'s private `copy_into`/`valid_text` with the
      shared helper; verify service-name/app-id validation tests are unchanged.

## 2. Settings vocabulary reuse

- [ ] 2.1 Remove `env_value` and `parse_u64` from `src/logging/settings.cpp` and
      use `core::settings_io::env_value`/`parse_u64`; verify every logging
      settings loader test still produces the same diagnostics and merged values.

## 3. Shared write loop

- [ ] 3.1 Add the no-throw failure-observer overload to
      `core::sink_io::write_all`; the three-argument overload delegates with a
      no-op. Add a core test where a closed-read-end pipe reports `EPIPE` to the
      observer and returns `SystemError`.
- [ ] 3.2 Delete `ConsoleSink::write_all` and call the shared loop with an
      `EPIPE` observer that runs `drain_pending_sigpipe`; verify the existing
      closed-pipe/SIGPIPE test still reports the failure through `flush()`.
- [ ] 3.3 Add the `core/sink-plumbing` spec delta scenario for the observer and
      keep the three-argument file-sink path covered by the existing core tests.

## 4. Logging test sanitizer

- [ ] 4.1 Move `NX_SANITIZER_BUILD` detection into
      `tests/logging/logging_test_support.hpp` and remove the private block from
      `tests/logging/throughput_test.cpp`; verify both the latency and throughput
      tests compile and run in Release and sanitizer configurations.

## 5. Docs/spec sync

- [ ] 5.1 Update `openspec/specs/logging/multi-producer/spec.md` to compile-time
      `MaxThreads`/`ShardCapacity`, defaults `32`/`128`, and explicit-over-limit
      rejection; verify `openspec validate --strict`.
- [ ] 5.2 Update the `ConsoleSink` row in `docs/articles/logging.md` so write
      failures are reported by the next `flush()`, and correct the monotonic
      timestamp comment in `console_sink.hpp`.
- [ ] 5.3 Correct the `ShardPool::capture_flush_targets` comment: a free/unused
      shard contributes its current producer position and is already satisfied
      because its consumer head equals its tail; verify the text matches the
      implementation.

## 6. Integration verification

- [ ] 6.1 Build and run the full suite in Debug and Release (`-O3
      -march=native -flto`, latency/throughput gates) using
      `scripts/build.sh build-debug build-release` and `ctest`; verify 0
      failures and unchanged latency/throughput numbers.
- [ ] 6.2 Build and run under TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures, including the console EPIPE probe.
- [ ] 6.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 6.4 Run `openspec validate --strict dedupe-logging-internals-and-sync-docs`
      and verify the change is valid.
- [ ] 6.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
