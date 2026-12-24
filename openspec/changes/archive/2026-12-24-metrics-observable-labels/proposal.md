# Proposal

## Why

The metrics pipeline needs to carry host/system series without collapsing distinct dimensions (CPU, interface, device, cgroup) into one name, and it needs to represent absolute observations from probes and host samplers without abusing synchronous `Counter` deltas. It must also preserve explicit gap/validity information instead of fabricating zero values, and retain current values plus window/lifetime summaries without doubling the number of series.

The repository is pre-release and the format break is accepted: `MetricFrame`, `.nxrec`, and telemetry-spool payloads move to one new layout with no v1 compatibility branch. This change is the single breaking prerequisite before `nexigen-metrics-bridge` and `nexigen-observe`.

Baseline on current working tree: 19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385 archived changes. It lands after `retire-prometheus-exposition`.

## What Changes

- **Bounded generic labels.** Add `contracts/metric_labels.hpp` with `max_metric_labels = 8`, `max_metric_label_key_length = 15`, `max_metric_label_value_length = 127`, derived buffer capacities, and a fixed `MetricLabels` value type (count + keys + values, no magic padding fields). Canonical sorting, duplicate/empty rejection, reserved canonical identity keys (`app`, `meter`, `metric`, `version`, `pid`, `unit`), conversion/format/JSON support. `MetricIdentity` embeds `MetricLabels`; existing metrics use an empty label set.
- **Label-aware creation.** `Meter::create_*` accepts an optional `MetricLabels` (default empty); uniqueness is `(meter_name, metric_name, labels)`; lookup gains a labels-aware overload; registry slots carry labels in identity. `MetricProviderConfig` gains `max_observable_counters`.
- **ObservableCounter.** Add `nexigen::metrics::ObservableCounter<ValueType, ConcurrencyPolicy, AccessPolicy>` for absolute observations (`uint64_t` and `double`), with `observe(value)`, change-detection generation, `MetricKind::ObservableCounter` (appended after `State`), `Meter::create_observable_counter`, JSON/diagnostics/formatter, and host-path reset/sample validation handled by the bridge via gap metadata. Synchronous `Counter` is unchanged.
- **DescriptiveStatistics `last_value`.** Add `last_value` to `StatisticsSnapshot`: single-threaded value is exact last accepted finite sample; `ResetOnRead` clears it with the window (`count == 0` means no value); `Cumulative` retains the last accepted value; multi-threaded semantics are approximate (last non-empty merged slot, documented) with no global hot-path atomic. This lets one gauge-like metric carry current value + window/lifetime min/max/mean/stddev/count.
- **Gap/validity metadata.** Add `MetricValidity` (`Valid`, `Gap`, `Unavailable`), `MetricGapReason`, and `MetricRecord` fields `validity`, `gap_reason`, `gap_start_ns`, `gap_end_ns`, `lost_count`. Gap records keep the affected identity/labels and never replace a value with zero.
- **Breaking frame/session/spool layout.** `MetricFrame` becomes ~5664 B including labels/gap metadata; `builtin_schemas` updates `nexigen.metrics.MetricFrame` (version 2) and `kFormatVersion` moves `3 -> 4` with no legacy fallback; old `.nxrec` sessions return `UnsupportedFormat`. `kTelemetrySpoolMaxPayload` moves `4608 -> 8192` and `kTelemetrySpoolVersion` `1 -> 2`; old spool files are not replayed.
- **Explicit gap publication API.** `Iceoryx2MetricSink` exposes explicit frame/publish methods for bridge-generated gap/reset records, sharing publisher/spool/notifier with `on_event`; valid producer values continue through `MetricProvider`/`Meter`.
- **Consumers and docs.** Update recorder schema/tests, `nexigen-export`, `metricsd` history JSONL, observer read-through/preparation, configure fixtures, and active docs. Add ADR 0101 naming final `public_headers`/`header_ratio` values and the breaking format rationale.

## Capabilities

### New Capabilities

- `metrics/metric-labels`: bounded label vocabulary, reserved keys, canonical ordering, identity integration, JSON/diagnostics.
- `metrics/observable-counter`: absolute-observation counter instrument for `uint64_t`/`double`, `MetricKind::ObservableCounter`, factory/policy/serialization contract.

### Modified Capabilities

- `metrics/descriptive-statistics`: add `last_value` semantics for cumulative, reset-on-read, and multi-threaded statistics.
- `metrics/iceoryx2-metric-sink`: new `MetricFrame` layout and explicit gap/reset frame publication.
- `metrics/snapshot-format`: serialize labels, gap metadata, and statistics `last_value` under `JSON_NOEXCEPTION=1`.
- `metrics/policy-enums`: extend `MetricKind` vocabulary and scenarios with `ObservableCounter`.
- `metrics/metric-provider`: labelled creation/uniqueness/lookup and observable-counter capacity.
- `recorder/raw-storage`: breaking session format version 4, no legacy metric frame reader, and updated built-in metric schema.

## Impact

- **Performance/latency/memory:** `MetricIdentity`/`MetricRecord`/`MetricFrame` grow by labels/gap fields (frame ~5664 B); spool payload budget grows to 8192 B (+~448 KiB fixed shard storage per spool instance). Recording hot paths stay wait-free/allocation-free; `ObservableCounter::observe` is a single-cell write; `DescriptiveStatistics` adds one `double` field and does not add a global atomic for multi-threaded `last_value`.
- **APIs/contracts:** +4 public headers (`contracts/metric_labels.hpp`, `metrics/observable_counter.hpp`, `metrics/metric_validity.hpp`, `metrics/metric_gap_reason.hpp`), raising `public_headers` toward 579 and `header_ratio`; ADR 0101 records the final measured values. Breaking `MetricFrame`/`.nxrec`/spool changes; old sessions and spool files are rejected. No COM/Rust dependency added to metrics.
- **Tests/quality:** new/updated metrics, recorder, export, spool, configure-fixture tests; pinned sizes/offsets/descriptors update; coverage floors and ratchets stay intact; full Debug/Release/TSan/ASan and eight-cell matrix verification.
- **Specs/docs:** 2 new capabilities and 6 modified capabilities; architecture/GLOSSARY/metrics docs and generated facts update; `retire-prometheus-exposition` removes Prometheus-specific label rules, so no Prometheus escaping/reserved-key contract remains.
