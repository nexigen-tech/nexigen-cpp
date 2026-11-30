# Proposal

## Why

The worker already drains up to 64 records per sweep, but the sinks do not
amortize their per-record costs:

- `FileSink` formats each line and performs one `::write` per record
  (`file_sink.hpp:171,287-300`). At high rates the syscall path dominates even
  though the daemon already batches 64 KiB.
- `Iceoryx2Sink` calls `notify()` after every frame (`iceoryx2_sink.hpp:168-170`)
  and recomputes `dropped_delta()` with a full `dropped().total()` scan on every
  frame (`:200-205`).
- There is no throughput benchmark or gate, so regressions in records/s and
  sink cost are invisible; only the producer latency budget is measured.

## What Changes

- Add an optional `Sink::on_batch_end() noexcept` hook. `AsyncWorker` calls it
  after every non-empty bounded batch and after the shutdown drain, using
  `if constexpr` so sinks without the hook are unchanged.
- `FileSink` gains a pre-allocated batch buffer (16 KiB). It appends complete
  JSON lines and writes on batch end, when the buffer is full, before hour/size
  rotation, and on `flush()`/`stop()`. The existing pending-write error and
  rotation diagnostics remain the failure surface.
- `Iceoryx2Sink` sends one event notification per batch instead of per frame,
  and computes `dropped_delta()` once per batch (first successfully sent frame
  carries the delta, later frames in the same batch carry zero).
- Add a throughput test/benchmark for `FileSink` (and console where practical):
  prints records/s, and under the strict Release test configuration asserts a
  conservative floor so a regression from batching or the worker loop fails CI.
- Update `file-logger`, `iceoryx2-logger` and the `multi-producer` consumer sink
  contract; document that multiple complete lines may share one write attempt.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/file-logger`: batched complete-line writes with the existing error
  and rotation semantics.
- `logging/iceoryx2-logger`: one notification per batch and one drop-delta scan
  per batch.
- `logging/multi-producer`: optional `on_batch_end()` hook in the consumer sink
  contract.

## Impact

- **Code:** `include/nexigen/logging/detail/async_worker.hpp`,
  `file_sink.hpp`, `iceoryx2_sink.hpp`, the logging tests/CMake target, and
  possibly a `benchmarks/logging` runner.
- **Performance:** file writes drop from one syscall per record to one per
  4–16 KiB batch; ice event wakeups drop from one per frame to one per batch.
  The producer hot path is untouched.
- **Memory:** `FileSink` adds a 16 KiB pre-allocated buffer; ice adds a small
  batch-delta field. Both are resident for the logger lifetime.
- **APIs:** no public logger signature changes; the sink hook is optional.
- **Dependencies:** none.
- **Docs:** file/ice sections of `docs/articles/logging.md` and the
  throughput benchmark instructions.

## Non-Goals

- Changing flush error-cell serialization or wake-up latency.
- Changing the producer latency budget, record format or ring sizing.
- Adding console write batching or EAGAIN handling.
- Changing the daemon write path.
