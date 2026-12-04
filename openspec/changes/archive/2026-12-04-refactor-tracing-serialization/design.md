# Design

## Context

`TraceId` and `SpanId` are 8-byte wrappers over `std::uint64_t`; their JSON surface is fixed 16-char lowercase hex (`format_hex16` / `parse_hex16` in `record_format.cpp`). The four `to_json`/`from_json` bodies for the two types are identical except for the wrapper type. Separately, `parse_attribute_value` rejects a `String` attribute whose value exceeds `attribute_inline_text_capacity` (23 bytes) because a producer-owned zero-copy view cannot be rebound by deserialization — that rejection is currently silent.

## Goals / Non-Goals

**Goals:**

- One shared implementation for the `TraceId`/`SpanId` JSON surface, byte-for-byte unchanged.
- A cold-path, allocation-free counter that makes the over-capacity string rejection observable.

**Non-Goals:**

- No change to the JSON wire format, `SpanRecord`/`SpanFrame` layout, or the hex text shape.
- No attempt to round-trip long strings (clip or intern); the rejection stays, only its visibility changes.

## Decisions

### D1 — A single internal helper for the id JSON surface

Replace the four `TraceId`/`SpanId` `to_json`/`from_json` bodies with two internal helpers parameterized over the wrapper:

```cpp
// file-local in record_format.cpp
template <class Id>
void to_json_hex(nlohmann::json& j, std::uint64_t value) { /* format_hex16 → string */ }
template <class Id>
void from_json_hex(const nlohmann::json& j, Id& out) noexcept { /* parse_hex16 → Id{value} */ }
```

Each public ADL function becomes a one-line delegation. Output and parse semantics are unchanged (16-char padded hex, any-case 1–16 digit parse, untouched on malformed input).

**Alternative considered:** a `std::formatter`-style CRTP base for `TraceId`/`SpanId`. Rejected: overkill for two types; a file-local template keeps the public API and the header untouched.

### D2 — A process-wide relaxed drop counter

Add to `include/nexigen/tracing/detail/attribute_format.hpp` a process-wide atomic counter and accessor (mirroring the metrics `detail::change_detection_active` pattern — cold-path only, relaxed ordering):

```cpp
inline std::atomic<std::uint64_t> attribute_string_drop_count{0};
[[nodiscard]] inline std::uint64_t attribute_string_drops() noexcept {
    return attribute_string_drop_count.load(std::memory_order_relaxed);
}
```

`parse_attribute_value`'s `String` arm increments it with `fetch_add(..., std::memory_order_relaxed)` on the `text_view.size() > attribute_inline_text_capacity` branch, before returning `false`. The counter is diagnostic-only: read by tests and tooling, never on a producer path.

**Alternative considered:** return a richer parse result from `parse_attribute` (e.g. an enum distinguishing "long string" from "malformed"). Rejected: it changes the signature of a function shared with `span_frame_format.cpp` for no consumer need today; the counter is the smaller, non-breaking signal.

## Risks / Trade-offs

- **[The counter is process-global and reset only at process exit]** → Intended; it is a lifetime diagnostic total, like `DroppedStats`-style counters, read at shutdown by tests/tooling.
- **[`parse_attribute_value` is also used by `SpanFrame::from_json`]** → Both record and frame deserialization now share the same counter, which is the desired single source for "an over-capacity string attribute was dropped".
- **[A new `detail/` header gains an atomic]** → Cold-path only; matches the existing `detail/` process-static counter precedent.
