# Proposal

## Why

The async loggers still present three API/observability gaps:

- `ConsoleLogger` has a by-value, defaulted `initialize(Config)` while file and
  iceoryx2 take `const Config&` without a default;
- only `Iceoryx2Logger` explains why initialization failed; file and console
  return only `ErrorCode::InvalidArgument`;
- console truncation is silent: a long message or line is written shortened
  without a counter or a `flush()` report, while the file sink already latches
  scratch overflow but exposes no skipped-record count.

`FileLoggerConfig` also defaults to unlimited size while `LoggerOptions` defaults
to 100 MiB, and the optional `on_batch_end` hook is documented as `noexcept` but
the worker's requires-expression accepts a throwing hook.

## What Changes

- Make `initialize(const Config&, M* meter = nullptr) noexcept` the one config
  initializer shape for console, file and iceoryx2; the console config must be
  passed explicitly.
- Add `startup_diagnostic() const noexcept -> std::string_view` to every async
  logger. It is empty after success and names the rejected field/reason after a
  failure; iceoryx2 keeps its dynamic incompatible-service text.
- Add `skipped_records() const noexcept -> std::size_t` to every async logger:
  cumulative file scratch skips and console truncations, readable from a third
  thread; sinks that track no skips report zero.
- Make console truncation visible: write the truncated line, count it and latch
  the loss so the next `flush()` returns `SystemError` once, matching the file
  sink's overflow report.
- Default `FileLoggerConfig::max_file_size_bytes` to `104857600` (100 MiB) to
  match `LoggerOptions`; explicit `0` remains unlimited.
- Require `on_batch_end() noexcept` in the worker probe, as the multi-producer
  spec already states.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/logger-concept`: uniform config initializer, startup diagnostics and
  skipped-record snapshots.
- `logging/console-logger`: console truncation is counted and reported through
  the next flush.
- `logging/file-logger`: the default file config requests the shared 100 MiB
  size limit.

## Impact

- **Code:** `console_logger.hpp`, `file_logger.hpp`, `iceoryx2_logger.hpp`,
  `detail/logger_core.hpp`, `detail/async_worker.hpp`, `detail/file_sink.hpp`,
  `detail/console_sink.hpp`, `file_logger_config.hpp`, and the logging tests.
- **Performance:** cold path and worker diagnostic paths only. Console gains a
  truncation flag check and a rare relaxed atomic increment; the file counter is
  touched only on scratch overflow. `startup_diagnostic()` and
  `skipped_records()` are cold snapshots; no producer instruction changes.
- **Memory:** one `std::string_view` in `LoggerCore` plus one relaxed
  `std::atomic<std::uint64_t>` in the file and console sinks. No allocation and
  no growing buffers.
- **APIs:** **BREAKING** — console `initialize()` without a config argument is
  removed; console truncation now makes the next `flush()` fail once; a default
  `FileLoggerConfig` now segments at 100 MiB instead of unlimited; a
  non-`noexcept` `on_batch_end` is treated as absent.
- **Dependencies:** none.
- **Docs:** logging article and Doxygen for the new initializer/diagnostic
  surfaces and the file default.

## Non-Goals

- `nexigen-logd` exit codes and the shard-pool live-registry overflow.
- Exposing a reason string for `flush()` failures beyond the current
  `ErrorCode`.
- Removing the `FileSink::malformed_` counter, changing file/console formats, or
  changing throughput/flush batching.
- Changing settings loading, `apply_to`, or the execution_manager mapping.
