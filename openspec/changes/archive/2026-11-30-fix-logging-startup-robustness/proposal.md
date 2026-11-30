# Proposal

## Why

Two startup paths can put a logger into a bad state:

- `src/logging/settings.cpp` sets `ring_capacity_set`, `max_threads_set` and
  `message_capacity_set` **before** validating the value
  (`sanitize_positive_u32_field:127`, `apply_positive_u32_env`). A malformed
  capacity therefore leaves the flag set and the default value in place; with
  `LoggerOptions` defaults `65536/64` and a default logger limit of `128/32`,
  `check_capacity` rejects initialization. A typo in `logging.json` or
  `NEXIGEN_LOG_RING_CAPACITY=abc` turns a best-effort field into a startup
  failure. `sanitize_worker_thread_field` has the same flag-before-parse shape
  for `worker_thread_set`/`worker_cpus_set`.
- `AsyncWorker::start` constructs the sink (`sink_.emplace`) before asking the
  worker to start (`async_worker.hpp:298-299`). A second `initialize()` on a
  running logger destroys the live sink while the worker still holds a
  reference to it; `worker_.start` then returns `Conflict`. Depending on the
  logger, the second call can also re-calibrate producer stamp state or create
  a replacement iceoryx2 node before the failure is detected.

## What Changes

- Set capacity presence flags only when the field was present and successfully
  parsed and range-checked; a malformed file or environment value leaves the
  flag false and keeps the previous/default value.
- Set `worker_thread_set`/`worker_cpus_set` only after the thread spec parses
  successfully; a malformed spec is diagnosed and does not partially apply a
  canonical worker configuration.
- Add a shared `LoggerCore::ensure_not_running()` guard and call it at the top
  of `ConsoleLogger`, `FileLogger` and `Iceoryx2Logger` initialization, before
  meter binding, producer calibration, node creation or sink construction.
  A repeated `initialize()` on a running logger returns `ErrorCode::Conflict`
  and leaves the running logger untouched.
- Add a defense-in-depth guard in `AsyncWorker::start` so it cannot replace a
  live sink even if a future caller bypasses the logger-level check.
- Tests: malformed file/env capacity keeps the flag false and a default logger
  still initializes; malformed `worker_thread` leaves both flags false; a
  second `initialize()` returns `Conflict`, the first worker still flushes, and
  the sink is not replaced.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/logging-settings`: presence flags are set only for accepted values;
  malformed capacity/worker fields do not become explicit requests.
- `logging/logger-quiescence`: repeated initialization while the consumer is
  running is rejected with `Conflict` before any sink/producer/transport state
  is touched.

## Impact

- **Code:** `src/logging/settings.cpp`,
  `include/nexigen/logging/detail/logger_core.hpp`,
  `include/nexigen/logging/detail/async_worker.hpp`,
  `include/nexigen/logging/{console,file,iceoryx2}_logger.hpp`, and the
  logging tests.
- **Performance:** none; all changes are cold initialization/settings paths.
- **Memory:** none.
- **APIs:** a second `initialize()` on a running logger now returns
  `ErrorCode::Conflict` instead of partially reinitializing; valid startup is
  unchanged. Malformed capacity values no longer reject a logger that should
  have used its compile-time limits.
- **Dependencies:** none.
- **Docs:** Doxygen on the touched headers and the settings/initialization
  sections of `docs/articles/logging.md`.

## Non-Goals

- Changing the documented `LoggerOptions` defaults `65536/64`; the explicit
  “copy the defaults into the file” trap is a separate ergonomics decision.
- Making the settings loader strict at the application boundary.
- Changing the logger record or drop-accounting hot path.
