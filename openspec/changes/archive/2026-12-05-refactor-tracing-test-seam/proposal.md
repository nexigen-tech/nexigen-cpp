# Proposal

## Why

`include/nexigen/tracing/tracer_provider.hpp` carries a test-only public method guarded by a test macro:

```cpp
#if defined(NEXIGEN_TRACING_TESTING)
    void mark_consumer_stopped_for_test() noexcept {
        consuming_.store(false, std::memory_order_release);
    }
#endif
```

It exists solely so one test (`provider_flush_consumer_stopped`) can simulate a background consumer that died without sealing, in order to exercise the `initialize()`/`flush()` liveness checks. A test-only method reaching a private atomic does not belong in a production header's public API; the production include tree should stay free of test seams.

## What Changes

- Remove the `#if defined(NEXIGEN_TRACING_TESTING)` method from `tracer_provider.hpp`.
- Add a single `friend struct detail::TracingTestSeam;` declaration (private section, beside the existing `Tracer`/`ScopedSpan` friends) so test support can reach `consuming_`.
- Define `detail::TracingTestSeam::simulate_consumer_stopped(TracerProvider&)` in the test TU (test-only), and update the one call site.

No observable behavior change: in production builds the method already did not exist, and in test builds the same liveness flag is flipped through the friend instead of a public method.

## Capabilities

### New Capabilities

(none — no observable behavior or contract changes.)

### Modified Capabilities

(none — the change is an internal code-organization refactor; `skip_specs: true`.)

## Impact

- **Code:** `include/nexigen/tracing/tracer_provider.hpp` (remove the `#if` method, add one `friend` line); `tests/tracing/tracer_provider_test.cpp` (define `detail::TracingTestSeam`, update the call site).
- **Performance / latency:** none (the method was already `#if`-gated out of production; the friend declaration has no runtime effect).
- **Memory allocation:** none.
- **APIs / wire formats:** none.
