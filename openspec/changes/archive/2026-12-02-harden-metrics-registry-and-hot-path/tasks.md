# Tasks

## 1. Registry capacity and kind descriptor

- [x] 1.1 Replace the parallel `MetricKind` mappings with one `constexpr` kind descriptor table (object size + capacity member) in enum order, make `kind_index` the enum value, and add `static_assert`s that the table covers every kind; verify the capacity probe now admits statistics 32, states 16, explicit 16, exponential 8.
- [x] 1.2 Raise `max_meter_size` to the aligned `sizeof(Meter)` and add a `static_assert(sizeof(Meter) <= max_meter_size)`; verify 16 of 16 meters can be created with the default config.
- [x] 1.3 Add capacity regression tests that create exactly `max_meters`, `max_counters`, `max_gauges`, `max_statistics`, `max_states`, `max_explicit_histograms`, and `max_exponential_histograms`, then assert `BufferFull` on the next creation of each; verify every count is honored.
- [x] 1.4 Add Doxygen to the touched headers (`metric_kind.hpp`, `detail/layout.hpp`, `meter.hpp`) and verify the Debug build has no missing documentation or `-Werror` failure.

## 2. Provider configuration validation

- [x] 2.1 Add `MetricProviderConfig::validate()` with checked record-total and block-size arithmetic and the documented per-kind and block ceilings; verify overflow, maximum, and valid configurations.
- [x] 2.2 Make the provider validate before allocation, enter a null-block invalid state on failure, keep `get_meter`/`create_instrument` returning `NotInitialized`, publish the failure through `startup_status()`, and keep the destructor null-safe; verify the failure path allocates nothing.
- [x] 2.3 Add tests for the invalid state (overflowing/maximum capacities, `startup_status`, no meter creation) and for a valid configuration; verify the valid path still honors capacities.

## 3. Gauge add/sub full-range semantics

- [x] 3.1 Implement modular `std::int64_t` addition and subtraction in the single-threaded gauge storage via unsigned bit-cast arithmetic, and add a real `ShardedScalar::sub` using `fetch_sub`; verify no signed-overflow UB under UBSan.
- [x] 3.2 Add tests for `add` at `INT64_MAX` and `sub(INT64_MIN)` on single- and multi-threaded gauges, plus the existing exactness and latency gates; verify the median `add`/`sub` latency stays within the Release gate.

## 4. Exponential histogram scale and coarsening

- [x] 4.1 Add `configured_scale` to `HistogramSnapshot`, fill it from the instrument, include it in `to_string`, formatter, and JSON; verify the JSON round-trip and diagnostics.
- [x] 4.2 Restore the configured scale when a `ResetOnRead` window clears (single-threaded cell and each multi-threaded slot bank, fallback unchanged); verify a wide window coarsens, is harvested, and the next snapshot reports the configured scale.
- [x] 4.3 Replace the up-to-64-step coarsening loop with one computed `coarsen_to` pass (bounded index math, one 2 KiB scratch array); verify exact bucket totals across wide ranges and repeated resets.
- [x] 4.4 Add a wide-range Release latency case that forces coarsening and verify the median record latency stays within the documented gate; add a bucket-total property test.

## 5. Statistics JSON and JSON-file sink schema

- [x] 5.1 Make `to_json(DescriptiveStatistics)` non-consuming (use `observe_state()` and load ignored/dropped); verify a reset-on-read value survives serialization and is still reported by the next `read()`.
- [x] 5.2 Extend the JSON-file sink records with `concurrency`, statistics `ignored_samples`/`dropped_samples`, and histogram `ignored_samples`/`zero_count`/`configured_scale`/`effective_scale`/`bucket_count`/`buckets_lower`/`buckets_count`; verify an exhaustive record-kind round-trip and that existing field names stay unchanged.
- [x] 5.3 Raise the sink scratch to 64 KiB, keep the whole-batch discard counter, and verify a single complete histogram record fits while an oversized batch still counts one discard.

## 6. Aggregator capacity

- [x] 6.1 Make `MetricAggregator::update` reject a new key when full, count overflow, and still update existing keys; add `overflow()` and extend `to_string()` with capacity/size/overflow.
- [x] 6.2 Add tests for a full table (existing keys intact, new key rejected, overflow increments, existing-key update still works) and verify `size()` never exceeds capacity.

## 7. Harvest delivery outside the registry lock

- [x] 7.1 Split the harvest mutex into a registry mutex (publication + record snapshot) and a delivery mutex (collection + sink call), with lock order delivery -> registry; verify `get_meter`/instrument creation do not wait for a blocking sink.
- [x] 7.2 Add a test with a blocking sink and a concurrent creator, plus overlapping `collect_now()` calls, and verify both batches are complete with no refilled buffer; run the test under TSan.

## 8. Verification

- [x] 8.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) using `scripts/build.sh <build-dir>` and `ctest`; verify every suite passes.
- [x] 8.2 Run `nexigen_complexity_gate` and `openspec validate harden-metrics-registry-and-hot-path --strict`; verify both pass.
- [x] 8.3 Update `docs/architecture.md` if the metrics harvest/locking diagram changes, and verify the rendered diagram matches the new lock split.
