# Proposal

## Why

Two serialization defects in `src/tracing/record_format.cpp`:

- `to_json`/`from_json` for `TraceId` and `SpanId` are four near-identical functions differing only in the wrapped type (`record_format.cpp:149-181`) — the classic copy-paste drift risk.
- A string-valued `SpanAttribute` longer than the 23-byte inline capacity is rejected by `from_json` silently: the loss is specified ("rejected whole") but not observable at runtime. Deserializing a `SpanRecord`/`SpanFrame` whose JSON carries such an attribute drops it with no signal.

## What Changes

- Collapse the four `TraceId`/`SpanId` JSON helpers into one shared implementation.
- Make the long-string drop visible: a process-wide diagnostic counter increments whenever deserialization rejects an over-capacity string attribute, exposed through a cold-path accessor.

No JSON output changes; no wire-format or record-layout changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/record-format`: the "SpanAttribute deserialization is all-or-nothing" requirement gains observability — an over-capacity string rejection SHALL be counted.

## Impact

- **Code:** `src/tracing/record_format.cpp`; the shared counter/accessor in `include/nexigen/tracing/detail/attribute_format.hpp`; a regression test in `tests/tracing/record_format_test.cpp`.
- **Performance / latency:** none on hot paths — deserialization is cold-path (tests/tools/daemon), and the counter is a single relaxed atomic increment only on the rare rejection path.
- **Memory allocation:** none.
- **APIs / wire formats:** none.
