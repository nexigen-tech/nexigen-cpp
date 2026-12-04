# Proposal

## Why

The two record deserializers have drifted apart in two ways:

- On a missing/non-array `attributes` field, `SpanFrame::read_attributes` clears the stale attribute slots (its spec requires "clears stale attribute slots"), while `SpanRecord::from_json_attributes` returns early and leaves whatever the reused destination held. Reusing a `SpanRecord` across `from_json` calls can therefore leak stale attributes under a preserved `attribute_count`.
- Numeric fields are read with two inconsistent styles: `from_json_header` reads `start_ns`/`end_ns` via `find` + `is_number_unsigned` + `get`, while every other numeric field (and `span_frame_format.cpp`) uses `core::detail::read_unsigned`.

## What Changes

- Unify the missing-array handling: `SpanRecord::from_json_attributes` and `SpanFrame::read_attributes` both clear the attribute slots only when the JSON signals an attribute reset — a present non-array `attributes` field, or a declared `attribute_count` without the array — preserving the declared count.
- Read `start_ns`/`end_ns` in `from_json_header` through `core::detail::read_unsigned`, removing the ad-hoc `find`/`is_number_unsigned` pattern.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/record-format`: the "SpanRecord deserialization delegates to substructure helpers" requirement gains the missing-array slot-clearing behavior.

## Impact

- **Code:** `src/tracing/record_format.cpp` (`from_json_attributes`, `from_json_header`), `src/tracing/span_frame_format.cpp` (`read_attributes`); a regression test in `tests/tracing/record_format_test.cpp`.
- **Performance / latency:** none — deserialization is cold-path; the slot clear is a fixed 4-iteration loop.
- **Memory allocation:** none.
- **APIs / wire formats:** none. The `read_unsigned` consolidation is byte-for-byte equivalent (`read_unsigned` checks `is_number_unsigned` and `get<uint64_t>` with an overflow guard).
