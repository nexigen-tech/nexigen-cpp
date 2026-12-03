# Tasks

## 1. Type-preserving gauge double

- [x] 1.1 In `json_file_metric_sink.hpp`, write a double gauge value with a trailing `.0` when its shortest `std::to_chars` form has no `.`/`e`/`E` (a sink-local helper), leaving histogram/statistics doubles unchanged. Verify: `sinks_json` passes and a whole-number double gauge emits `5.0`, not `5`.

## 2. Flat reader

- [x] 2.1 Add `from_json_sink_record(const nlohmann::json&, MetricRecord&) noexcept` in `src/metrics/snapshot_format.cpp` (declared in a metrics header), reading the flat sink schema (identity, policies, and the kind-specific payload) with the gauge `int`/`double` disambiguation from `is_number_integer()`/`is_number_float()`. Verify: `build-debug` compiles.

## 3. Round-trip test

- [x] 3.1 Add a sink round-trip test that writes counter, int gauge, whole-number double gauge (`5.0`), fractional double gauge, statistics, and histogram records, parses each back with `from_json_sink_record`, and asserts exact equality including `is_double`. Verify: the new test passes under Debug and ASan.

## 4. Verification

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release, TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 4.2 Run `nexigen_complexity_gate`, `openspec validate add-metrics-sink-json-reader --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
