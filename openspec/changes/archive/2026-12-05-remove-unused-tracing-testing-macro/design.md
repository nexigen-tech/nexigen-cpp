# Design

## Context

`NEXIGEN_TRACING_TESTING` was introduced to gate the `mark_consumer_stopped_for_test()` seam. `refactor-tracing-test-seam` replaced that seam with `detail::TracingTestSeam` (a friend struct defined in the test TU), which no longer depends on any macro. The compile definition is now unreferenced.

## Decisions

### D1 — Delete the dead compile definition

Remove the single line from `tests/CMakeLists.txt`:

```cmake
target_compile_definitions(nexigen_tracing_tests PRIVATE NEXIGEN_TRACING_TESTING)
```

A repo-wide grep shows no live `#if defined(NEXIGEN_TRACING_TESTING)` or other reference remains (only archived OpenSpec artifacts and this definition). The build succeeds with or without the definition, so removal is a no-op beyond deleting dead configuration.

## Risks / Trade-offs

- **None.** If a future test seam needs a macro again, it can be re-added intentionally; nothing else in the tree depends on this name.
