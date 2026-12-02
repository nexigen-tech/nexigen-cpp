# Proposal

## Why

`MetricProvider` applies its configured capacities to the wrong instrument pools: on the default configuration it admits only 12/16 meters, 16/32 statistics and 8/16 state gauges, while allowing 32/16 explicit and 16/8 exponential histograms. That violates the existing "capacity exhaustion is reported after the configured capacity for that kind is exhausted" contract and silently under-sizes the registry. Several P1 issues compound it: `Gauge::sub(INT64_MIN)` is undefined behaviour, the exponential histogram never returns to its configured resolution after a reset, `DescriptiveStatistics::to_json` consumes a reset window, the JSON-file sink writes a lossy private schema, the daemon aggregator overwrites an arbitrary existing key when full, provider capacities are unvalidated, and sink I/O runs under the harvest mutex. Fix these before metrics are scaled onto larger deployments.

## What Changes

- Fix the per-kind capacity mapping and the `Meter` size bound; replace the parallel `MetricKind` switches with one descriptor table and add a `static_assert` that every instrument and `Meter` fits its budget.
- Add capacity-exhaustion regression tests that create exactly the configured number of meters and of every instrument kind, then assert `BufferFull` on the next creation.
- Validate `MetricProviderConfig` before allocation: reject capacity sets whose record-count total or registry allocation arithmetic overflows, or that exceed a documented maximum, and report the failing configuration through `startup_status`.
- Implement `Gauge::sub` through a true subtract path (`fetch_sub` / `-=`) so `INT64_MIN` is well-defined; keep the hot-path cost unchanged.
- Exponential histogram: report both `configured_scale` and `effective_scale` in snapshots (additive JSON field), restore the configured scale when a `ResetOnRead` window clears, and coarsen in one computed step without the 2 KiB stack array or the 64-iteration retry loop.
- Make `DescriptiveStatistics::to_json` non-consuming, matching the diagnostic JSON of every other instrument; only `read()`, `snapshot()`, and harvesting consume a `ResetOnRead` window.
- JSON-file sink: add the missing record fields (concurrency, ignored/dropped samples, zero count, effective/configured scale, bucket tables) additively, keeping the existing field names stable, and align the record shape with the canonical `MetricRecord` JSON.
- `MetricAggregator`: when the table is full, reject the new key and count the overflow instead of overwriting another key's latest record; expose the counter through diagnostics.
- Harvest: snapshot records under the registry lock, release it, and deliver the batch to the sink under a separate delivery mutex, so meter/instrument creation does not wait for sink I/O and overlapping collections serialize without refilling an in-flight buffer.
- **BREAKING**: effective per-kind limits now equal the configured values, so default configurations admit statistics 16 -> 32, states 8 -> 16, explicit histograms 32 -> 16, exponential histograms 16 -> 8, and meters 12 -> 16. A caller that relied on the previous over-capacity sees `BufferFull` at the documented limit.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `metrics/metric-provider`: configured per-kind capacities are honored, provider configuration is validated before allocation, and sink delivery no longer runs under the registry lock.
- `metrics/counter-gauge`: gauge subtraction is defined across the full `std::int64_t` range.
- `metrics/exponential-histogram`: snapshots report the configured and effective scale, and a reset restores the configured resolution.
- `metrics/descriptive-statistics`: diagnostic JSON does not consume a reset-on-read window.
- `metrics/metric-sinks`: JSON-file records carry the complete metric payload.
- `metrics/metrics-daemon`: aggregation capacity is explicit and never overwrites another key.
- `metrics/snapshot-format`: `HistogramSnapshot` gains a round-tripping `configured_scale` field.

## Impact

- **Code**: `include/nexigen/metrics/metric_kind.hpp`, `detail/layout.hpp`, `detail/sharded_scalar.hpp`, `gauge.hpp`, `exponential_histogram.hpp`, `histogram_snapshot.hpp`, `descriptive_statistics.hpp`, `json_file_metric_sink.hpp`, `detail/metric_aggregator.hpp`, `metric_provider_config.hpp`, `src/metrics/provider.cpp`, `src/metrics/snapshot_format.cpp`, and their tests.
- **APIs**: `HistogramSnapshot` gains `configured_scale`; `MetricProviderConfig` gains `validate()`; `MetricAggregator` exposes an overflow count; the JSON-file sink adds fields. No fields, functions, or headers are removed.
- **Performance / latency**: `Gauge::sub` stays one relaxed RMW (now `fetch_sub`); one-step coarsening removes up to 63 repeats of a 256-bucket pass from the worst-case record; sink I/O leaves the registry lock, removing a file/iceoryx stall from creation and `collect_now()`. The hot `inc`/`record` paths are unchanged.
- **Memory / allocation**: the registry block now matches the configured capacities instead of over/under-sizing four pools (the default block shrinks by roughly 1.7 MiB); no second record buffer or per-record heap allocation is introduced; the JSON sink scratch grows by 48 KiB to hold complete histogram records.
- **Systems**: no wire-format or transport change; JSON additions are backward compatible for readers that ignore unknown fields.
