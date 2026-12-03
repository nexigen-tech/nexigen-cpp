# Proposal

## Why

The `nexigen::tracing` module has accumulated a small set of low-risk cleanup
debt that does not affect the span hot path: a botched Doxygen comment with
stale, wrong text on the trace-daemon's snapshot-UTC helper, two verbatim copies
of the same "clip a long string attribute to its inline bound" logic, and a
`ConsoleTraceSink` move-assignment that closes a descriptor the sink does not
own. These are independent, mechanically safe fixes that tighten the code
without changing any externally observable contract, so they are worth landing
as one small, low-risk change before the larger correctness refactors.

## What Changes

- **Fix the `resolve_snapshot_utc` documentation and scope** in
  `include/nexigen/tracing/detail/trace_daemon_session.hpp`: remove the
  duplicated `@brief` and the false "falling back once per session" claim, and
  align the `write_snapshot` doc with the actual time-base lookup (there is no
  "offset captured at startup"). Move the free function out of namespace scope
  so it is private to the session rather than a public header symbol.

- **Deduplicate long-string-to-inline clipping**: extract a single
  `SpanAttribute::make_inline()` (declared in `span_record.hpp`, defined inline)
  and replace both `force_inline_string` in `src/tracing/span_frame_format.cpp`
  and `clamp_attribute` in `include/nexigen/tracing/iceoryx2_trace_sink.hpp`
  with calls to it. Behavior and produced bytes are identical.

- **Stop `ConsoleTraceSink` move-assignment from closing a borrowed
  descriptor**: remove the `::close(fd_)` in
  `include/nexigen/tracing/console_trace_sink.hpp`. The descriptor is borrowed
  (default stdout) and the sink must never close it — matching the
  move-constructor, `stop()`, and the class's documented contract.

No breaking changes: all public types, layouts (`alignas(64)` records, 48-byte
`SpanAttribute`, 384-byte `SpanFrame`), and wire/serialization formats are
unchanged.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. This change is a pure refactor plus a documentation fix and a bug fix
that brings `ConsoleTraceSink` in line with its already-documented "borrowed
descriptor" contract. No spec-level requirement changes; the change declares
`skip_specs: true`.

## Impact

- **Code**: `include/nexigen/tracing/detail/trace_daemon_session.hpp`,
  `include/nexigen/tracing/console_trace_sink.hpp`,
  `include/nexigen/tracing/iceoryx2_trace_sink.hpp`,
  `include/nexigen/tracing/span_record.hpp`,
  `src/tracing/span_frame_format.cpp`.

- **Performance / latency / allocation**: zero impact. No span start, span end,
  enqueue, or consumer drain path is touched. The extracted `make_inline()` is
  a non-allocating fixed-offset copy, inlined identically to the two functions
  it replaces (consumer-thread/cold path only). The console-sink change affects
  only move-assignment, a rare construction-time operation.

- **APIs**: no public signatures change. `resolve_snapshot_utc` is removed from
  namespace scope (it was a non-documented, single-caller internal helper).

- **Tests**: `tests/tracing/trace_daemon_test.cpp`,
  `tests/tracing/span_frame_test.cpp`, `tests/tracing/iceoryx2_trace_sink_test.cpp`,
  `tests/tracing/sinks_test.cpp` are the affected coverage; the console-sink
  move-assignment fix gains a regression check asserting the borrowed
  descriptor is not closed.
