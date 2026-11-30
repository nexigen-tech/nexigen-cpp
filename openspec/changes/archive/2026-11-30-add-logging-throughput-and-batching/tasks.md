# Tasks

## 1. Worker batch boundary

- [x] 1.1 Add `AsyncWorker::call_batch_end(Sink&)` using
      `if constexpr (requires { sink.on_batch_end(); })`; call it after every
      non-empty bounded batch and after the shutdown drain.
- [x] 1.2 Document the optional hook in the consumer sink contract and keep the
      existing `on_event` failure latch unchanged.
- [x] 1.3 Add a `BatchCountingSink` test that verifies one hook call per
      non-empty batch and one after shutdown; a sink without the hook still
      compiles.

## 2. FileSink batching

- [x] 2.1 Add a pre-allocated 16 KiB `batch_buffer_` and `batch_used_` to
      `FileSink`; keep the existing 4 KiB line scratch and all buffers
      allocation-free.
- [x] 2.2 Refactor line emission to append complete lines into the batch; flush
      first when the line does not fit, when the batch is full, before
      hour/size rotation, and on `flush()`/`stop()`.
- [x] 2.3 Use `core::sink_io::write_all` (or the existing EINTR-safe loop over
      the batch) for the batch; update `bytes_written_` only on success and set
      `pending_write_error_` on failure.
- [x] 2.4 Make size checks account for `batch_used_` so a batch cannot cross
      `max_file_size_bytes`; preserve the current malformed/open/rotation
      latching.
- [x] 2.5 Add `on_batch_end()` calling `flush_batch()`.

## 3. Iceoryx2 batch coalescing

- [x] 3.1 Add `batch_first_`/`batch_dirty_` and remove per-frame `notify()` from
      `on_event`.
- [x] 3.2 Compute `dropped_delta()` only for the first successfully published
      frame in a batch; later frames carry zero. Keep the existing publish
      failure status/latch.
- [x] 3.3 Add `on_batch_end()` that notifies once when the batch had at least
      one successful send, then resets the batch state.
- [x] 3.4 Keep `flush()` a no-op and `notify()` failure best-effort.

## 4. Throughput benchmark

- [x] 4.1 Add `tests/logging/throughput_test.cpp` and register it in
      `tests/logging/main.cpp`; measure a temporary `FileLogger` end-to-end
      (emit N records, flush) and print records/s.
- [x] 4.2 Add the file to the `nexigen_logging_tests` CMake source list; enable a
      strict floor only for Release/RelWithDebInfo under
      `NEXIGEN_STRICT_LATENCY_TESTS` (or a dedicated throughput macro) and skip
      the assertion under sanitizers/Debug.
- [x] 4.3 Choose a conservative floor and document the printed benchmark;
      existing latency gates remain unchanged.

## 5. Tests

- [x] 5.1 `file_logger_test`: many records through batching produce every line
      exactly once, in per-thread order; `flush()` drains a partial batch.
- [x] 5.2 Existing file rotation/skip/error tests remain green under the batch
      path.
- [x] 5.3 `iceoryx2_logger_test` (COM): burst publish reaches subscribers; the
      first frame of a batch carries the drop delta, later frames carry zero.
- [x] 5.4 `async_worker_test`: batch hook count test and no-hook sink compile
      test.
- [x] 5.5 Throughput test prints records/s and passes its strict Release gate.

## 6. Docs and verification

- [x] 6.1 Update Doxygen on `FileSink`, `Iceoryx2Sink`, `AsyncWorker` and the
      touched test helpers.
- [x] 6.2 Update `docs/articles/logging.md` file/ice sections and the throughput
      benchmark instructions.
- [x] 6.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency/throughput gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 6.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 6.5 Run `openspec validate --strict add-logging-throughput-and-batching`.
- [x] 6.6 Run `graphify update .` after the code changes.
