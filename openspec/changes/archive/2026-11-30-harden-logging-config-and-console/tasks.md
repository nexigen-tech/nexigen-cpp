# Tasks

## 1. Shared config JSON dialect

- [x] 1.1 Add `include/nexigen/logging/detail/config_json.hpp` with
      `parse_throttle_json`, `parse_rotation_json`, `parse_spam_json`,
      `read_optional_throttle/rotation/spam/level/worker/poll/app_id` and the
      matching writers.
- [x] 1.2 Make `SpamProtectionConfig::from_json` strict via `parse_spam_json`
      (assign only on success).
- [x] 1.3 Rewrite `src/logging/console_logger_config.cpp`,
      `file_logger_config.cpp` and `iceoryx2_logger_config.cpp` on the shared
      helpers; delete the local `parse_throttle`, `parse_worker_thread` and
      `try_read_*` copies.
- [x] 1.4 Keep the `ThrottleConfig`/`RotationConfig` ADL `from_json` wrappers
      strict and document the document-level contract.

## 2. Console write diagnostics

- [x] 2.1 Add `pending_write_error_` to `ConsoleSink`; set it when `write_all`
      fails, leaving `on_event` non-blocking and returning OK.
- [x] 2.2 `ConsoleSink::flush()` returns `SystemError` when the flag is set and
      clears it; document the parity with the file sink.
- [x] 2.3 Block `SIGPIPE` on the worker thread in `start()` and drain a pending
      signal after `EPIPE` (`sigtimedwait` with a zero timeout).
- [x] 2.4 Surface the status through `ConsoleLogger::flush()`/`quiesce()` and
      update the Doxygen that still says the console flush is always OK.

## 3. Tests

- [x] 3.1 Table-driven strictness test across the three configs: malformed
      scalar, malformed nested `throttle`/`rotation`/`spam_protection`/
      `worker_thread`, unknown keys ignored, non-object ignored, valid
      round-trip.
- [x] 3.2 `SpamProtectionConfig` strict case: a malformed document leaves the
      target unchanged.
- [x] 3.3 Console closed-stream case: the producer stays unblocked, `flush()`
      returns `SystemError`, a second flush returns OK, the process survives.
- [x] 3.4 Confirm an `EPIPE` after close does not raise SIGPIPE in a harness that
      would otherwise terminate.

## 4. Verification and docs

- [x] 4.1 Update Doxygen in every touched header (`@brief`, `@param`, `@return`,
      `@tparam`).
- [x] 4.2 Update `docs/articles/logging.md` (console failure visibility) and the
      config-JSON wording where needed.
- [x] 4.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates included), TSan and ASan.
- [x] 4.4 Confirm the accepted-record latency gates still pass (accepted <= 20 ns,
      metered <= 20 ns).
- [x] 4.5 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 4.6 Run `openspec validate --strict` for the change.
