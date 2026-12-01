# Proposal

## Why

`flush()` is already a bounded, serialized barrier, but its failure path is still
opaque:

- a second caller blocks on `flush_mutex_` without its own timeout, so a stuck
  first caller can hold it for the full 10-second budget;
- a timeout and a sink failure both return `SystemError` with no explanation;
- after a timed-out barrier the worker keeps the old active target, so a later
  request can wait for work that the abandoned caller no longer needs.

The control plane needs a bounded wait and a readable last-failure reason.

## What Changes

- Give every `flush()` caller one deadline: acquire `flush_mutex_` with
  `try_lock_until(deadline)`, then wait for the barrier only for the remaining
  budget. A caller that cannot acquire the serialization lock before the
  deadline fails without waiting for the current owner.
- Add `flush_diagnostic() const noexcept -> std::string_view` to the async
  loggers. It is empty after a successful flush and names the last failure:
  `not initialized`, `another flush is in progress`, `flush timed out`, or the
  sink error code.
- Let the worker supersede an active barrier target when a newer request arrives
  after a timeout, so the abandoned target does not block the next caller.
- Add a test-only configurable flush deadline and tests for timeout, busy,
  sink-failure and recovery diagnostics.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/multi-producer`: bounded serialization, diagnosable flush failures,
  and superseding an abandoned target.
- `logging/logger-concept`: async loggers expose the last flush failure reason.

## Impact

- **Code:** `include/nexigen/logging/detail/async_worker.hpp`,
  `detail/logger_core.hpp`, and the logging tests.
- **Performance:** cold control-plane only. The producer, worker drain and sink
  data paths are untouched; `flush()` adds one deadline computation and an
  atomic diagnostic store.
- **Memory:** one atomic failure enum and one atomic error byte in the worker;
  no allocation.
- **APIs:** additive `flush_diagnostic()`; `flush()` keeps its `Status` shape and
  `SystemError` timeout code. No new `ErrorCode`.
- **Dependencies:** none.
- **Docs:** Doxygen and the logging article's flush section.

## Non-Goals

- A new `ErrorCode::Timeout`/`Busy`.
- Per-caller diagnostic history; the accessor reports the last completed
  attempt.
- Changing sink error latching, target-bounded flush semantics, throughput or
  batch size.
- Composite/Null logger diagnostics; the accessor is part of the async logger
  surface.
