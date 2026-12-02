# Tasks

## 1. SeqLockBank extraction

- [x] 1.1 Add `include/nexigen/metrics/detail/seq_lock_bank.hpp` with `alignas(64) SeqLockBank<Payload>` (`Payload bank[2]`, `atomic<uint32> seq`, `atomic<uint8> active`) and the `record`/`peek`/`take` handshake member functions preserving the `seq_cst` announce, `release` publish, `acquire` read + `atomic_signal_fence(acq_rel)` re-check, and the 64-attempt deferral budget. Verify: `build-debug` compiles and `nexigen_complexity_gate` still passes with the header present.
- [x] 1.2 Migrate `explicit_histogram.hpp` to `SeqLockBank<HistogramBank>`, keeping `HistogramBank::apply/load_view/take_view/clear` and the `HistogramMerge` absorb path. Verify: `tests/metrics/explicit_histogram_test.cpp` passes unchanged under Debug and TSan.
- [x] 1.3 Migrate `descriptive_statistics.hpp` to `SeqLockBank<StatsBank>`. Verify: `tests/metrics/descriptive_statistics_test.cpp` and the Welford merge tests pass unchanged under Debug and TSan.
- [x] 1.4 Migrate `exponential_histogram.hpp` to `SeqLockBank<ExpBank>`, preserving the `base_index` anchor, one-pass coarsening, and ResetOnRead scale restore. Verify: `tests/metrics/exponential_histogram_test.cpp` (including `exp_hist_windowed` exact-total-under-race) passes under Debug, TSan, and ASan.
- [x] 1.5 Add a `static_assert`/size pin that each migrated slot's `sizeof` and `alignof` are unchanged from before the extraction. Verify: the pin compiles and the registry capacity probes (`capacity_limits`) still admit the same counts.

## 2. InstrumentFacade

- [x] 2.1 Add `include/nexigen/metrics/detail/instrument_facade.hpp` CRTP base owning the four `static constexpr` policy values, the deleted copy/move, the `MeterPasskey` ctor, and the `identity_` back-pointer, with the derived reaching them via `using Base::...`. Verify: `build-debug` compiles with the header present.
- [x] 2.2 Migrate `counter.hpp` and `gauge.hpp` onto the facade, leaving only `storage_`, recording methods, and `read()`/`snapshot()` (with `requires(Access == Readable)`). Verify: `tests/metrics/counter_test.cpp` and `gauge_test.cpp` pass unchanged under Debug and TSan.
- [x] 2.3 Migrate `state_gauge.hpp` onto the facade. Verify: `tests/metrics/state_gauge_test.cpp` passes unchanged.
- [x] 2.4 Migrate `descriptive_statistics.hpp`, `explicit_histogram.hpp`, and `exponential_histogram.hpp` onto the facade. Verify: their suites pass unchanged under Debug, TSan, and ASan.
- [x] 2.5 Re-run the concept pins: `Metric`/`ReadableMetric` positives and the WriteOnly negatives (`HasRead`/`HasSnapshot`) still hold for every instantiation. Verify: `tests/metrics/serialization_test.cpp` and `metric_concept_test.cpp` pass.

## 3. Renderer unification

- [x] 3.1 Switch the integer formatting (`u64`/`i64`) in `src/metrics/prometheus_render.cpp` from `snprintf` to `std::to_chars`, keeping `%.17g` doubles and label escaping unchanged. Verify: `tests/metrics/prometheus_render_test.cpp` and `daemon_components_test.cpp` exposition tests pass unchanged.
- [x] 3.2 Confirm Prometheus output is byte-identical to the pre-change output for the covered record kinds (counters, gauges, statistics, histograms, state). Verify: a round-trip comparison test or the existing `prometheus_render_test.cpp` assertions hold.

## 4. Verification

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), TSan, and ASan using `scripts/build.sh <build-dir>` and `ctest`. Verify: 59/59 suites pass in each build.
- [x] 4.2 Run `nexigen_complexity_gate` and confirm no TU regressed (this refactor should lower the largest instrument CCN). Verify: gate is green.
- [x] 4.3 Run `graphify update .` and `openspec validate refactor-metrics-instrument-core --strict`. Verify: graph rebuilt and change validates.
