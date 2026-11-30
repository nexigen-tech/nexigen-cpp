# Tasks

## 1. Worker event-failure latch

- [x] 1.1 Add a worker-owned `std::uint8_t pending_event_error_{0}` to
      `AsyncWorker` (encoded as `ErrorCode + 1`, 0 = none); document that only
      the worker thread touches it.
- [x] 1.2 In the normal drain loop, inspect the `Status` from `sink.on_event()`;
      store only the first non-OK status and continue draining the batch.
- [x] 1.3 Apply the same status capture in the shutdown drain so a failing final
      event is still reported by the last `publish_sync`.
- [x] 1.4 In `publish_sync`, take the pending event error and clear it; call
      `sink.flush()` and use the flush error only when no earlier event error is
      pending. Publish the combined byte through the existing `sync_error` cell.

## 2. Iceoryx2 semantics and diagnostics

- [x] 2.1 Keep `Iceoryx2Sink::on_event` returning `SystemError` on `send_copy`
      failure; keep `notify()` failure best-effort.
- [x] 2.2 Update `AsyncWorker` Doxygen: the first `on_event` failure since the
      last flush is surfaced by `flush()` and cleared.
- [x] 2.3 Update `docs/articles/logging.md` iceoryx2 section: a failed publish
      is visible through `flush() == SystemError`, while notify remains
      best-effort.

## 3. Tests

- [x] 3.1 Add a `FailingSink` test helper in
      `tests/logging/async_worker_test.cpp` satisfying
      `detail::RecordSink<FailingSink, LogRecord<128>>`: configurable
      `on_event` failure, delivered-event count, OK `flush/start/stop`.
- [x] 3.2 Test: with `fail_events=true`, the first `flush()` returns
      `ErrorCode::SystemError`; a second `flush()` returns OK (the report was
      cleared).
- [x] 3.3 Test: records delivered after a failed event still reach the sink, and
      a new failure after the clear is reported again.
- [x] 3.4 Register the suite in `tests/logging/main.cpp` and confirm the existing
      iceoryx2 and flush-summary suites remain green.

## 4. Verification and docs

- [x] 4.1 Update Doxygen in `async_worker.hpp` and the touched test helpers.
- [x] 4.2 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 4.3 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 4.4 Run `openspec validate --strict fix-ice-publish-observability`.
- [x] 4.5 Run `graphify update .` after the code changes.
