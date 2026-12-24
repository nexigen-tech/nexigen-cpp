# Design

## Context

See `proposal.md` — Why. This prerequisite implements the wire/API side of pass 12 before `nexigen-metrics-bridge` and the observer update. `retire-prometheus-exposition` has already removed the Prometheus renderer/HTTP front, so labels have no Prometheus escaping/reserved-key requirements.

Current relevant layout: `MetricIdentity` is four `char[64]` fields (256 B); `MetricRecord` adds kind/policies and a 4192-byte union dominated by `HistogramSnapshot`; `MetricFrame` is 32 + 4456 = 4488 B. `kTelemetrySpoolMaxPayload = 4608`, `kTelemetrySpoolVersion = 1`; recorder `kFormatVersion = 3`; built-in `nexigen.metrics.MetricFrame` descriptor is hand-written JSON.

## Goals / Non-Goals

**Goals:**
- Add bounded labels, ObservableCounter, gap/validity metadata, and DescriptiveStatistics `last_value` with fixed POD layouts and full conversion/JSON contracts.
- Make one breaking `MetricFrame`/session/spool change with no v1 compatibility layer.
- Expose an explicit sink API for bridge-generated gap/reset records while keeping instrument harvest for valid values.
- Keep public headers/ratchet budgets honest via ADR 0100.

**Non-Goals:**
- No bridge tool, suite manifest integration, probe protocol changes, observer UI/API implementation, or Prometheus recreation here.
- No v1 `.nxrec` reader, no legacy spool replay, no compatibility aliases; no unbounded/dynamic labels.
- No global hot-path atomic sequence for multi-threaded `DescriptiveStatistics::last_value`.
- No new COM/Rust dependency in the metrics library; no threshold or coverage-floor lowering.

## Decisions

### D1. Label layout and validation

`include/nexigen/contracts/metric_labels.hpp`:

```cpp
inline constexpr std::size_t max_metric_labels = 8U;
inline constexpr std::size_t max_metric_label_key_length = 15U;
inline constexpr std::size_t max_metric_label_value_length = 127U;
inline constexpr std::size_t metric_label_key_capacity =
    max_metric_label_key_length + 1U;
inline constexpr std::size_t metric_label_value_capacity =
    max_metric_label_value_length + 1U;

struct MetricLabels {
    std::uint8_t count{0};
    char keys[max_metric_labels][metric_label_key_capacity]{};
    char values[max_metric_labels][metric_label_value_capacity]{};
};
```

- All loops/bounds/static_asserts use the named constants; no literal `8`/`16`/`128` in layout code.
- Size = 1 + 8×16 + 8×128 = **1153 B** (no explicit padding field); `MetricIdentity` = **1409 B**.
- Canonical form: keys strictly increasing; duplicate or empty keys rejected; keys are non-empty identifiers; non-empty values up to 127 bytes; validation returns `InvalidArgument`/`false` without partial writes.
- Reserved canonical keys are listed in a named `constexpr` array (`app`, `meter`, `metric`, `version`, `pid`, `unit`) and rejected on validation. Prometheus-only names are not reserved.
- Conversion set: member/free `to_string`, `std::formatter`, non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, hostile JSON leaves destination unchanged. JSON shape is an array of `{"key":...,"value":...}` entries in canonical order.

### D2. Identity, creation, and lookup

`MetricIdentity` gains `MetricLabels labels` after `unit`. `Meter::create_counter/create_gauge/create_state/create_statistics/create_explicit_histogram/create_exponential_histogram/create_observable_counter` gain a trailing optional `MetricLabels labels = {}`; existing calls compile unchanged. Registry duplicate check changes from metric-name-only to `(meter_name, metric_name, labels)`; `MetricProvider::find_metric` gains a labels-aware overload (`find_metric(name, labels)`) while the existing name-only lookup remains for exact-name lookup and returns the first matching record or a documented result. Registry `SlotMeta` copies labels through identity in the preallocated block; config validation/search inspect labels without allocation.

### D3. ObservableCounter

Add `include/nexigen/metrics/observable_counter.hpp` and `MetricKind::ObservableCounter` appended after `State` (numeric byte value 6; `metric_kind_count = 7`). Template:

```cpp
template <typename ValueType = std::uint64_t,
          ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
          AccessPolicy Access = AccessPolicy::Readable>
class ObservableCounter;
```

- `ValueType` restricted to `std::uint64_t` or `double`; `observe(ValueType) noexcept` stores the absolute observed value (single cell; MultiThreaded uses the existing sharded scalar pattern for aggregation, without a `ResetPolicy`; effective reset policy is `Cumulative`).
- Generation increments on every `observe`; `read()`/`snapshot()` return the current absolute scalar. Storage mapping: uint64 uses `ScalarValue::counter`, double uses `gauge_double` with `is_double=true`; `MetricRecord::value()`/JSON select by `MetricKind`.
- Invalid/non-finite/negative samples are rejected by bridge/gap path, not silently converted to deltas. Counter reset is represented by bridge gap metadata (`MetricGapReason::CounterReset`) and new baseline.
- `MetricProviderConfig` gains `max_observable_counters` (default 64), included in capacity validation, registry block calculation, JSON round-trip, diagnostics, and tests. `Meter::create_observable_counter<ValueType,...>` requires the same definitions-support header as other creation templates.
- `to_string`/free formatter/JSON are write-only for the instrument (no `from_json`), matching Counter/Gauge.

### D4. DescriptiveStatistics `last_value`

`StatisticsSnapshot` gains `double last_value{0.0}`; `WelfordState`/`StatsBank` carry the last accepted finite value (ignored non-finite samples do not update it). `to_string` and JSON include `last_value`.

- `Cumulative`: `last_value` is the latest accepted sample ever; `count == 0` means no sample yet.
- `ResetOnRead`: `last_value` belongs to the current window and is cleared with it; after harvest `count == 0` and `last_value = 0.0` mean no valid value for that window (observer/bridge must check `count`).
- Multi-threaded: no global sequence atomic (keeps the hot path free of cross-core contention); `last_value` is defined as the last value of the merged non-empty slot in documented slot order, while SingleThreaded (the bridge path) is exact. Tests cover exact SingleThreaded/ResetOnRead/Cumulative and documented MT behavior.
- `MetricRecord` union size is dominated by `HistogramSnapshot`, so `MetricFrame` size does not grow from this field.

### D5. Gap/validity metadata

Add `include/nexigen/metrics/metric_validity.hpp` and `metric_gap_reason.hpp` (or equivalent one-type-per-header public headers), with conversion/JSON/formatter/hostile-input tests. `MetricGapReason` values: `None`, `BufferOverflow`, `SourceUnavailable`, `CounterReset`, `Backpressure`, `Resync`, `InvalidSample`, `Overflow`, `InternalError`. `MetricValidity`: `Valid`, `Gap`, `Unavailable`.

`MetricRecord` places `validity`, `gap_reason`, `gap_start_ns`, `gap_end_ns`, `lost_count` before the payload union; valid records default zero/Valid/None, gap records retain affected identity/kind/labels and an undefined payload. Serialization (JSON/JSONL), built-in recorder schema field list, and descriptor layout include all five fields. Probe-specific reasons map to generic `MetricGapReason` in the bridge; metrics does not depend on probe-protocol.

### D6. Breaking layout, recorder format 4, spool 2

- `MetricIdentity` labels (+1153 B) and gap fields (~+24 B) make `MetricFrame` **~5664 B** (pin exact `sizeof/offsetof` after implementation).
- `builtin_schemas` updates `nexigen.metrics.MetricFrame` with label fields and gap fields and descriptor `version = 2`; compile-time tests pin offsets and descriptor completeness.
- Recorder `kFormatVersion = 4`; `SessionManifest::validate()` rejects versions below 4 with `UnsupportedFormat`; remove legacy v2 video fallback and any old metric-frame decode path. `SessionReader`, `SessionTail`, and `nexigen-export` expose only the new layout; old `.nxrec` files are not read.
- `kTelemetrySpoolMaxPayload = 8192`, `kTelemetrySpoolVersion = 2`; spool open with an old/incompatible version reinitializes a fresh ring (no old record replay); static assertions pin the new payload size and spooled frame layout.
- `metricsd` history JSON includes labels/gap/statistics fields through existing `MetricBatchSnapshot`/`MetricRecord` JSON; tests cover the new fields and hostile JSON.

### D7. Explicit sink API for gap/reset frames

Add to `Iceoryx2MetricSink` (in `nexigen_metrics_com`) a cold-path explicit publication API, e.g. `publish_frame(const MetricFrame&) noexcept -> core::Status` and `publish_batch(std::span<const MetricFrame>) noexcept -> core::Status`, using the same publisher, `TelemetrySpool` tap, notifier, and frame/header state as `on_event`. `on_event` remains the provider path for valid instruments. Bridge runs `MetricProvider` with `collect_interval=0` on one thread and serializes normal harvest and explicit gap publication; no locks/allocations are added to the sink hot path. Unit tests cover gap publication, spool buffering, notify-once, and concurrency serialization.

### D8. ADR, budgets, and tests

Adding four public headers raises `public_headers` (from 575 to 579) and changes `header_ratio` after the Prometheus TU removal; ADR 0101 (Accepted, 2026-12-24) records the exact measured values from `check_build_budget.py` and the breaking format rationale. Update `src/contracts/CMakeLists.txt`, `src/metrics/CMakeLists.txt`, `src/metrics/com/CMakeLists.txt`, configure baseline fixtures, `tidy-baseline`/header-size/closure budgets as needed, `cmake/measure_build_budget.py` if a sample path disappears, and active metrics/recorder/export/glossary docs. No public header or floor increase beyond the ADR-backed values; all tests/coverage/matrix remain green.
