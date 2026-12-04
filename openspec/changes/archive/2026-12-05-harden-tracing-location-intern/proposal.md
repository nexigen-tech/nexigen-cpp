# Proposal

## Why

`LocationIntern` (`src/tracing/record_format.cpp`) interns deserialized `file`/`function` strings into a fixed 64-slot table so the stored pointers stay valid for the process lifetime. When more than 64 distinct names are restored, `intern()` returns `nullptr` and the caller silently clears the location — the loss is documented as a bound but is not observable at runtime, contradicting the project's "loss must be visible" rule.

## What Changes

- Add a process-wide diagnostic counter that increments whenever `intern()` drops a location because the intern table is full, exposed through a cold-path accessor.

No behavior change to the interning itself: a full table still yields `nullptr`; only the loss becomes countable.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/record-format`: the "SpanRecord deserialization delegates to substructure helpers" requirement gains observability — an intern-table overflow SHALL be counted.

## Impact

- **Code:** `include/nexigen/tracing/detail/location_intern.hpp` (new counter + accessor); `src/tracing/record_format.cpp` (increment in `LocationIntern::intern`); a regression test in `tests/tracing/record_format_test.cpp`.
- **Performance / latency:** none on hot paths — deserialization is cold-path, and the counter is one relaxed atomic increment only on the rare overflow path.
- **Memory allocation:** none.
- **APIs / wire formats:** none.
