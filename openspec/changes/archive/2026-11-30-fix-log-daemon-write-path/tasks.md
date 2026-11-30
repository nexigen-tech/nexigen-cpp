# Tasks

## 1. JSON line writer

- [x] 1.1 Replace `format_frame`'s `snprintf` string insertion with
      `core::FixedWriter`: append the fixed schema and escaped `app`/`level`/
      `boot`/`message`, keep `timestamp` quoted-or-null, emit `thread_id`, and
      return 0 on overflow/conversion failure.
- [x] 1.2 Count and skip a frame whose line does not fit the scratch buffer;
      never write a partial line.
- [x] 1.3 Update the daemon Doxygen for the schema, escaping policy and the
      `nexigen.jsonl`/`nexigen.<n>.jsonl` naming.

## 2. Hour rotation and batch safety

- [x] 2.1 Compute the target hour from the frame's UTC timestamp (or
      `TimeBaseClock` when attached), not from wall-clock `Timestamp::now()`.
- [x] 2.2 Before an hour switch, flush the pending batch and `fsync` the old
      descriptor; then close it and open the new hour file.
- [x] 2.3 Keep the descriptor `-1` on open failure, report once, retry on the
      next frame, and count the dropped frame as a storage drop.
- [x] 2.4 At shutdown, flush and `fsync` the pending batch before closing.

## 3. Size rotation and archives

- [x] 3.1 Convert `max_file_size_mb` to bytes once; `0` disables size
      rotation.
- [x] 3.2 Before appending a line that would exceed the active file limit,
      flush/fsync, close, rename `nexigen.jsonl` to `nexigen.<n>.jsonl`, and
      open a fresh active file.
- [x] 3.3 Reset the per-hour segment counter on hour change and advance past
      any pre-existing archive name after a restart.
- [x] 3.4 Enforce `max_archive_files`: scan the hour directory, keep the newest
      numbered archives, delete older ones; document `0` as unlimited.

## 4. Storage diagnostics

- [x] 4.1 Make `write_all` return failure on a zero-byte write and preserve the
      errno for the diagnostic; keep `EINTR` retries.
- [x] 4.2 Add `Sink::storage_errors` and a `report_storage(op, path, errno)`
      helper that prints `nexigen-logd: storage: ...` to stderr and suppresses
      repeats for the same `(op, path)` pair.
- [x] 4.3 Route open, write, rename, `fsync` and close failures through the
      helper; keep draining after a failure and include the counter in the
      shutdown summary.

## 5. Config and spec alignment

- [x] 5.1 Reject a non-object daemon config in `tools/nexigen-logd` before
      creating a node, subscriber or thread; print a visible diagnostic.
- [x] 5.2 Use `max_file_size_mb` and `max_archive_files` in the write path;
      keep the parsed field names and JSON round-trip unchanged.
- [x] 5.3 Update the `log-daemon` spec (or rely on the delta in this change)
      and `docs/articles/logging.md` to remove the “fields are not read”
      caveat, document `nexigen.jsonl`/`nexigen.<n>.jsonl`, `thread_id`, the
      frame-UTC hour and `max_archive_files = 0` as unlimited.

## 6. Tests

- [x] 6.1 Payload escaping: quotes, backslash, newline, `\t`, control byte and
      UTF-8; read the daemon-written line and parse it with strict nlohmann
      JSON.
- [x] 6.2 Hour rotation with a non-empty batch: buffered lines stay in the old
      hour file; the new file starts cleanly; a delayed frame follows its own
      UTC hour.
- [x] 6.3 Size rotation and retention: cross `max_file_size_mb=1`, verify
      numbered archives and that `max_archive_files` deletes the oldest.
- [x] 6.4 Storage failure: an uncreatable/unopenable output path produces the
      `nexigen-logd: storage:` diagnostic and the daemon does not crash.
- [x] 6.5 Non-object config `[]` exits 1 with the root-object diagnostic before
      subscription creation.
- [x] 6.6 Keep the existing SIGTERM flush and valid-config e2e tests green.

## 7. Verification and docs

- [x] 7.1 Update Doxygen in every touched tool/header and the daemon section of
      `docs/articles/logging.md`.
- [x] 7.2 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
      (`-DNEXIGEN_ENABLE_ASAN=ON`); include the daemon tests.
- [x] 7.3 Run `clang-format` and `clang-tidy` on the changed tool and tests.
- [x] 7.4 Run `openspec validate --strict fix-log-daemon-write-path`.
- [x] 7.5 Run `graphify update .` after the code changes.
