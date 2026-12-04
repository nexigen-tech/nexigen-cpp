# nexigen::tracing — span propagation between components (fragments)

Raw material for `docs/tracing-span-propagation.md`. Audience: a library user who
wants to pass a live span (or a trace) from one component to another. All facts
anchored to headers/specs.

## The four propagation mechanisms (the article's spine)

| Mechanism | Boundary | The unit you pass | API |
|---|---|---|---|
| same-thread nesting | none (auto) | nothing | `start_span` inherits the active stack |
| cross-thread | thread/queue in one process | `SpanContext` (value) | `guard.context()` → `start_span(..., &ctx)` |
| cross-module | compile-time dependency | a `Tracer` (or `concepts::Tracer`) | accept a tracer, call `start_span` |
| cross-process | shared memory / message | `TraceHeader` + `TraceContext` | `make_trace_header` → `current_trace_context()` |

## Same-thread (active_span_stack.hpp)
- Fixed 16-frame `thread_local` stack, one per recording thread, shared by every
  provider on that thread (linkage is a property of the CODE, not the provider).
- `push` returns the index to truncate to; `truncate_to(index)` removes that frame
  AND frames above it — an explicit `end()` while children are active is
  well-defined (children's frames dropped early, later truncations clamp).
- Depth `max_span_depth = 16`; over-deep → `push` returns the sentinel and the
  span records as a **bounded root** (fresh trace id, zero parent).
- No atomics, no lock, no allocation.

## Cross-thread (span_context.hpp)
- `SpanContext{trace_id, span_id, sampled}` — trivially copyable, ≤ 24 B,
  queue-friendly; value equality (`operator<=>`).
- `ScopedSpan::context()` mints it; `Tracer::start_span(name, kind, &ctx)` consumes
  it as an explicit parent that **wins over the active stack**.
- The child pushes its OWN frame, so the worker's next same-thread span links to
  the child, not back to the origin.

## Cross-module (concepts/tracer_concept.hpp)
- `concepts::Tracer` — structural concept: `start_span(name, kind)` and
  `start_span(name, kind, parent, location)` both return a `SpanGuard`; plus
  `to_string()`. No base class, no virtual dispatch.
- `concepts::SpanGuard` — the guard surface: six `set_attribute` overloads
  (`bool`), `set_status`/`end` (`bool`), `context()` → `SpanContext`,
  `to_string()`.
- `NullTracer` — zero-instruction disabled tracer (satisfies `concepts::Tracer`);
  its `NullSpan` is trivially destructible, state-free.
- A component that "produces spans" accepts a tracer (by template constrained on
  `concepts::Tracer`, or a concrete `Tracer<SC,MT>*`) and calls `start_span`;
  linkage across components on the same thread is automatic (shared stack).
- The concrete `Tracer<SC,MT>` is non-copyable/non-movable; pass a pointer or
  reference.

## Cross-process (trace_header.hpp, detail/trace_context.hpp, span_frame.hpp)
- `TraceHeader` — 32 B pointer-free custom header on an iceoryx2 sample:
  `{trace_id, source_span_id, publish_timestamp_ns, sequence_number}`.
  `make_trace_header(seq)` fills trace_id from `current_trace_context()` and
  source_span_id from the active stack top (0 when no span open).
- `TraceContext` — `thread_local`, **persistent** (not consumed): holds
  `{trace_id, source_span_id}`; `current_trace_context()` accessor.
- Consumer: write the received header's ids into `current_trace_context()`;
  the next root span inherits them; subsequent same-thread spans keep the same
  trace (persistent).
- `NEXIGEN_TRACE_NEW_ROOT(name)` — fresh trace id, clears source_span_id.
- `SpanFrame` — 384 B pointer-free frame published by `Iceoryx2TraceSink`;
  `TraceHeader` rides as the transport custom header.

## Ids (detail/id_generator.hpp)
- xorshift64* per thread, splitmix64-seeded from `(tid << 32 | process_counter)`,
  forced odd → non-zero; generation is one register round, no lock/atomic.
- `0` reserved as unset; `cached_thread_id()` = SYS_gettid once per thread.

## Cross-references
- `tracing-guide.md` — the full module reference (types, sinks, lifecycle).
- `trace-daemon.md` — the flight-recorder daemon.
- Specs: `openspec/specs/tracing/span-context`, `trace-propagation`,
  `iceoryx2-trace-sink`, `tracer-concepts`.

## Traps to surface
1. Take `context()` from the LIVE parent (before it ends); the context is a
   value, valid to copy/queue.
2. Explicit parent wins over the active stack; empty stack → root; depth 16 →
   bounded root.
3. `TraceContext` is persistent, not consumed — same-thread spans keep the trace
   until the next receive (or `NEXIGEN_TRACE_NEW_ROOT`) overwrites it.
4. `SpanContext.sampled` is captured at start; children inherit it via `context()`.
5. String attributes > 23 B are zero-copy — a context passed across threads must
   not reference a caller's temporary (attributes are on the SPAN, not the
   context; but the point holds for the span itself).
6. `TraceHeader`/`SpanFrame` are pointer-free by design; file/function cross as
   FNV-1a hashes.
7. `Tracer` handles are non-copyable — pass by pointer/reference.
