# Tasks

## 1. FileSink failure latching

- [x] 1.1 Change `FileSink::rotate_segment()` to return `bool` (or
      `core::Status`) so the caller knows whether the next segment is live; keep
      the old descriptor live on failure.
- [x] 1.2 In `FileSink::on_event`, set `pending_write_error_` and return
      `ErrorCode::SystemError` when `format_json_line` returns 0; increment
      `malformed_` and never write a partial line.
- [x] 1.3 When `open_current()` fails during the hour-boundary switch, set
      `pending_write_error_`, keep writing to the old free descriptor, and let
      the next `flush()` report the failure.
- [x] 1.4 When `rotate_segment()` fails, set `pending_write_error_`, keep the
      old descriptor live, and let the next `flush()` report the failure.
- [x] 1.5 Confirm `flush()` reports and clears both the new and existing
      pending flags; keep `fsync` failure reporting unchanged.

## 2. Tests

- [x] 2.1 Direct `FileSink` test: start a sink with `RotationSchedule::None`,
      feed a `LogRecord` whose `function_name` is a static multi-kilobyte
      string, assert `on_event` returns `SystemError`, the first `flush()`
      returns `SystemError`, and the second returns OK.
- [x] 2.2 Direct `FileSink` rotation test: with the test time base attached and
      `RotationSchedule::Hourly`, replace the base directory with a regular file
      after the initial open, feed a record whose UTC hour jumps, assert the
      line still reaches the old descriptor and the next `flush()` returns
      `SystemError`.
- [x] 2.3 Confirm a normal `FileLogger` flush after valid records still returns
      OK and existing file-logger/rotation/quiescence tests remain green.

## 3. Docs and verification

- [x] 3.1 Update `FileSink`/`FileLogger` Doxygen for the skipped-line and
      rotation-failure flush semantics.
- [x] 3.2 Update the file-logger section of `docs/articles/logging.md` so
      `flush()` is described as the surface for skipped/rotation failures.
- [x] 3.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 3.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 3.5 Run `openspec validate --strict fix-logging-sink-observability`.
- [x] 3.6 Run `graphify update .` after the code changes.
