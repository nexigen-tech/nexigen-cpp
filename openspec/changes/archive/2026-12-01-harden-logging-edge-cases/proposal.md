# Proposal

## Why

The main logging paths are complete, but a few cold/diagnostic edges remain:

- `FileLogger::to_string()` and `ConsoleLogger::to_string()` omit the new
  `startup_diagnostic()` and `skipped_records()` snapshots, while
  `Iceoryx2Logger` includes startup text;
- `ConsoleSink` truncates strings at a raw byte boundary, which can split a
  UTF-8 code point in a truncated console line;
- `FileSink::stop()` flushes the batch and calls `fsync` even though the worker
  already called `flush()` immediately before shutdown;
- `publish_sync()` calls `drained.notify_all()` although the drained counter no
  longer has atomic waiters.

These are diagnostic/edge-case issues, not hot-path correctness problems.

## What Changes

- Add `startup=<text>` (when non-empty) and `skipped=<count>` to the
  `FileLogger`, `ConsoleLogger` and `Iceoryx2Logger` diagnostic strings.
- Add a UTF-8-safe prefix helper and use it for the console message scratch and
  line appenders, so truncation never cuts a multi-byte code point.
- Track whether the file sink has unsynced bytes; `stop()` drains the batch and
  calls `fsync` only when the descriptor is dirty, removing the redundant
  shutdown `fsync` after `flush()`.
- Remove the unused `drained.notify_all()`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/logger-concept`: async logger diagnostic strings expose startup and
  skipped-record snapshots.
- `logging/console-logger`: console truncation preserves UTF-8 code-point
  boundaries.

## Impact

- **Code:** `logger_core.hpp`/three loggers, `console_sink.hpp`,
  `fixed_text.hpp`, `file_sink.hpp`, `async_worker.hpp`, and logging tests.
- **Performance:** no producer-path change. Console truncation adds a short
  boundary scan only when a buffer fills; file shutdown may skip one `fsync`;
  the removed notify is dead code.
- **Memory/allocation:** none; the UTF-8 helper is inline and operates on the
  existing scratch, and the file dirty flag is one `bool`.
- **APIs:** diagnostic-string text changes; no signature or data-format change.
- **Dependencies:** none.
- **Docs:** logging article and touched Doxygen.

## Non-Goals

- Shard-pool live-registry overflow policy.
- A reason string for `flush()` failures, flush mutex timeouts, or stale-barrier
  behavior.
- Batch-size tuning, throughput floors, or sink data-path changes.
