# Design

## Context

`nexigen::tracing` is a header-heavy, hot-path-critical module. Its records are
pinned by `static_assert` layouts (`SpanAttribute` is 48 bytes, `SpanRecord` 320
bytes / 5 cache lines, `SpanFrame` 384 bytes / 6 cache lines, all `alignas(64)`
and trivially copyable), and its producers/consumers are lock-free with
per-thread SPSC shards. The three cleanups in this change touch only cold-path
or construction-time code and never the span hot path. See proposal.md for
motivation.

Two constraints shape the approach:

1. **`TraceDaemonSession` is header-only.** `detail/trace_daemon_session.hpp`
   has no companion `.cpp`, so the UTC helper must remain in the header even
   after scoping.
2. **`SpanAttribute` is a 48-byte tagged union with a pinned offset layout.** A
   new helper must not add members or change any offset; it must be a
   non-allocating, fixed-offset copy that the compiler inlines to the same code
   as today.

## Goals / Non-Goals

**Goals:**

- Remove a stale/duplicated Doxygen block and false claims around the daemon's
  snapshot-UTC lookup, and stop exposing a single-caller helper at namespace
  scope.
- Collapse the two identical "clip a long zero-copy string attribute to its
  inline bound" implementations into one owned by `SpanAttribute`.
- Make `ConsoleTraceSink` honor its "borrowed descriptor" contract on
  move-assignment, matching its move-constructor and `stop()`.

**Non-Goals:**

- No change to any `static_assert` layout, wire format, serialization format, or
  `std::memory_order` in the module. No concurrency/atomic component is touched.
- No extraction of the larger correctness items (empty-key round-trip, divergent
  attribute-array readers, dual sequence counters, `append_padded` bound). Those
  remain separate future changes.
- No new public API.

## Decisions

### D1 — `SpanAttribute::make_inline()` as the single clipping helper

Add a public `void make_inline() noexcept` member to `SpanAttribute` in
`include/nexigen/tracing/span_record.hpp`, with the exact body currently in
`force_inline_string` / `clamp_attribute`:

```cpp
void make_inline() noexcept {
    if (type != SpanAttributeType::String || text_inline) {
        return;
    }
    const std::string_view text = text_view();
    const std::size_t take = text.size() < attribute_inline_text_capacity
                                 ? text.size() : attribute_inline_text_capacity;
    for (std::size_t i = 0; i < take; ++i) {
        value.inline_text.text[i] = text[i];
    }
    value.inline_text.length = static_cast<std::uint8_t>(take);
    text_inline = true;
}
```

Then delete `force_inline_string` from `src/tracing/span_frame_format.cpp` and
`clamp_attribute` from `include/nexigen/tracing/iceoryx2_trace_sink.hpp`, calling
`attribute.make_inline()` at the two sites.

- **Rationale**: the operation reads and mutates `SpanAttribute`'s own union and
  discriminator, so `SpanAttribute` is the natural owner; both call sites already
  hold a `SpanAttribute&`. One definition removes the risk of the two copies
  diverging (they already differ slightly in structure).
- **Alternatives considered**: a free function in `detail/json_writer.hpp` or a
  new `detail/span_attribute_io.hpp` — rejected because this is not a JSON/IO
  concern and the owner is unambiguous. Keeping the two copies — rejected: that
  is the duplication being removed.

### D2 — Scope the daemon UTC helper as a private static member

Replace the namespace-scope `resolve_snapshot_utc` free function with a private
`static` member of `TraceDaemonSession` (same body, same `noexcept`), and update
`write_snapshot` to call `TraceDaemonSession::resolve_snapshot_utc(...)`. Fix the
doc block to a single `@brief` describing the time-base lookup with no
"fallback" or "offset captured at startup" language, and align `write_snapshot`'s
`@brief`/`@note` to say UTC comes from the attached time base.

- **Rationale**: the helper is a single-caller implementation detail of the
  session, so it belongs inside the class; a private static member keeps it
  header-only (satisfying constraint 1) and removes it from the public namespace
  surface.
- **Alternatives considered**: a `static` free function in the anonymous
  namespace inside the header — rejected, since an anonymous-namespace function
  in a widely-included header yields a per-TU copy and is less discoverable than
  a private member. Moving it to a new `.cpp` — rejected: the session is
  intentionally header-only today.

### D3 — `ConsoleTraceSink` move-assignment stops closing the descriptor

Simplify `operator=(ConsoleTraceSink&&)` to the move-constructor behavior:
copy `fd_`, then set `other.fd_ = -1`, keeping the `this != &other` guard and
dropping the `if (fd_ >= 0 && fd_ != other.fd_) ::close(fd_)` branch.

- **Rationale**: the descriptor is borrowed (default stdout) and the class
  contract is that the sink never closes it. The current move-assignment is the
  only path that does, so removing it fixes a latent `close(1)`-style bug.
- **Alternatives considered**: documenting the close as intentional — rejected,
  it contradicts the class contract and the move-constructor.

## Risks / Trade-offs

- **[Behavior change on move-assign]** A `ConsoleTraceSink` that is move-assigned
  no longer closes its previous descriptor. → This is the intended fix; the
  descriptor is borrowed, so the previous fd remains open and owned by its
  original owner. A regression test asserts `fd` is untouched after
  move-assignment.
- **[`make_inline()` becomes a public member]** It widens `SpanAttribute`'s
  public surface by one method. → It is `noexcept`, non-allocating, and
  semantically "clamp this attribute to a wire-safe shape"; no layout change
  (verified by the existing `sizeof`/`offsetof` `static_assert`s, which keep
  pinning the 48-byte layout).
- **[No spec delta]** This is a pure refactor + doc + bug fix with no
  requirement change, so the change declares `skip_specs: true`. → The affected
  existing specs (`tracing/span-context`, `tracing/trace-sinks`,
  `tracing/trace-daemon`) continue to describe the unchanged behavior.

## Migration Plan

None required — this is an in-place source cleanup with no data, format, or ABI
change. Rollback is a revert of the change. Existing layouts and wire formats are
guarded by `static_assert` and remain untouched.

## Open Questions

None.
