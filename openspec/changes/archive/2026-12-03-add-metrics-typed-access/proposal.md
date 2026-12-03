# Proposal

## Why

The metrics API has three ergonomics gaps that make generic consumers awkward: there is no way to look up an instrument by name (the only read path is the harvest snapshot), `read()` returns a different type per kind (`std::uint64_t`, `double`, `StatisticsSnapshot`, `HistogramSnapshot`, `std::string_view`) so no generic code can hold a value uniformly, and `MetricRecord`'s payload is a raw union whose active member is selected by `kind`, so reading the wrong member is a silent mistake. The record is `trivially_copyable` and embedded in the fixed-size `MetricFrame` wire format, so the union itself must stay.

## What Changes

- Add type-safe accessors on `MetricRecord` — `scalar_value()`, `statistics_value()`, `histogram_value()`, and `state_value()` — that return a typed reference only for the active `kind`, plus a uniform `value()` accessor. The union and `trivially_copyable` guarantee are preserved.
- Add `MetricValue`, a user-defined value type over a `std::variant` of the possible instrument values (counter, gauge integer, gauge double, statistics, histogram, state), so generic code can hold and visit any instrument's value. It carries `to_string`/`to_json`/`from_json`/`std::formatter` per the project's serialization mandates.
- Add `MetricProvider::find_metric(std::string_view name)` returning the named instrument's current `MetricRecord` (a snapshot), reusing the occupied-slot list and harvest machinery; `nullopt` when no instrument has that name.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `metrics/snapshot-format` — type-safe `MetricRecord` payload accessors and the new `MetricValue` value type.
- `metrics/metric-provider` — lookup of an instrument by name.

## Impact

- **Code**: `include/nexigen/metrics/metric_record.hpp` (accessors), new `include/nexigen/metrics/metric_value.hpp`, `src/metrics/snapshot_format.cpp` (`MetricValue` serialization + `find_metric`), `include/nexigen/metrics/metric_provider.hpp` (`find_metric`), `src/metrics/provider.cpp`, tests.
- **Performance**: cold path only. The `MetricRecord` layout, size, and `trivially_copyable` guarantee are unchanged; `find_metric` is an O(occupied) scan under the registry mutex.
- **Memory / allocation**: none on hot paths. `MetricValue` is a cold-path value; `find_metric` returns a by-value `MetricRecord` snapshot.
- **Compatibility**: additive; no wire-format or existing-API change.
