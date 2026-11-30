# Proposal

## Why

`Iceoryx2Sink::on_event` returns `SystemError` when `send_copy` rejects a frame
(`iceoryx2_sink.hpp:165-166`), but the worker ignores the returned `Status`
(`async_worker.hpp:185-188`) and `Iceoryx2Sink::flush()` always returns OK
(`iceoryx2_sink.hpp:180`). A transport failure therefore loses a frame with no
observable signal: `flush()` reports success and the logger diagnostics do not
show the loss.

This is the same failure class already closed for `ConsoleSink` (write failure
latched by `flush()`) and `FileSink` (pending write error). Iceoryx2 is the only
remaining sink where a failed write is silent.

## What Changes

- The worker SHALL inspect the `Status` returned by `sink.on_event()` for every
  drained record. The first non-OK status since the previous `flush()` is
  recorded in a worker-owned one-byte latch; the worker continues draining.
- `flush()` publishes that latched failure as `ErrorCode::SystemError` (or the
  exact sink error) through the existing flush barrier, then clears it. A
  second flush with no new failure returns OK.
- The same handling applies during the shutdown drain and the final flush.
- The generic behavior is recorded in `logging/multi-producer` “Consumer sink
  contract”; the iceoryx2 spec notes that a failed publish uses this surface,
  while a failed event `notify()` remains best-effort.
- Tests use a failing in-process sink to pin the worker contract: flush reports
  the error once, a second flush is OK, and the worker keeps draining records.
  Existing iceoryx2 tests remain green.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/multi-producer`: the consumer sink contract now requires the worker to
  observe `on_event` failures, surface the first one through the next `flush()`,
  clear it, and keep draining.
- `logging/iceoryx2-logger`: a failed publish is recorded and surfaced by the
  next flush; a failed event notify remains best-effort.

## Impact

- **Code:** `include/nexigen/logging/detail/async_worker.hpp`,
  `tests/logging/async_worker_test.cpp`, and the two capability specs.
- **Performance:** one predictable branch per drained record (the status was
  already returned); no producer hot-path work, no allocation, no new atomic.
- **Memory:** one byte in the worker's existing flush state; no other storage.
- **APIs:** `flush()` can now return a sink event error where iceoryx2 previously
  always returned OK. Signatures are unchanged.
- **Dependencies:** none.
- **Docs:** Doxygen on `AsyncWorker` and the iceoryx2 publish section of
  `docs/articles/logging.md`.
