# Design

## Context

`LocationIntern` (`src/tracing/record_format.cpp`) is a capped first-fit intern table: 64 slots of 128 bytes, serialized by a mutex, restored locations get a stable process-static pointer. `intern()` returns `nullptr` when the text is empty/over-long or when all 64 slots are taken; `from_json_location` then assigns `nullptr`, silently dropping the location. The overflow (65th distinct name) is the named defect.

## Goals / Non-Goals

**Goals:**

- A cold-path, allocation-free counter that makes the intern-table overflow observable.

**Non-Goals:**

- Do not resize the table, spill to heap, or change what is interned. The 64-slot bound stays; only its overflow becomes countable.
- Do not touch the empty/over-long text cases (those are input validation, not the 64-slot overflow).

## Decisions

### D1 — A process-wide relaxed counter in `detail/`

Add `include/nexigen/tracing/detail/location_intern.hpp` with a counter and accessor (same pattern as `detail::attribute_string_drop_count`):

```cpp
inline std::atomic<std::uint64_t> location_drop_count{0};
[[nodiscard]] inline std::uint64_t location_drops() noexcept {
    return location_drop_count.load(std::memory_order_relaxed);
}
```

`LocationIntern::intern` increments it with `fetch_add(..., std::memory_order_relaxed)` on the `used_ >= slot_count_max` branch, just before returning `nullptr`. Diagnostic-only; read by tests and tooling, never on a producer path.

**Alternative considered:** return a richer result from `intern`/`from_json_location` to surface the drop to callers. Rejected: `from_json` is a `void` ADL contract shared by `SpanRecord`/`SpanFrame`, and the counter is the smaller, non-breaking signal (matching the long-string attribute fix).

## Risks / Trade-offs

- **[Counter is process-global and reset only at exit]** → Intended lifetime diagnostic total, like `attribute_string_drop_count`.
- **[The counter lives in a new `detail/` header while `LocationIntern` stays file-local]** → Acceptable; the counter is the only cross-TU surface needed, and `LocationIntern` has no other consumer.
