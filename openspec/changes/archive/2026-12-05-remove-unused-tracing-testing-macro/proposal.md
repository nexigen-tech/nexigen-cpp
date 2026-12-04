# Proposal

## Why

`refactor-tracing-test-seam` removed the only consumer of the `NEXIGEN_TRACING_TESTING` macro (`mark_consumer_stopped_for_test()`), but left the compile definition in place as an explicitly deferred follow-up. The macro is now dead: the only remaining live reference is its own definition in `tests/CMakeLists.txt`.

## What Changes

- Remove `target_compile_definitions(nexigen_tracing_tests PRIVATE NEXIGEN_TRACING_TESTING)` from `tests/CMakeLists.txt`.

No observable behavior change: nothing references the macro at compile time or run time.

## Capabilities

### New Capabilities

(none — no observable behavior or contract changes.)

### Modified Capabilities

(none — dead-macro cleanup; `skip_specs: true`.)

## Impact

- **Code:** `tests/CMakeLists.txt` (one line removed).
- **Performance / latency / memory:** none.
- **APIs / wire formats:** none.
