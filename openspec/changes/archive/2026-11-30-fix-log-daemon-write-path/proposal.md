# Proposal

## Why

`nexigen-logd` is the process that turns `LogFrame`s into durable JSONL, but its
write path has four independent defects:

- `format_frame` builds the line with `snprintf` and `%.*s`, without JSON
  escaping (`tools/nexigen-logd/main.cpp:74-82`). A payload containing `"`,
  `\`, a newline or a control byte produces invalid JSONL.
- Hourly rotation closes the descriptor without flushing `Sink::used`
  (`main.cpp:194-209`). Buffered lines can move into the next hour's file or be
  lost at the boundary. The new file is opened from `Timestamp::now()` rather
  than the frame's UTC hour (`main.cpp:100-116`).
- `max_file_size_mb` and `max_archive_files` are parsed, validated and
  documented, but never read. Size rotation and archive retention are promises,
  not behavior (`log_daemon_config.hpp:33-35`).
- Open/write/rename/fsync failures are ignored: `append_frame`,
  `drain_subscriber` and `flush_and_close` discard `write_all`'s result
  (`main.cpp:223,255,265`), and `open_log_file() == -1` silently drops every
  subsequent frame. A full disk produces a healthy-looking daemon and an empty
  log.

The daemon also accepts a non-object JSON document (`[]`) as an empty config and
starts with the default service/path, while the daemon spec still describes
`LIDR.jsonl`/`"thread"` rather than the implemented `nexigen.jsonl`/
`"thread_id"`.

## What Changes

- Format daemon JSON lines with the shared `core::FixedWriter` escaping policy
  instead of `snprintf` string insertion; `app` and `message` are escaped,
  control bytes use `\u00XX`, UTF-8 passes through, and the resulting line is
  always valid JSON with `thread_id`.
- Flush and fsync the pending batch before every file/hour/size switch, and
  choose the target hour from the frame's UTC timestamp rather than wall-clock
  `now`.
- Implement size rotation: `max_file_size_mb` (0 disables size rotation)
  rotates the active `nexigen.jsonl` to `nexigen.<n>.jsonl` before a line that
  would exceed the limit. `max_archive_files` keeps the newest rotated segments
  (0 = unlimited) and deletes older ones.
- Make storage failures visible: open/write/rename/fsync errors print a
  `nexigen-logd: storage: ...` diagnostic to stderr, are counted, and do not
  silently discard subsequent frames. A zero-byte write is a failure, not an
  infinite retry.
- Reject a non-object daemon config at startup instead of running with defaults.
- Align `logging/log-daemon` with the implemented file name and schema
  (`nexigen.jsonl`, `thread_id`), and add scenarios for escaping, buffer-safe
  rotation, size retention, and storage-error visibility.
- Tests: escaped payloads (quotes, backslash, newline, control, UTF-8), hour
  rotation with a non-empty batch, size rotation and retention, unwritable
  storage diagnostic, non-object config rejection.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/log-daemon`: JSON-line escaping/schema, buffer-safe hour and size
  rotation, archive retention, storage-error visibility, and non-object config
  rejection.

## Impact

- **Code:** `tools/nexigen-logd/main.cpp`, `tests/logging/log_daemon_test.cpp`,
  and `docs/articles/logging.md`; no hot-path code or public logger API changes.
- **Performance:** none on the producer path. The daemon already batches writes;
  escaping runs per frame in the existing fixed buffer, and rotation is cold.
- **Memory:** small `Sink` fields for the current segment, byte count and error
  counter; the existing 64 KiB batch buffer is unchanged.
- **APIs:** `LogDaemonConfig` fields keep their names and types but become
  effective. The daemon now rejects a non-object config. File naming remains
  `nexigen.jsonl`; rotated files gain numbered names.
- **Dependencies:** none.
- **Docs:** `docs/articles/logging.md` daemon section and the `log-daemon`
  specification; update the existing note that says the size/archive fields are
  not read.
