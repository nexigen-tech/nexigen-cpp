# Design

## Context

See `proposal.md` - Why. The current `flush()` path:

```text
lock flush_mutex_            // no own deadline
request seq + notify
wait flush_cv_ until drained // 10 s deadline
read sync_error
```

A second caller can block on the mutex for the first caller's full budget, and
both a timeout and a sink failure return the same `SystemError` with no
diagnostic. A timed-out caller also leaves `flush_active` on the worker.

## Goals / Non-Goals

**Goals:**

- One deadline for both mutex acquisition and barrier wait.
- A readable last-failure reason on the async loggers.
- Let a newer barrier replace an abandoned active target.
- Keep the hot path and public `Status` shape unchanged.

**Non-Goals:**

- New `ErrorCode` values or per-caller diagnostic history.
- Composite/Null diagnostics in this change.
- Changing sink error latching, target semantics, throughput or batch size.

## Decisions

### D1: Bounded serialization with one deadline

`flush_timeout` becomes a worker member (default 10 seconds) with a cold
test-only `set_flush_timeout()` setter. `flush()` computes one deadline:

```cpp
const auto deadline = steady_clock::now() + flush_timeout_;
std::unique_lock<std::timed_mutex> serial{flush_mutex_, std::defer_lock};
if (!serial.try_lock_until(deadline)) {
    set_flush_failure(FlushFailure::Busy);
    return unexpected(SystemError);
}
const auto seq = flush_.requested.fetch_add(1U, release) + 1U;
wake_idle();
std::unique_lock<std::mutex> wait_lock{flush_wait_mutex_};
if (!flush_cv_.wait_until(wait_lock, deadline, [this, seq] { ... })) {
    set_flush_failure(FlushFailure::Timeout);
    return unexpected(SystemError);
}
```

The caller that loses the serialization race spends only the remaining budget.
The `flush_status` stays `SystemError`; the reason is in the diagnostic.
`flush_mutex_` is a `std::timed_mutex`, because `try_lock_until` requires a
TimedLockable mutex; `std::mutex` only offers a non-timed `lock()`.

### D2: Last flush failure diagnostic

`AsyncWorker` gains:

```cpp
enum class FlushFailure : std::uint8_t {
    None, NotInitialized, Busy, Timeout, SinkError
};

std::atomic<FlushFailure> flush_failure_{FlushFailure::None};
std::atomic<std::uint8_t> flush_failure_code_{0}; // ErrorCode+1 for SinkError
```

`set_flush_failure()` stores the code with relaxed order and the enum with
release; `flush_diagnostic()` loads the enum with acquire and maps static text:

```text
None          -> empty
NotInitialized -> "not initialized"
Busy          -> "another flush is in progress"
Timeout       -> "flush timed out"
SinkError     -> core::to_string(the sink ErrorCode)
```

`flush()` sets `None` on success, `NotInitialized` before the worker starts,
`Busy`/`Timeout` at the two legacy escape points, and `SinkError` when the
published barrier carries a non-zero `sync_error`. The accessor is a last-attempt
snapshot, safe for a third-thread reader; it is not a per-caller history.

`LoggerCore` exposes `flush_diagnostic()` by forwarding to the worker, so
Console/File/Iceoryx2 inherit it.

### D3: Supersede an abandoned target

The worker currently accepts a new request only when `!flush_active`. Change the
acceptance to:

```cpp
if (req > drained && (!flush_active || req > active_seq)) {
    targets = producer_->capture_flush_targets();
    active_seq = req;
    flush_active = true;
}
```

Serialization means a newer request normally appears only after the previous
caller has returned. If that caller timed out while the worker still holds the
old target, the next request recaptures the current accepted positions and the
old target is abandoned. A healthy sink then reaches the new target instead of
waiting for work nobody owns.

### D4: Tests

Add a test sink whose `flush()` blocks on an atomic gate, and an
`AsyncWorker::set_flush_timeout(50ms)` hook:

- timeout: first flush times out; `flush_diagnostic()` names timeout; release the
  gate, next flush succeeds and clears it;
- busy: first caller holds the sink; a second flush returns within a bounded
  time (status `SystemError`), not after an unbounded mutex wait;
- sink failure: returning `SystemError` from the sink sets the diagnostic to
  `SystemError`; a later clean flush clears it;
- supersede: after the first timeout, a later request is accepted after the gate
  is released and completes; a second test parks the worker at a batch boundary
  with an active, undrained target, then proves a newer request recaptures the
  target and only its barrier is published (one `sink.flush()`, none for the
  abandoned one);
- logger surface: Console/File/Ice have `flush_diagnostic()` empty after a
  successful flush.

## Risks / Trade-offs

- **Shared last-attempt diagnostic** -> two concurrent callers can overwrite the
  same reason; the API documents last-attempt semantics. It avoids a per-caller
  allocation or history.
- **Busy vs timeout race** -> a second caller that reaches the deadline as the
  first releases may report either; both are the same bounded failure class.
- **Atomic diagnostic reads** -> one relaxed code byte plus release/acquire enum;
  cold path only.
- **Worker supersede** -> an abandoned target's summary/sequence is not published;
  the caller that owned it already timed out. New barriers still target their
  own accepted positions.
- **No hot-path change** -> all new work is in `flush()` and worker barrier
  acceptance.

## Migration Plan

1. Add the failure enum/accessor and bounded deadline.
2. Add worker supersede behavior.
3. Add blocking-sink tests and logger diagnostic coverage.
4. Update docs and run the full matrix.

Rollback is a revert; no persisted data or public signature changes beyond the
additive accessor.

## Open Questions

None.
