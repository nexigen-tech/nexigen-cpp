# Design

## Context

`SpanRecord::from_json` (`src/tracing/record_format.cpp`) delegates to `from_json_header` (scalar + timing fields) and `from_json_attributes` (the attribute array). `SpanFrame::from_json` (`src/tracing/span_frame_format.cpp`) has the equivalent helpers. The two diverged: `read_attributes` clears stale slots on a missing array, while `from_json_attributes` returns early; and `from_json_header` reads `start_ns`/`end_ns` with an ad-hoc `find`/`is_number_unsigned` pattern that `read_span_numbers` expresses as `core::detail::read_unsigned`.

## Goals / Non-Goals

**Goals:**

- One behavior for a missing/non-array `attributes` field across both record types: clear the slots, preserve the declared count — but only when the JSON signals an attribute reset.
- One numeric-parsing style via `core::detail::read_unsigned`.

**Non-Goals:**

- No change to the wire format, the record layouts, or any hot path.
- No change to what counts as a valid attribute; only the reset-signal handling and the numeric-read style change.

## Decisions

### D1 — Clear slots only on a declared reset, in both record types

`SpanFrame`'s spec ("declares `attribute_count` but omits `attributes` or supplies a non-array") is narrower than its implementation (which clears on *any* absent `attributes`). Unify both helpers onto the spec's condition: clear the slots when the `attributes` field is a present non-array, or when `attribute_count` is declared while `attributes` is absent.

```cpp
if (attributes == j.end() || !attributes->is_array()) {
    const bool present_non_array = attributes != j.end();
    std::uint64_t count = 0U;
    const bool declares_count = core::detail::read_unsigned(j, "attribute_count", count);
    if (present_non_array || declares_count) {
        for (auto& attribute : out.attributes) {
            attribute = SpanAttribute{};
        }
    }
    return;
}
```

This is applied to both `SpanRecord::from_json_attributes` and `SpanFrame::read_attributes`. It fixes the stale-slot leak for the reuse case that declares a count, while leaving a bare object (no `attribute_count`, no `attributes`) untouched — preserving `span-context`'s "Hostile JSON leaves the record unchanged" contract.

**Alternative considered:** clear on *any* absent `attributes` (the old SpanFrame implementation). Rejected: it mutates a record for JSON that carries no attribute signal, breaking the hostile-JSON contract and conflicting with the SpanFrame spec.

### D2 — Read timing fields through `read_unsigned`

Replace the `find`/`is_number_unsigned`/`get` blocks for `start_ns`/`end_ns` with `core::detail::read_unsigned` into a local `std::uint64_t`, then wrap into `chrono::Timestamp`. `read_unsigned` is byte-for-byte equivalent here: it checks `is_number_unsigned()`, reads `get<std::uint64_t>()`, and applies an overflow guard that is a no-op for `uint64_t`.

## Risks / Trade-offs

- **[Clearing slots on an absent array mutates the destination for a missing field]** → Intended; it is the documented SpanFrame behavior and the fix for the stale-slot leak. The new scenario pins it.
- **[`read_unsigned` vs `is_number_unsigned` equivalence]** → Verified: `read_unsigned` delegates to `to_unsigned`, which performs the same `is_number_unsigned()` check plus an overflow guard (`raw > T::max`) that is vacuous for `std::uint64_t`.
