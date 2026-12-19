# Passing spans between components

Tracing only earns its keep when the tree of spans survives the boundaries of
your code: a request that enters one module, hops to a worker thread, is
published over a bus, and is handled by another process should still come back
as *one trace* — one `TraceId` threading every span together.

`nexigen::tracing` has exactly four propagation mechanisms, one per kind of
boundary. This article walks through each with a runnable example, and ends
with the decision table and the traps. It assumes you have read
[`tracing-guide.md`](tracing-guide.md) for the object model; here the focus is
narrowly on **how a span moves from one component to the next**.

## The four boundaries

| Boundary | What you pass | Mechanism |
|---|---|---|
| same thread, same module | nothing | the active-span stack |
| another thread (same process) | a `SpanContext` value | `guard.context()` → `start_span(..., &ctx)` |
| another module (same process) | a `Tracer` (or `concepts::Tracer`) | accept a tracer, call `start_span` |
| another process | a `TraceHeader` + `TraceContext` | `make_trace_header` / `current_trace_context()` |

One invariant underlies all four: **every span that belongs to the same
causally-related work carries the same `TraceId`, and each records its parent's
`SpanId`** (zero for a root). A backend reassembles the tree from those two ids
alone, so your only job is to move them across the boundary intact.

## 1. Same thread: the active-span stack (free)

Within one thread there is nothing to pass. Starting a span pushes a frame onto
the thread's fixed 16-frame active-span stack; the next span started on that
thread inherits the top frame automatically.

```cpp
auto outer = (*tracer)->start_span("ingest", tracing::SpanKind::Server);
{
    auto inner = (*tracer)->start_span("parse", tracing::SpanKind::Internal);
    // inner.trace_id == outer.trace_id; inner.parent_span_id == outer.span_id
}
```

This is automatic precisely because linkage is a property of *the code the
thread runs*, not of the provider recording it — the stack is shared by every
tracer on the thread. Two consequences matter when you hand work off:

* **The stack is depth-bounded at 16.** A span started beyond that depth records
  as a **bounded root** — a fresh trace id and a zero parent — so a runaway
  recursion cannot grow the frame store, but it also *breaks* the trace at that
  point. Keep nesting shallow, or pass an explicit parent (§2).
* **Ending a parent while children are still live is well-defined.** A span
  remembers the index its frame was pushed at; ending truncates the stack to
  that index, discarding the frame and anything above it. An explicit `end()`
  while children are active therefore just drops their frames early.

## 2. Another thread: the `SpanContext` handoff

The unit of cross-thread propagation is `SpanContext` — `{trace_id, span_id,
sampled}`, trivially copyable and at most 24 bytes, so it fits a bounded queue
between threads.

The pattern is three steps. **Capture** the context from the *live* parent,
**transport** it however you like, **link** the child with it as the explicit
parent.

```cpp
// The producer thread.
auto parent = (*tracer)->start_span("dispatch", tracing::SpanKind::Producer);
const tracing::SpanContext ctx = parent.context();   // capture BEFORE parent ends

runtime::SpscRingBuffer<tracing::SpanContext, 4> handoff{};
handoff.try_push(ctx);                               // any bounded queue works

// The consumer thread.
tracing::SpanContext received{};
while (!handoff.try_pop(received)) { /* spin / wait */ }

auto child = (*tracer)->start_span("handle", tracing::SpanKind::Consumer, &received);
// child.trace_id == ctx.trace_id; child.parent_span_id == ctx.span_id
```

Three details:

* **The explicit parent wins over the active stack.** If the consumer thread
  already had an active span, `&received` overrides it — the child links to the
  *origin* span, not the thread's current one.
* **The child pushes its own frame.** So the consumer's *next* same-thread span
  links to the child, not back to the origin thread. Causality flows forward,
  exactly once.
* **`sampled` rides along.** `context()` captures the sampling decision made at
  the parent's start, so a child knows whether it was sampled in.

The full runnable form is
[`../examples/tracing/ex_nested_and_cross_thread_spans.cpp`](../examples/tracing/ex_nested_and_cross_thread_spans.cpp),
which hands a live root's context to a worker and verifies the parent-child
edge on drain.

## 3. Another module: accept a `Tracer`

When the boundary is *compile-time* — one library calling into another — you do
not pass a span, you pass the **factory** that starts spans: a `Tracer`.

`nexigen::tracing` defines `concepts::Tracer`, a structural C++23 concept, so a
component can accept "anything that starts spans" without hard-coding the
`TracerProvider<ShardCapacity, MaxThreads>` template parameters (and without a
base class or virtual call):

```cpp
// concepts::Tracer requires:
//   start_span(name, kind)                        -> SpanGuard
//   start_span(name, kind, parent, location)      -> SpanGuard
//   to_string()                                   -> std::string
```

A span-producing component is then a template constrained on that concept:

```cpp
#include <nexigen/tracing/concepts/tracer_concept.hpp>
#include <nexigen/tracing/span_kind.hpp>

namespace mylib {

template <nexigen::tracing::concepts::Tracer T>
int run_batch(T& tracer, int n) {
    auto batch = tracer.start_span("run-batch", nexigen::tracing::SpanKind::Internal);
    batch.set_attribute("items", n);
    for (int i = 0; i < n; ++i) {
        auto item = tracer.start_span("item", nexigen::tracing::SpanKind::Internal);
        // ... nested automatically because run_batch's span is active ...
    }
    return n;
}

} // namespace mylib
```

The caller supplies the concrete tracer:

```cpp
mylib::run_batch(*tracer, 128);   // *tracer is a Tracer<1024, 32>*
```

Because the active-span stack is shared per thread, spans started inside
`run_batch` nest under the caller's active span automatically — the component
did not need to know who its parent is. The component only ever calls
`start_span`; linkage is the caller's ambient state.

**Compile it away.** To let a caller disable tracing entirely (and pay zero
instructions), have the component be generic and pass `NullTracer`:

```cpp
#include <nexigen/tracing/concepts/tracer_concept.hpp>
using Tracer = nexigen::tracing::NullTracer;   // or the real Tracer<SC,MT>*
Tracer tracer{};
mylib::run_batch(tracer, 128);                 // every start_span is a no-op
```

`NullTracer` satisfies `concepts::Tracer`; its guard is trivially destructible
and state-free, so under optimization a disabled span costs nothing. The
concrete `Tracer<SC,MT>` is non-copyable and non-movable — pass it by pointer or
reference (or `std::reference_wrapper`), never by value.

## 4. Another process: `TraceHeader` and `TraceContext`

Across a message bus, the span travels as two small pointer-free values:

* **`TraceHeader`** (32 bytes) — the custom header a publisher attaches to an
  outgoing sample: `{trace_id, source_span_id, publish_timestamp_ns,
  sequence_number}`. Build it with `make_trace_header(seq)`, which reads the
  thread's current trace and the active span's id.
* **`TraceContext`** (`thread_local`) — the receiver's side: the trace and
  source-span id extracted from the last received message. It is *persistent*,
  not consumed: every subsequent span on that thread keeps the same trace until
  the next receive overwrites it.

```cpp
// Publisher side.
auto span = (*tracer)->start_span("emit", tracing::SpanKind::Producer);
const tracing::TraceHeader header = tracing::make_trace_header(seq);
// send payload + header over the transport

// Subscriber side (per received message).
const tracing::TraceHeader& h = /* received header */;
auto& ctx = tracing::current_trace_context();
ctx.trace_id = h.trace_id;
ctx.source_span_id = h.source_span_id;

auto process = (*tracer)->start_span("process", tracing::SpanKind::Consumer);
// process.trace_id == h.trace_id; process.parent_span_id == h.source_span_id
```

The first local span after extraction links to the incoming trace; because the
context is persistent, its children and siblings keep the same trace id. When a
data source begins a genuinely new unit of work, start it fresh:

```cpp
NEXIGEN_TRACE_NEW_ROOT("CameraCapture");
```

`NEXIGEN_TRACE_NEW_ROOT` generates a new trace id into the thread's context and
clears the source span, so the next span (and the next published header) start a
new trace.

The wire record is [`SpanFrame`](trace-daemon.md) (384 bytes, pointer-free —
source file/function cross as FNV-1a hashes); `TraceHeader` rides on top as the
transport custom header. The concrete types and the iceoryx2 plumbing live in
`nexigen_tracing_com` / `nexigen_traced`; see [`trace-daemon.md`](trace-daemon.md)
for the collector side.

## 5. Choosing the mechanism

| You are crossing… | Use | Key API |
|---|---|---|
| nothing (same thread) | the active stack | `start_span` |
| a thread boundary | a `SpanContext` | `guard.context()`, `start_span(..., &ctx)` |
| a library boundary | a `Tracer` / `concepts::Tracer` | accept it, call `start_span` |
| a process boundary | a `TraceHeader` + `TraceContext` | `make_trace_header`, `current_trace_context()` |

A single request can use all four in sequence — start a root in module A, hand
its context to a worker, publish a `TraceHeader`, and have module B on the other
process open its first span against `current_trace_context()`. The `TraceId`
never changes; only the mechanism that carries it does.

## 6. The traps

1. **Capture `context()` from a live span** — before it ends; the value is then
   safe to copy and queue.
2. **Explicit parent wins.** If you meant to nest under the current thread's
   span, pass `nullptr`; if you meant to link elsewhere, pass the context.
3. **Depth 16 breaks the trace.** Over-deep spans become bounded roots with a
   fresh trace id — keep nesting shallow or link explicitly.
4. **`TraceContext` is persistent.** Same-thread spans keep the received trace
   until the next receive or `NEXIGEN_TRACE_NEW_ROOT` — do not assume a "fresh"
   span is a root.
5. **`sampled` travels with `SpanContext`**, so a child inherits the parent's
   decision; there is no per-component sampling to configure.
6. **Pointers stay pointer-free on the wire.** `TraceHeader` and `SpanFrame`
   carry ids and hashes, never addresses; anything pointer-shaped must be
   inlined or hashed before crossing.
7. **`Tracer` handles are non-copyable** — pass them by pointer/reference, and
   keep the provider alive longer than every component that holds one.

## Where to go next

* [`tracing-guide.md`](tracing-guide.md) — the full module reference.
* [`trace-daemon.md`](trace-daemon.md) — the collector that reassembles
  cross-process trees.
* `openspec/specs/tracing/{span-context,trace-propagation,tracer-concepts}.md` —
  the normative contract for each mechanism.
* `../examples/tracing/ex_nested_and_cross_thread_spans.cpp` — the runnable
  cross-thread handoff.
