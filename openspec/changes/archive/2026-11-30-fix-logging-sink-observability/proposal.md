# Proposal

## Why

`FileSink` still has three ways to damage or hide data:

- A record whose JSON line does not fit the fixed 4096-byte scratch is counted
  in `malformed_` and returned as OK (`file_sink.hpp:163-165`). `flush()` never
  reports the loss, and `malformed_` is never read (`:312`). A long template
  function name or a near-worst-case escaped message can trigger this silently.
- A period-open failure during hour rotation is ignored
  (`file_sink.hpp:137-152`): the line is written into the old period and no
  error reaches `flush()`.
- A size-segment rotation failure is swallowed by `rotate_segment()`
  (`:247-260`): the old descriptor stays live, the size limit is exceeded, and
  no diagnostic is recorded.

The same issue class was already closed for console write failures and iceoryx2
publish failures; `FileSink` is the remaining sink where a delivery problem is
not visible through `flush()`.

## What Changes

- `FileSink` records a pending write/delivery failure for a skipped malformed
  line, a failed period open during rotation, and a failed size-segment open.
  `flush()` returns `ErrorCode::SystemError` when any such failure is pending
  and clears the flag after the report.
- A malformed line that cannot be rendered into the fixed scratch returns
  `SystemError` from `on_event` (the record was not delivered) while also
  latching the pending error for `flush()`.
- Rotation failures where the old descriptor remains live (the record is still
  written) latch the error but keep the existing open-before-close behavior;
  no record is lost, but the failure is visible.
- Tests use a synthetic `LogRecord` with a deliberately long function name to
  force the scratch overflow, and a rotation test that makes the target period
  directory unopenable after the initial file is open.
- The file-logger spec states that skipped lines and rotation/open failures are
  surfaced by `flush()`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/file-logger`: strict JSON rendering now reports an unrepresentable
  line through `flush()`; rotation/open failures are observable on the same
  surface.

## Impact

- **Code:** `include/nexigen/logging/detail/file_sink.hpp`,
  `tests/logging/file_logger_test.cpp`.
- **Performance:** none on the accepted path; the checks run on the worker.
  No allocation, no new atomic.
- **Memory:** no new storage; the existing `pending_write_error_` byte and
  `malformed_` counter are reused.
- **APIs:** `FileLogger::flush()` can now return `SystemError` after a skipped
  line or a rotation open/segment failure instead of returning OK.
- **Dependencies:** none.
- **Docs:** Doxygen on `FileSink` and the flush/file sections of
  `docs/articles/logging.md`.

## Non-Goals

- Changing `ConsoleSink` EAGAIN handling.
- Batching file writes or adding a throughput benchmark.
- Adding a new public counter; `flush()` is the observability surface.
- Retrying or rewriting partially written lines after an OS write failure.
