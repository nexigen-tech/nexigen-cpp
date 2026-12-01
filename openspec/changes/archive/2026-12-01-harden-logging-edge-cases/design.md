# Design

## Context

See `proposal.md` - Why. The remaining gaps are cold/diagnostic:

- `FileLogger::to_string()` and `ConsoleLogger::to_string()` do not expose the
  `startup_diagnostic()`/`skipped_records()` values that the logger API already
  provides;
- `ConsoleSink::append_sv()` and the rendered-message scratch cut at a byte
  limit, which can split a UTF-8 sequence;
- `FileSink::stop()` always calls `flush_batch()` + `fsync()`, although the
  worker has already called `sink.flush()` immediately before shutdown;
- `publish_sync()` still calls `drained.notify_all()` with no atomic waiter.

No producer-path instruction changes.

## Goals / Non-Goals

**Goals:**

- Make the diagnostic string match the available diagnostic accessors.
- Never emit a partial UTF-8 code point from a truncated console line.
- Keep the file sink durable when stopped without an explicit flush, while
  avoiding a redundant shutdown `fsync` after a successful flush.
- Remove dead synchronization.

**Non-Goals:**

- Shard-pool live-registry overflow policy.
- Flush failure reasons, flush-mutex timeout, or stale-barrier behavior.
- Throughput floors, batch-size tuning, or sink data-path changes.

## Decisions

### D1: Diagnostic strings include startup and skips

`FileLogger::to_string()` and `ConsoleLogger::to_string()` append:

```text
, skipped=<skipped_records()>
```

and, only when `startup_diagnostic()` is non-empty:

```text
, startup=<startup_diagnostic()>
```

`Iceoryx2Logger::to_string()` already has `startup=...`; it gains the same
`skipped=<n>` field (normally 0). All values come from existing cold accessors,
so the only new work is string formatting on a diagnostic call.

The field order is `writer_started` (where present), `skipped`, then `startup`,
then the closing parenthesis. Existing substring-based tests still pass.

### D2: UTF-8-safe truncation

Add to `logging/detail/fixed_text.hpp`:

```cpp
[[nodiscard]] inline std::size_t utf8_safe_prefix(std::string_view text,
                                                  std::size_t limit) noexcept;
```

It returns a prefix length `<= limit` that ends at a UTF-8 code-point boundary:

- if `limit >= text.size()`, return `text.size()`;
- otherwise start at `limit` and walk back while `text[cut]` is a continuation
  byte (`(byte & 0xC0) == 0x80`); the resulting `cut` excludes the incomplete
  sequence;
- if the buffer itself is completely filled (`limit == text.size()`), inspect the
  trailing bytes: find the last lead byte and, when fewer continuation bytes are
  present than the lead requires, trim to before that lead.

The helper is best-effort on already-invalid UTF-8; it never reads past the
provided view.

`ConsoleSink::append_sv()` uses `utf8_safe_prefix(sv, room)` and marks
`line_truncated_` when the returned length is smaller than `sv.size()`. In
`on_event()`, after `render_into()`, the written message length is normalized
with the same helper before it is appended; a trimmed rendered message counts as
truncation even if the record's flag was already set.

The console still writes the truncated prefix and increments `truncated_` once
per record; the existing next-flush error report is unchanged.

### D3: File dirty tracking removes the redundant shutdown fsync

`FileSink` gains a worker-only `bool dirty_{false}`.

- `flush_batch()` sets `dirty_ = true` after a successful write.
- `flush()` clears `dirty_` only after a successful `fsync`; a failed fsync
  leaves it set for the next attempt.
- `open_current()`/rotation clears `dirty_` after switching to the new empty
  descriptor (the old descriptor was fsynced/closed by the rotation path).
- `stop()` still calls `flush_batch()` so direct sink users cannot lose a pending
  line, then calls `fsync` only when `dirty_` is true, closes the descriptor and
  clears the flag.

Thus the worker's normal `flush()` → `stop()` shutdown performs one fsync, while
a direct `on_event()` → `stop()` without flush still drains and syncs the batch.

### D4: Remove the dead notify

`publish_sync()` keeps `sync_error.store(relaxed)` and `drained.store(release)`,
then notifies `flush_cv_` only. The `drained.notify_all()` line is removed; no
caller waits on that atomic directly.

### D5: Tests

- `fixed_text_test`: ASCII, 2/3/4-byte boundaries, limit inside a continuation
  sequence, and a filled buffer ending mid-sequence.
- `console_logger_test`: a long Cyrillic message is written with a complete
  code-point prefix, `skipped_records()` grows, and the next flush reports once.
- `file_logger_test`: direct `FileSink` `on_event()` without `flush()` followed
  by `stop()` still writes the pending line; existing flush/rotation tests stay
  green.
- Logger diagnostic tests: `to_string()` contains `skipped=` and conditional
  `startup=` for file/console/ice.
- Existing async/flush/throughput suites remain green.

## Risks / Trade-offs

- **Diagnostic string changes** -> substring-based consumers still pass; exact
  string comparisons would need updating. This is a cold diagnostic surface.
- **UTF-8 helper on invalid input** -> best-effort boundary trimming; it never
  reads beyond the view and still reports truncation.
- **Dirty flag correctness** -> flush, rotation, failed fsync and stop are the
  only transition points; tests cover stop-without-flush and existing rotation.
- **No hot-path change** -> UTF-8 scanning runs only on the worker while a
  console buffer is full; the file flag is worker-only.

## Migration Plan

1. Add the UTF-8 helper and console integration.
2. Add dirty tracking and the stop change.
3. Add diagnostic string fields.
4. Remove the dead notify, update docs/tests, run the matrix.

Rollback is a revert; no file format or public signature changes.

## Open Questions

None.
