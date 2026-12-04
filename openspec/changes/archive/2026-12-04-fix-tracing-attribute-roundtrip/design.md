# Design

## Context

`SpanAttribute` JSON deserialization (`src/tracing/record_format.cpp`,
`from_json(SpanAttribute&)`) is already "staging commit": it copies the
destination into a local `staged`, parses into it, and assigns back only on a
clean field parse. The two array readers that consume it diverge in how they
detect a clean parse:

- `from_json_attributes` (`record_format.cpp`) stages into a fresh default and
  skips an element whose `key_view().empty() && type == Int64` — a heuristic
  that cannot tell an unparsed default from a valid empty-key `Int64` attribute,
  so the latter is dropped.
- `read_attributes` (`span_frame_format.cpp`) writes `from_json` directly into
  `out.attributes[count]` with no staging and no skip, so a malformed element is
  counted as a valid attribute and a reused `SpanFrame` leaks the previous
  frame's attribute values.

Both files are cold-path serialization TUs; neither touches a span, sink
`on_event`, or consumer-drain path. No concurrency, atomics, or `alignas(64)`
layout changes are involved (the design rules about memory layout and memory
order do not apply here).

## Goals / Non-Goals

**Goals:**

- A valid `SpanAttribute` with an empty key round-trips instead of being
  silently dropped.
- A malformed attribute element is skipped in both the `SpanRecord` and
  `SpanFrame` readers, never counted as a valid attribute and never leaking a
  stale value.
- Collapse the two divergent readers onto one explicit parse-success signal.

**Non-Goals:**

- No change to `SpanAttribute::store`, key bounds, or any record/frame layout or
  `static_assert`.
- No change to the `to_json` writers or to `SpanAttribute::from_json`'s
  public all-or-nothing semantics (that requirement stays intact).
- No extraction of the broader serialization dedup (the `std::formatter`
  boilerplate and the 16-hex helper) — those remain separate future work.

## Decisions

### D1 — An explicit `bool` parse-success signal

Add an internal helper — `[[nodiscard]] bool parse_attribute(const nlohmann::json&,
SpanAttribute&) noexcept` — that is the existing `from_json(SpanAttribute&)`
staging-commit core returning whether the commit happened. The public ADL hook
`from_json(SpanAttribute&)` becomes a thin `static_cast<void>(parse_attribute(...))`.

- **Rationale**: the empty-key bug exists precisely because the readers infer
  "did it parse" from the value itself, and a default `SpanAttribute`
  (`empty key`, `Int64`, `0`) is value-identical to a legitimately-parsed
  empty-key `Int64` `0`. Only an explicit signal is unambiguous.
- **Alternatives considered**: tighten the heuristic to also compare
  `value.i64 == 0` — rejected: still drops a valid empty-key `Int64` `0`.
  Reject empty keys at `store()` — rejected: changes hot-path `store` and the
  capacity-bounds contract, and is out of scope.

### D2 — Stage + skip in both readers

Rewrite both `from_json_attributes` and `read_attributes` to:

```cpp
SpanAttribute staged{};                       // fresh, never the reused destination
if (parse_attribute(element, staged)) {       // explicit success
    force_inline_string(staged);              // frame reader only
    out.attributes[count] = staged;
    ++count;
}
```

- **Rationale**: staging into a fresh default removes the stale-value leak on a
  reused destination, and the bool removes the fragile skip heuristic. The two
  readers become structurally identical except for the frame reader's
  `force_inline_string` (which will become `make_inline()` via the
  `refactor-tracing-quick-wins` change; both orders are compatible).
- **Alternatives considered**: keep the two readers separate but add a
  file-local bool helper in each anonymous namespace — rejected: that re-creates
  the divergent-copies problem this change removes.

### D3 — Shared helper location

Declare `parse_attribute` in `include/nexigen/tracing/span_record.hpp` next to
the existing `from_json(SpanAttribute&)` declaration, with the body in
`src/tracing/record_format.cpp` (single owner). `span_frame_format.cpp` includes
the header and calls it.

- **Rationale**: `span_record.hpp` already declares the `SpanAttribute`
  `to_json`/`from_json` hooks, so a declaration there adds no new include and no
  hot-path cost (declaration only; the body stays in the cold TU).
- **Alternatives considered**: a new `detail/attribute_json.hpp` — rejected as
  needless for a single declaration that already has a natural home beside the
  ADL hooks.

## Risks / Trade-offs

- **[Public symbol surface]** `parse_attribute` becomes a namespace-scope
  function in a public header. → It is a cold-path serialization helper in the
  same category as the existing `from_json`/`to_json` hooks, non-`noexcept`-safe
  under `JSON_NOEXCEPTION=1`, and documented as internal.
- **[Behavior change on malformed input]** A JSON document whose attribute array
  contains malformed elements now stores fewer attributes (`attribute_count`
  reflects only valid ones) than before. → This is the intended fix; the new
  scenarios pin it. No valid input is affected.
- **[Interaction with `make_inline()`]** The frame reader's clip step is renamed
  by `refactor-tracing-quick-wins`; both changes touch `read_attributes`. →
  Either change can land first; the merged `read_attributes` calls
  `make_inline()` then assigns. No conflict, noted for the apply phase.

## Migration Plan

None required — cold-path deserialization correctness fix with no data, format,
or ABI change. Rollback is a revert. The affected specs are updated through
their delta files at archive time.

## Open Questions

None.
