# Tasks

## 1. Remove the test method from the production header

- [x] 1.1 Remove the `#if defined(NEXIGEN_TRACING_TESTING)` `mark_consumer_stopped_for_test` block from `include/nexigen/tracing/tracer_provider.hpp` and add `friend struct detail::TracingTestSeam;` (plus a forward declaration) beside the existing friends.

## 2. Define the seam in the test TU

- [x] 2.1 Define `nexigen::tracing::detail::TracingTestSeam` (with `simulate_consumer_stopped`) in `tests/tracing/tracer_provider_test.cpp`, and update the `provider_flush_consumer_stopped` call site.

## 3. Verification

- [x] 3.1 Build (`cmake --build build -j 64`) and run the full tracing suite; verify 0 failures and that the `provider_flush_consumer_stopped` test still exercises the liveness checks.
