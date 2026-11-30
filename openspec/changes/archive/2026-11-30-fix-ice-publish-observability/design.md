# Design

## Context

See `proposal.md` - Why. `Iceoryx2Sink::on_event` already returns
`SystemError` when `send_copy` fails (`iceoryx2_sink.hpp:165-166`). The worker
discards that status (`async_worker.hpp:185-188`) and `Iceoryx2Sink::flush()`
is a no-op, so the only observable surface is a successful `flush()`.

Console and file sinks already latch their own write error and surface it from
`flush()`; the worker should get the same result from any sink's `on_event`
status instead of requiring another per-sink flag.

## Goals / Non-Goals

**Goals:**

- Surface the first `on_event` failure since the previous flush.
- Report it exactly once, then clear it.
- Keep draining after a failed event.
- Cover the shutdown drain and final flush.
- Keep file/console behavior unchanged.

**Non-Goals:**

- Retrying failed frames.
- Counting every failed frame in a new public counter.
- Treating `notify()` failure as a log failure.
- Fixing the concurrent-flush error-cell race (separate issue).
- Batching or coalescing ice notifications.

## Decisions

### D1: The worker owns one pending event error

`AsyncWorker` gains a worker-owned, non-atomic byte:

```cpp
std::uint8_t pending_event_error_{0}; // ErrorCode + 1; 0 == none
```

`run_loop` changes the drain call from

```cpp
sink.on_event(rec);
```

to

```cpp
const core::Status event = sink.on_event(rec);
if (!event && pending_event_error_ == 0) {
    pending_event_error_ =
        static_cast<std::uint8_t>(static_cast<std::uint8_t>(event.error()) + 1U);
}
```

Only the first failure is kept; later events do not replace it. The worker
continues the batch and the next sweep. The shutdown drain uses the same
helper, so a final failing event is still reported.

A plain byte is sufficient because only the worker thread touches it. There is
no new atomic and no producer-path work; `on_event` already returns a `Status`.

### D2: `publish_sync` combines the event latch with the sink flush

`publish_sync(seq)` runs on the worker thread:

```cpp
std::uint8_t error = pending_event_error_;
pending_event_error_ = 0U;

const core::Status sync = sink.flush();
if (!sync && error == 0U) {
    error = static_cast<std::uint8_t>(static_cast<std::uint8_t>(sync.error()) + 1U);
}
flush_.sync_error.store(error, std::memory_order_relaxed);
flush_.drained.store(seq, std::memory_order_release);
```

The earlier event failure wins over a later flush failure. A waiter that
acquire-loads `drained >= seq` then reads the encoded error through the
existing `flush()` path. The next flush sees a zero latch unless a new failure
occurred. No public API changes.

### D3: Iceoryx2 needs no sink change

`Iceoryx2Sink::on_event` already returns `SystemError` on a failed
`send_copy`; `Iceoryx2Sink::flush()` stays a no-op. The worker-level latch turns
the existing status into the documented flush result. A failed `notify()` is
still ignored, as the specification says it is best-effort.

### D4: Test with a failing in-process sink

`tests/logging/async_worker_test.cpp` gains a small `FailingSink` that satisfies
`RecordSink`:

- configurable `fail_events` flag;
- counts delivered events;
- `flush()` always OK;
- `on_event()` returns `SystemError` when the flag is set, otherwise OK.

The test starts an `AsyncWorker<Producer, FailingSink>`, emits a record with
`fail_events=true`, and asserts:

1. the first `flush()` returns `ErrorCode::SystemError`;
2. a second `flush()` returns OK (the report was cleared);
3. later records are still delivered after the failed event;
4. a fresh failure after the clear is reported again.

This pins the worker contract without requiring a live iceoryx2 transport
failure; the ice `on_event` failure return is already exercised by its normal
compile path.

### D5: Existing flush semantics remain

`flush()` still waits for the drain barrier and returns the last published
error. The existing `sync_error` byte remains the single publication point; this
change does not alter its concurrency behavior or the 200 µs polling loop.

## Risks / Trade-offs

- **File/console double reporting** -> their `on_event` already returns errors
  and latches the same failure internally; the worker's first-failure rule
  returns the same code, so the caller sees one error, not a new failure mode.
- **A custom sink returns an error but still writes** -> the next flush reports
  it; the sink contract says a non-OK `on_event` means the record was not
  reliably delivered.
- **No public counter** -> the flush barrier is the documented observability
  surface; a counter can be added later if dashboards need it.
- **Failed event in a batch** -> only the first error is reported; later
  failures before the next flush are still counted as dropped by the sink or
  simply coalesced, consistent with the one-error-per-flush contract.

## Migration Plan

1. Add the pending byte and the `on_event` status check in the normal and
   shutdown drains.
2. Update `publish_sync` and the Doxygen.
3. Add the `FailingSink` test and suite registration.
4. Run the logging suite, full Debug/Release/TSan/ASan matrix, clang-format/tidy,
   and `openspec validate --strict`.

Rollback is a revert; the flush status behavior returns to always-OK only for
iceoryx2 failures.

## Open Questions

None.
