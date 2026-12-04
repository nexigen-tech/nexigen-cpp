# Proposal

## Why

Four tracing functions sit at or above the project's cyclomatic-complexity budget (CCN 12, hard 15 — `AGENTS.md`; CI `complexity-check` enforces the hard ceiling of 15):

| Function | File | CCN |
|---|---|---|
| `Tracer::start_span` | `include/nexigen/tracing/tracer.hpp` | 15 |
| `detail::prune_dumps` | `include/nexigen/tracing/detail/trace_dump.hpp` | 14 |
| `detail::write_trace_dump` | `include/nexigen/tracing/detail/trace_dump.hpp` | 12 |
| `JsonFileTraceSink::write_record_line` | `src/tracing/sink_format.cpp` | 7 (long: 67 lines) |

None currently fail the CI gate, but three sit at or above the 12 budget and will only drift upward as behaviors accrete. This change decomposes them into small, named helpers with no observable behavior change.

## What Changes

- **`Tracer::start_span`** — extract the rate-budget block and the trace-id/parent resolution chain into inline helpers, preserving the single inline, allocation-free, lock-free hot path and the prvalue-return copy-elision contract.
- **`detail::write_trace_dump`** — extract the header build and the batched frame write into helpers.
- **`detail::prune_dumps`** — extract the filename filter and the collision-aware sort key into helpers.
- **`JsonFileTraceSink::write_record_line`** — extract the attribute-array loop (and the field groups) into file-local helpers to cut length.

No wire format, settings, or runtime behavior changes. All helpers are `inline`/file-local and `noexcept`; none add allocation, locking, or virtual dispatch.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/tracer-provider`: add a hot-path-preservation requirement and a complexity-budget requirement for `start_span`.
- `tracing/trace-daemon`: add a complexity-budget requirement for `write_trace_dump`/`prune_dumps`.
- `tracing/trace-sinks`: add a complexity-budget requirement for `write_record_line`.

## Impact

- **Code:** `include/nexigen/tracing/tracer.hpp`, `include/nexigen/tracing/detail/trace_dump.hpp`, `src/tracing/sink_format.cpp`.
- **Performance / latency:** none. Helpers are inline/file-local; `start_span` keeps its single function boundary for copy elision and its wait-free, allocation-free path (the `trace-sinks`/`tracer-provider` latency benchmarks guard this).
- **Memory allocation:** none added.
- **APIs / wire formats:** none.
