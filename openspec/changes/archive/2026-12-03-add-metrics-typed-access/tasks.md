# Tasks

## 1. Type-safe record accessors

- [x] 1.1 Add `scalar_value()`, `statistics_value()`, `histogram_value()`, `state_value()` (checked against `kind`), and a uniform `value()` to `MetricRecord` in `include/nexigen/metrics/metric_record.hpp`, keeping the union and `trivially_copyable` static assert. Verify: `build-debug` compiles and `serialization_test` passes unchanged.

## 2. MetricValue

- [x] 2.1 Add `include/nexigen/metrics/metric_value.hpp` defining `MetricValue` (a user-defined value type over the six-alternative `std::variant`) and its `to_string`/free `to_string`/`std::formatter`. Verify: `build-debug` compiles.
- [x] 2.2 Add `to_json`/`from_json` for `MetricValue` in `src/metrics/snapshot_format.cpp` (tagged `{"type","value"}` object, non-throwing under `JSON_NOEXCEPTION=1`). Verify: a round-trip test covers every alternative.

## 3. Lookup by name

- [x] 3.1 Add `MetricProvider::find_metric(std::string_view)` declared in `metric_provider.hpp` and defined in `src/metrics/provider.cpp`, walking the occupied list under `registry_mutex_` and harvesting the matching slot. Verify: `build-debug` compiles and a hit/miss test passes.

## 4. Tests

- [x] 4.1 Add a test that each typed accessor (`scalar_value()`, `statistics_value()`, `histogram_value()`, `state_value()`) rejects a mismatched `kind` and returns the payload for the matching `kind`, and that `value()` holds the active member. Verify: the new test passes.
- [x] 4.2 Add a test that `MetricValue` round-trips every alternative and renders through `to_string`/`std::format`. Verify: the new test passes.
- [x] 4.3 Add a test that `find_metric` returns the named instrument's current record and `nullopt` for an unknown name. Verify: the new test passes.

## 5. Verification

- [x] 5.1 Build and pass 100% of unit tests under Debug, Release, TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 5.2 Run `nexigen_complexity_gate`, `openspec validate add-metrics-typed-access --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
