# Tasks

## 1. Decompose `start_span`

- [x] 1.1 Extract the rate-budget block into a private static inline `Tracer::consume_rate_budget`; verify `cmake --build build --target nexigen_tracing_tests -j 64` succeeds and the tracer-provider latency/tests still pass.
- [x] 1.2 Extract the trace-id/parent resolution into `detail::resolve_trace_parent`; verify the start-span round-trip and bounded-root tests still pass.

## 2. Decompose `write_trace_dump`

- [x] 2.1 Extract `build_trace_dump_header` and `write_frame_batches`; verify the trace-daemon snapshot round-trip tests still pass.

## 3. Decompose `prune_dumps`

- [x] 3.1 Extract `is_incident_trace_name` and `incident_trace_sort_key`; verify the snapshot-retention and collision-suffix tests still pass.

## 4. Decompose `write_record_line`

- [x] 4.1 Extract `append_attributes` (and the identity/location field groups); verify the sink scratch-overflow and JSON round-trip tests still pass.

## 5. Complexity verification

- [x] 5.1 Run `lizard -l cpp -C 12` over `include/nexigen/tracing/tracer.hpp`, `include/nexigen/tracing/detail/trace_dump.hpp`, and `src/tracing/sink_format.cpp`; verify no function exceeds CCN 12.

## 6. Full verification

- [x] 6.1 Run the full tracing suite (`./tests/nexigen_tracing_tests`); verify 0 failures and no sanitizer reports.
