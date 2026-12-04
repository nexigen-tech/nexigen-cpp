# Design

## Context

Four functions carry high/long bodies. The hard CI ceiling is CCN 15 (`cmake/Complexity.cmake`), the project budget is 12 (`AGENTS.md`). Decomposing them into named helpers reduces CCN and length without changing behavior.

## Goals / Non-Goals

**Goals:**

- Bring `start_span` (15), `prune_dumps` (14), `write_trace_dump` (12) under the 12 budget, and cut `write_record_line`'s 67-line body.
- Preserve every observable contract: hot-path latency, wire/snapshot format, settings semantics.

**Non-Goals:**

- No behavior change, no new capabilities, no API change.

## Decisions

### D1 — `start_span`: extract the rate-budget block into a private inline member

The rate-budget block (steps 6) mutates provider-private state (`state(slot)`, `rate_window_ns()`, `rate_max_spans()`, per-shard `rate_limited`), so a free function cannot reach it. Extract it as a private static `inline` member of `Tracer` — which is already a `friend` of `TracerProvider` — returning a bool (drop-or-continue):

```cpp
// returns true when the span must be dropped (rate limited)
static bool consume_rate_budget(Provider& provider, std::int8_t slot, chrono::Timestamp start) noexcept;
```

`start_span` keeps its early-return guard shape; the helper removes ~5 decision points.

### D2 — `start_span`: extract trace-id/parent resolution into a pure helper

The id/parent chain (step 7) is pure — it reads only `parent`, `can_push`, the thread-local `ActiveSpanStack`, and `current_trace_context()`. Extract it as a free `detail::` inline function:

```cpp
struct ResolvedTrace { TraceId trace_id; SpanId parent_span_id; };
inline ResolvedTrace resolve_trace_parent(const SpanContext* parent, bool can_push,
                                          const ActiveSpanStack& stack) noexcept;
```

`start_span` then generates `span_id`, pushes the frame, and constructs the prvalue guard. This removes ~4 decision points and keeps the copy-elision boundary intact.

### D3 — `write_trace_dump`: extract header build and batched write

- `build_trace_dump_header(TraceDumpHeader&, const SpanRing&, std::string_view trigger_group, std::uint64_t trigger_ts_ns, bool recovery_triggered)` — the header-fill block (removes the `if (!ring.empty())` and the `trigger_group` size clamp ternary).
- `write_frame_batches(int fd, const SpanRing&)` → `core::Status` — the fixed-size batch loop (removes the while/for/if).

Both are `detail::` inline/free in `trace_dump.hpp`.

### D4 — `prune_dumps`: extract filename filter and sort key

- `is_incident_trace_name(std::string_view)` → `bool` — the `incident_trace_*.nxtr` prefix/suffix predicate (removes the `||` chain).
- `incident_trace_sort_key(std::string_view)` → `std::tuple<std::string_view, std::uint32_t, std::string_view>` — timestamp + numeric collision suffix + full-name tiebreak (removes the `key` lambda's `from_chars` branching from the caller).

The `std::sort` comparator becomes a trivial `key(lhs) < key(rhs)`, dropping the three-way lambda.

### D5 — `write_record_line`: extract the attribute loop and field groups

`write_record_line` is already CCN 7; the win is length/readability. Extract file-local (anonymous-namespace) helpers in `sink_format.cpp`:

- `append_attributes(detail::FixedWriter&, const SpanRecord&)` — the `attributes` array loop (reuses the existing `detail::append_attribute_value`).
- `append_identity_fields(detail::FixedWriter&, const SpanRecord&, std::string_view app, ...)` and `append_location_fields(...)` — the leading field groups, parameterized on the member strings the writer needs.

## Risks / Trade-offs

- **`start_span` hot path** → Mitigated by D1/D2 keeping everything `inline` and preserving the single prvalue return; guarded by the `tracer-provider` latency-benchmark scenario and the existing "Tracer hot paths remain unchanged" tests.
- **`std::tuple` sort key allocation** → `std::tuple` of three `std::string_view`/`uint32_t` is a stack value; no allocation.
- **Over-decomposition** → Each extracted helper is named and single-purpose; none is split below a meaningful unit.
