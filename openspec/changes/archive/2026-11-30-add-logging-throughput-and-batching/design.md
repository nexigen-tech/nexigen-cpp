# Design

## Context

See `proposal.md` - Why. The worker already processes bounded batches of up to
64 records, but the sink API has no batch boundary. `FileSink` writes each line
with one `::write`; `Iceoryx2Sink` notifies and scans cumulative drops per
frame. The producer hot path is already at the latency budget and must not
change.

## Goals / Non-Goals

**Goals:**

- Amortize file writes over complete JSON lines.
- Notify iceoryx2 subscribers at most once per worker batch.
- Compute ice drop delta once per batch.
- Add a measurable, gated throughput benchmark.
- Keep all existing flush, error-latching and rotation semantics.

**Non-Goals:**

- Batching console writes or EAGAIN handling.
- Changing ring/record sizing, producer latency, or drop summaries.
- Changing flush error-cell serialization or wake-up latency.
- Adding a new public logger API; the sink hook stays internal/optional.

## Decisions

### D1: Optional `on_batch_end()` hook

`AsyncWorker` gains a small helper:

```cpp
static void call_batch_end(Sink& sink) noexcept {
    if constexpr (requires { sink.on_batch_end(); }) {
        sink.on_batch_end();
    }
}
```

The normal drain calls it after a non-empty `while (n < 64 && pop)` batch, before
the `continue` that starts the next sweep. The shutdown drain calls it once
after the final `while (pop)` drain and before `publish_sync`/`stop`. A sink
without the hook compiles to no call. `on_batch_end` is `noexcept`; sinks latch
their own errors through `flush()`.

The existing event-failure latch remains unchanged: a sink that returns an error
from `on_event` still surfaces it on the next flush.

### D2: FileSink batches complete lines

`FileSink` adds a pre-allocated `batch_buffer_[16 * 1024]` and `batch_used_`.
`on_event` renders into the existing 4096-byte `line_` scratch, then:

1. If hour/size rotation is needed, flush the current batch before switching the
   descriptor.
2. If the line does not fit the remaining batch capacity, flush the batch.
3. Copy the complete line into the batch and advance `batch_used_`.
4. Keep `bytes_written_` as the on-disk byte count; size checks use
   `bytes_written_ + batch_used_ + len` so the active file ceiling is not
   exceeded by a pending batch.

`on_batch_end()`, `flush()`, `stop()` and every rotation path call
`flush_batch()`. `flush_batch()` writes the whole batch with the shared
`core::sink_io::write_all`; on success it adds `batch_used_` to
`bytes_written_`; on failure it sets `pending_write_error_` and clears the
batch. A line is never split: the line scratch is smaller than the batch buffer,
and a line that does not fit the remaining space forces a batch flush first.

The existing `malformed_`, skipped-line, rotation-open and segment-open error
latching is preserved; `flush()` still reports and clears it.

### D3: Iceoryx2 coalesces notifications and drop scans

`Iceoryx2Sink` keeps `batch_first_{true}` and `batch_dirty_{false}`:

- `on_event` no longer calls `notifier_->notify()`.
- The first successfully published frame in a batch computes
  `dropped_delta()` once and stores it in `dropped_counter_` for that frame;
  later frames in the same batch carry zero.
- A successful `send_copy` sets `batch_dirty_ = true`.
- `on_batch_end()` sends one `notify()` when `batch_dirty_` is set, then resets
  `batch_dirty_` and `batch_first_`.

A failed `send_copy` still returns `SystemError`; it does not set
`batch_dirty_`, so a batch with no successful publish does not notify. The
worker's event-failure latch surfaces the first failure through `flush()`.
`flush()` remains a no-op; the notification is a batch-boundary concern.

### D4: Throughput test and gate

Add `tests/logging/throughput_test.cpp` to the existing `nexigen_logging_tests`
target:

- create a temporary `FileLogger` with a capacity large enough for the
  measurement;
- emit `N` records (for example 100,000), then `flush()`;
- measure wall time from the first emit through the flush, print
  `throughput: file <n> records/s`;
- under `NEXIGEN_LOGGING_STRICT_LATENCY` and a Release/RelWithDebInfo
  `!NX_SANITIZER_BUILD` build, assert a conservative floor (for example
  250,000 records/s) so a regression from batching/worker changes is visible;
  Debug/ASan/TSan print only.

The test measures the end-to-end worker path (not just the producer ring), so it
captures the syscall reduction from batching. The floor is intentionally
conservative; the printed number is the useful benchmark.

### D5: Tests

- `async_worker_test`: a `BatchCountingSink` verifies `on_batch_end` is called
  once per non-empty batch and once after shutdown; a sink without the hook
  still compiles/runs.
- `file_logger_test`: many records through the batch path produce every line
  exactly once, in order; `flush()` drains a partially filled batch; existing
  rotation/skip tests remain green.
- `iceoryx2_logger_test` (COM): a burst of frames still reaches subscribers;
  the first frame of a batch carries the drop delta and later frames carry zero.
- Throughput test as above.

## Risks / Trade-offs

- **Latency of file visibility** -> a line is visible only when the batch is
  flushed (`on_batch_end` after ≤64 records or the batch threshold), not
  immediately after one `on_event`. `flush()` and shutdown drain the batch.
- **Batch buffer memory** -> 16 KiB per file logger, pre-allocated; no hot-path
  allocation.
- **Ice notification** -> subscribers are woken once per batch, not per frame;
  this is the intended throughput improvement. A subscriber that requires
  per-frame wake-ups would need a different policy.
- **Throughput floor** -> machine-dependent; the strict gate is conservative and
  only enabled in Release tests. Debug/sanitizers print numbers without failing.
- **Error semantics** -> batch write failure latches the same pending error; it
  may lose more lines at once, but the loss is reported by `flush()`.

## Migration Plan

1. Add the worker hook and a batch-counting test.
2. Add FileSink batching and run the file logger suite.
3. Coalesce ice notify/drop and run the COM suite.
4. Add the throughput test and gate.
5. Update docs and run the full matrix/clang checks.

Rollback is a revert; file format and sink API remain compatible.

## Open Questions

None.
