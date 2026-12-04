# Design

## Context

`TracerProvider` exposes `mark_consumer_stopped_for_test()` under `#if defined(NEXIGEN_TRACING_TESTING)` to let `provider_flush_consumer_stopped` simulate a consumer death. The test needs to reach the private `std::atomic<bool> consuming_`, which no public API can write (the only legitimate paths are `quiesce()`/destructor, both of which seal or tear down the provider).

## Goals / Non-Goals

**Goals:**

- Keep `tracer_provider.hpp`'s public API free of test-only methods.
- Preserve the test's ability to flip `consuming_` to `false` on a live, unsealed provider.

**Non-Goals:**

- No change to `initialize()`/`flush()` liveness semantics.
- No new public API; no change to `consuming_`'s meaning.

## Decisions

### D1 — Replace the method with a `friend` declaration

Remove the `#if defined(NEXIGEN_TRACING_TESTING)` block and add, beside the existing friends:

```cpp
friend class Tracer<ShardCapacity, MaxThreads>;
friend class ScopedSpan<ShardCapacity, MaxThreads>;
friend struct detail::TracingTestSeam; // test-only access to consumer liveness
```

The friend declaration forward-declares `nexigen::tracing::detail::TracingTestSeam`, which is never instantiated in production builds; it has no runtime or ABI effect.

### D2 — Define the seam in the test TU

`detail::TracingTestSeam` is a test-only struct defined in `tracer_provider_test.cpp`:

```cpp
namespace nexigen::tracing::detail {
struct TracingTestSeam {
    template <std::size_t SC, std::size_t MT>
    static void simulate_consumer_stopped(TracerProvider<SC, MT>& provider) noexcept {
        provider.consuming_.store(false, std::memory_order_release);
    }
};
} // namespace nexigen::tracing::detail
```

Because `TracingTestSeam` is a friend of every `TracerProvider` instantiation, its static member can write `consuming_`. It lives in the test translation unit (and the `NEXIGEN_TRACING_TESTING` macro is no longer needed for this seam).

### D3 — Update the call site

`provider->mark_consumer_stopped_for_test();` becomes
`tracing::detail::TracingTestSeam::simulate_consumer_stopped(*provider);`.

## Risks / Trade-offs

- **A `friend` referencing a test-only type in a production header** → Accepted: it is a single declaration, not a method body, and it documents the test boundary. This matches the project's existing friend-based access (`Tracer`, `ScopedSpan`) and is strictly smaller than the current `#if` method.
- **`NEXIGEN_TRACING_TESTING` becomes unused** → The macro is still defined in `tests/CMakeLists.txt`; this change only stops the one tracing seam from depending on it. (Left as-is; removing the macro itself is out of scope.)
