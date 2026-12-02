# Tasks

## 1. Config flag

- [x] 1.1 Add `bool publish_unchanged{true}` to `MetricProviderConfig` and thread it through `to_string()`, `to_json`, and `from_json`. Verify: `tests/metrics/metric_provider_test.cpp` `test_provider_config` round-trips the new field and the default stays `true`.
- [x] 1.2 Confirm `validate()` accepts the flag with no range check needed and the invalid-state provider path is unaffected. Verify: `config_validation` suite still passes.

## 2. Occupied-slot harvesting

- [x] 2.1 Add the `occupied_[]` index array + `occupied_count_` to `MetricProvider`, append the flat slot index on instrument publication, and remove the slot on destruction (both under `registry_mutex_`). Verify: `build-debug` compiles and `capacity_limits` still admits every kind.
- [x] 2.2 Switch `snapshot_locked` to iterate `occupied_[0..occupied_count_)` instead of scanning every pool slot, preserving delivered record order. Verify: a harvest with a sparse registry produces the same records in the same order as before — assert via `delivery_outside_registry_lock` and `collect_now` tests, and TSan stays clean.

## 3. Change-detection publishing

- [x] 3.1 Add a `std::atomic<std::uint64_t> generation` (bumped `fetch_add(1, relaxed)` on the owned cache line) to the MultiThreaded shard/fallback cells and a plain `std::uint64_t generation` to the SingleThreaded cells of every instrument. Verify: recording hot-path latency gates (`gauge_add`, `counter_inc`, `record`) still pass in Release.
- [x] 3.2 Add `std::uint64_t last_generation` to `SlotMeta` (seeded with the `detail::unpublished_generation` sentinel so a fresh instrument is published once before it records) and, in `snapshot_locked`, compare the instrument's aggregate generation to it, materializing the record only when it differs (or when `publish_unchanged` is `true`). Verify: Debug/TSan tests for counters, gauges, statistics, and histograms still pass.
- [x] 3.3 Add `std::uint32_t omitted_count{0}` to `MetricBatchSnapshot` and set it in `snapshot_locked` (`occupied_count_ - record_count` when change-detection is active, else `0`); thread it through `to_string`/`to_json`/`from_json` and the JSON-file sink as an additive field. Verify: `sinks_json` and `serialization_test` round-trips pass.

## 4. Change-detection scenarios

- [x] 4.1 Add a test that with `publish_unchanged = false`, a counter harvested twice without recording is omitted from the second batch and `record_count` reflects only changed instruments. Verify: the new test passes under Debug and TSan.
- [x] 4.2 Add a test that a gauge recording a new value between harvests is published with the new value. Verify: the new test passes.
- [x] 4.3 Add a test that a harvest reports `omitted_count` equal to the number of unchanged occupied instruments and `record_count` equal to the changed ones. Verify: the new test passes.
- [x] 4.4 Add a test that the default (`publish_unchanged` unset) still delivers every registered metric every batch. Verify: the new test passes.
- [x] 4.5 Add a test that a blocking sink with change-detection enabled still lets meter/instrument creation proceed, and the delivered batch still holds the snapshotted records. Verify: the new test passes under TSan.

## 5. Boundary table (optional)

- [x] 5.1 Measure the exponential-histogram first-snapshot latency and RSS before and after a smaller `boundary_master` (or background warm), and pick the option that wins without changing emitted bucket edges. Verify: `exponential_histogram` wide/edge property tests still pass and the wide coarsen+reset latency gate holds. *(Outcome: measured — 7.3 ms one-time first-touch + 8 MiB demand-paged RSS; a 14-bit master changes 41.5% of scale-20 edges by up to ~3.7 ulp, so it is rejected, and the change is deferred per design D5.)*

## 6. Verification

- [x] 6.1 Build and pass 100% of unit tests under Debug, Release (with latency gates), TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 6.2 Run `nexigen_complexity_gate`, `openspec validate metrics-change-detection-publishing --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
