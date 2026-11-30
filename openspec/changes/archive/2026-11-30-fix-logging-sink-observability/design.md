# Design

## Context

See `proposal.md` - Why. `FileSink::on_event` currently treats a scratch
overflow as a successful skip (`file_sink.hpp:163-165`), ignores a failed
`open_current` during hour rotation (`:137-152`), and `rotate_segment()` has no
failure result (`:247-260`). `pending_write_error_` already exists for a failed
`write_all` and is reported/cleared by `flush()`.

## Goals / Non-Goals

**Goals:**

- A skipped malformed line is visible through `flush()`.
- A failed period/segment open is visible through `flush()`.
- The old descriptor remains live on a rotation open failure, preserving the
  existing open-before-close behavior.
- No records become partial JSON lines.

**Non-Goals:**

- Console EAGAIN handling.
- Write batching or a throughput benchmark.
- A new public counter; `flush()` is the surface.
- Retrying a partially written OS-level line after a hard write failure.

## Decisions

### D1: Reuse the existing pending write error

`pending_write_error_` already encodes “a delivery problem since the previous
flush”. It is a worker-owned byte, set by `write_all` failures, cleared by
`flush()`. This change sets the same byte for:

1. `format_json_line` returning 0 (scratch overflow);
2. `open_current()` failing during the hour-boundary switch;
3. `rotate_segment()` failing to open the next numbered segment.

`flush()` already does:

```cpp
bool failed = pending_write_error_ != 0U;
pending_write_error_ = 0U;
if (fd_ >= 0 && ::fsync(fd_) != 0) failed = true;
return failed ? unexpected(SystemError) : Status{};
```

so no new public API or state is needed.

### D2: A skipped line is an `on_event` failure

For `len == 0`, the record was not delivered. `on_event` sets
`pending_write_error_ = 1U` and returns `ErrorCode::SystemError`. The worker's
existing event-failure latch also records the error; both surfaces resolve to
the same `SystemError` on the next flush. `malformed_` continues to count the
skip for diagnostics.

### D3: Rotation open failures latch but still write to the old file

When `open_current()` fails during an hour switch, the old descriptor is still
valid and the line is appended there. Setting `pending_write_error_` makes the
failure visible without turning a delivered line into a false delivery error;
`on_event` returns OK. The same applies to a failed `rotate_segment()`: it
returns a bool, the old fd stays live, the line is written to the old file,
and the pending flag is set. This preserves the current “never lose a line
because rotation failed” behavior.

`rotate_segment()` becomes:

```cpp
[[nodiscard]] bool rotate_segment() noexcept;
```

returning true when the new segment is live, false when the old descriptor
remains active.

### D4: Tests exercise the fixed-scratch and rotation paths directly

`FileSink` is a detail type but its `Settings` and `on_event` are public for the
worker. A test can:

- construct a `FileSink` with a temporary base dir and `RotationSchedule::None`;
  start it; pass a `LogRecord` whose `function_name` points to a static
  multi-kilobyte string and whose rendered message is small. The escaped line
  exceeds 4096, `on_event` returns `SystemError`, and the first `flush()`
  returns `SystemError`; a second flush is OK.
- for rotation failure, start a `FileSink` with `RotationSchedule::Hourly`,
  attach the test time base, remove the base directory and replace it with a
  regular file after the initial open, then feed a record whose UTC hour jumps.
  `open_current` fails, the line still reaches the old descriptor, and the next
  `flush()` reports `SystemError`.

The exact test fixture uses the existing `file_logger_test` temp-dir helpers and
`tests/support/test_time_base.hpp`.

### D5: Scope boundary

`ConsoleSink` already latches a write failure and reports it through `flush()`;
its `EAGAIN` handling is a separate console-policy change. This change modifies
only `FileSink`.

## Risks / Trade-offs

- **A skipped line now makes `flush()` fail** -> desired: the caller can tell
  that a record was lost. A later successful line does not clear the flag until
  the flush report.
- **Rotation failure while old fd is live** -> the line is still delivered but
  `flush()` reports the rotation problem; this is an operational warning, not a
  data-loss claim.
- **No public counter** -> `malformed_` remains internal; `flush()` is the
  documented surface. A counter can be added later if dashboards need it.
- **Test function name size** -> a static buffer avoids allocation and keeps the
  record valid for the sink call.

## Migration Plan

1. Make `rotate_segment()` return a bool and latch the failure in `on_event`.
2. Latch `len == 0` and `open_current` failures.
3. Add the direct `FileSink` tests; run the file logger suite.
4. Full Debug/Release/TSan/ASan matrix, clang-format/tidy, and
   `openspec validate --strict`.

Rollback is a revert; the file format and on-disk names are unchanged.

## Open Questions

None.
