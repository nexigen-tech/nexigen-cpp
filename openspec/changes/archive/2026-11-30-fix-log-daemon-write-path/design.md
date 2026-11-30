# Design

## Context

See `proposal.md` - Why. The daemon currently formats frames with
`snprintf` (`tools/nexigen-logd/main.cpp:74-82`), rotates by closing the
descriptor without flushing `Sink::used` (`:194-209`), opens the replacement
from wall-clock `Timestamp::now()` (`:100-116`), and ignores `write_all` and
`open_log_file` failures (`:223,255,265`). `max_file_size_mb` and
`max_archive_files` are parsed but unused.

The write path is cold relative to the producer: one daemon thread formats and
batches frames; no logging hot path is touched. The existing 64 KiB batch and
timer remain.

## Goals / Non-Goals

**Goals:**

- Every daemon JSONL line is valid JSON regardless of payload bytes.
- Hour and size switches flush the pending batch before changing descriptors.
- The frame's UTC hour selects the target directory.
- Size rotation and archive retention honor the config.
- Storage failures are visible and do not silently discard lines.
- The daemon spec matches the implemented `nexigen.jsonl`/`thread_id` schema.

**Non-Goals:**

- Changing `LogFrame`, the iceoryx2 transport, or the logging hot path.
- Adding per-app files, compression, or remote shipping.
- Changing the daemon's command-line interface or the batch buffer size.

## Decisions

### D1: Reuse the shared JSON writer

`format_frame` is rewritten over `core::FixedWriter` (the same escaping policy
as `logging::detail::format_json_line`):

- append literal keys and punctuation with `append_sv`;
- append `timestamp` as the already-formatted ISO8601 quoted string or `null`;
- append `mono_ns`, `thread_id` and `pid` with `append_u64`;
- append `app`, `level`, `boot` and `message` with `append_escaped`;
- append a final `'\n'`.

The function takes the caller's scratch pointer/capacity and returns 0 on
overflow or conversion failure; `append_frame` counts the skipped line and does
not write a partial record. No allocation, no locale, no `snprintf` for
untrusted text. The schema/order is `timestamp, mono_ns, boot, app, level,
thread_id, pid, message`, matching `FileSink`'s `thread_id` spelling.

### D2: Frame-UTC hour selection and safe hour switch

`Sink` gains the target hour key and the active file's byte count. The hour key
is computed from `frame.timestamp_ns + utc_offset` (or `TimeBaseClock` when
attached), never from `Timestamp::now()` at open time.

`switch_hour_if_needed`:

1. Compute the target hour key from the frame.
2. If it equals the current key and the descriptor is live, return.
3. Flush the pending batch to the old descriptor and `fsync` it; report a
   failure but continue the switch so the daemon does not wedge.
4. Close the old descriptor.
5. Create/open `<log_directory>/<YYYY-MM-DDTHH>/nexigen.jsonl` for the target
   hour (same `mkdir` + `open` logic), adopt its current size, reset the
   per-hour segment counter, and record the hour key.

If opening fails, the descriptor stays `-1`, the error is reported once, and
the next frame retries the open; the frame is counted as a storage drop rather
than written elsewhere.

### D3: Size rotation and archive retention

`max_file_size_mb` is converted to bytes once (`value * 1024 * 1024`) and
`0` disables size rotation. Before appending a rendered line:

```text
if max_bytes != 0 and bytes_in_file > 0 and bytes_in_file + line_len > max_bytes:
    flush_batch(); fsync(old_fd)
    close(old_fd)
    archive = <hour_dir>/nexigen.<n>.jsonl   // n = next free positive index
    rename(active = <hour_dir>/nexigen.jsonl, archive)
    enforce_retention(hour_dir, max_archive_files)
    open fresh <hour_dir>/nexigen.jsonl
    bytes_in_file = 0
append line
```

Retention scans the hour directory for `nexigen.<n>.jsonl`, sorts by `n`, and
deletes the oldest while the count exceeds `max_archive_files`. `0` means
unlimited (keeps every archive), avoiding destructive surprise; the config
documentation and spec state that explicitly. The active file name remains
`nexigen.jsonl`; only rotated files gain a numeric suffix. The segment counter
resets when the hour changes; if a target archive name already exists after a
restart, the index advances to the next free number rather than overwriting it.
Rotation runs only on the daemon thread, so the batch, descriptor and directory
state have a single writer.

### D4: Storage errors are visible

`Sink` gains `std::uint64_t storage_errors` and a small `last_error_path`/kind
state. Helpers:

- `write_all(int fd, const char*, size_t)` returns `bool`; a return of 0 is a
  failure (do not loop forever); `EINTR` retries; other errors store `errno`.
- `report_storage(op, path, err)` prints
  `nexigen-logd: storage: <op> <path>: <strerror>` to stderr, increments
  `storage_errors`, and suppresses repeats for the same `(op, path)` pair.
- `flush_batch`, `open_current`, `rename`, `fsync` and `close` report through
  the same helper.

The daemon keeps draining after a failure. At shutdown `flush_and_close`
reports the final failure and the process summary includes the counter; a
storage error does not turn a successful signal shutdown into a crash.

### D5: Non-object config is rejected by the tool

`parse_log_daemon_config` keeps its strict per-field behavior and its
non-object-ignore contract for the general JSON dialect. `tools/nexigen-logd`'s
`load_config` checks `j.is_object()` immediately after `parse(..., nullptr,
false)` and returns `InvalidArgument` with a `config root must be a JSON object`
diagnostic. The tool exits 1 before creating a node, subscriber, or thread.

### D6: Tests pin the write path

- `tests/logging/log_daemon_test.cpp`: publish a frame with quotes, backslash,
  newline, control byte and Cyrillic text; parse the produced line with strict
  nlohmann JSON and verify the escaped content.
- Hour switch with a non-empty batch: seed frames, force/observe a boundary,
  verify the old file contains the buffered lines and the new file starts
  cleanly.
- Size rotation: set `max_file_size_mb=1`, publish enough frames to cross it,
  verify `nexigen.jsonl` plus numbered archives and that
  `max_archive_files` deletes the oldest.
- Storage visibility: configure a log directory that cannot be created/opened,
  start the daemon, and assert the `nexigen-logd: storage:` diagnostic.
- Non-object config: run `nexigen-logd` with `[]`, assert exit 1 and the
  diagnostic before subscription creation.
- Existing SIGTERM flush test remains green.

## Risks / Trade-offs

- **Size rotation test cost** -> 1 MiB requires thousands of small frames; the
  test can use a dedicated small-frame loop or a test-only helper. The rotation
  algorithm is deterministic and runs on the daemon thread.
- **Retention scanning** -> directory scan is cold and bounded by the number of
  archives; `max_archive_files` keeps it small. A failed `unlink` is reported
  and does not abort the daemon.
- **`max_archive_files = 0`** -> interpreted as unlimited; documented in the
  config and spec. If a deployment wants no archives it should set a finite
  count; this avoids accidental deletion.
- **Write failure during switch** -> the daemon continues with the next file and
  reports the error; a permanently unwritable disk produces repeated diagnostics
  and a non-zero error counter, not silent loss.
- **Non-object config** -> a previously accepted `[]` now fails startup; this is
  intentional and matches the config contract.

## Migration Plan

1. Replace `format_frame` with the `FixedWriter` implementation; add escaping
   tests.
2. Add frame-UTC hour selection and flush-before-switch; add boundary tests.
3. Add size rotation/retention and config wiring.
4. Add storage diagnostics and non-object rejection.
5. Update `docs/articles/logging.md` and run the daemon/logging suites,
   `clang-format`/`clang-tidy`, and `openspec validate --strict`.

Rollback is a revert; on-disk files remain readable (`nexigen.jsonl` active,
`nexigen.<n>.jsonl` archives).

## Open Questions

None.
