# ADR 0101: Metrics observable labels — bounded labels, ObservableCounter, gap metadata and format 4

- **Status:** Accepted
- **Date:** 2026-12-24
- **Change:** `metrics-observable-labels`
- **Specs:** `metrics/metric-labels`, `metrics/observable-counter`,
  `metrics/descriptive-statistics`, `metrics/iceoryx2-metric-sink`,
  `metrics/metric-provider`, `metrics/policy-enums`, `metrics/snapshot-format`,
  `recorder/raw-storage`
- **Decision:** Add bounded generic metric labels (`contracts/metric_labels.hpp`,
  `MetricLabels`), embed them in `MetricIdentity`, make creation/uniqueness/lookup
  label-aware, add `ObservableCounter` (`MetricKind::ObservableCounter`) and
  `DescriptiveStatistics::last_value`, add `MetricValidity`/`MetricGapReason`
  plus five gap fields on `MetricRecord`, expose explicit
  `Iceoryx2MetricSink::publish_frame`/`publish_batch`, and take one breaking
  layout change: `MetricFrame` **5 664 B**, recorder `kFormatVersion = 4`,
  built-in `nexigen.metrics.MetricFrame` schema `version = 2`,
  `kTelemetrySpoolMaxPayload = 8 192`, `kTelemetrySpoolVersion = 2`. The four
  new public headers raise `public_headers` **575 → 579** and, with one added
  `src/` TU, `header_ratio` **1.366 → 1.3721** (measured 1.3720379, reported
  as 1.372).
- **Gates:** `openspec validate metrics-observable-labels --strict`,
  `openspec validate --all --strict`, `scripts/run-quality-gates.sh`,
  `python3 cmake/check_build_budget.py --root .` and its self-test,
  `check_public_surface.py`, `check_architecture_docs.py`,
  `check_layering.py`, `check_link_graph.py`, `check_header_closure.py`,
  `gen_scenario_map.py --check`, `check_traceability.py`,
  `check_ratchet.py`, targeted metrics/com/recorder/export/metricsd tests in
  Debug/Release, configure-equivalence, both coverage tiers and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Follows:** ADR 0034, ADR 0049, ADR 0050, ADR 0098, ADR 0100

## Context

Host and system series need dimensions (CPU, interface, device, cgroup) without
collapsing distinct series into one name, absolute observations from probes and
host samplers without abusing synchronous `Counter` deltas, explicit gap and
validity information instead of fabricated zero values, and current values plus
window/lifetime statistics without doubling the number of series. The
repository is pre-release, so the format break is taken once with no v1
compatibility branch. `retire-prometheus-exposition` (ADR 0100) already removed
the Prometheus renderer and its naming/escaping constraints.

## Decision

### D1. Bounded labels and label-aware identity

`nexigen::contracts::MetricLabels` is a fixed trivially copyable value using
`max_metric_labels = 8`, `max_metric_label_key_length = 15`,
`max_metric_label_value_length = 127` and `+1` capacities, with no padding
field (`sizeof = 1 153 B`). Keys are canonical (strictly increasing, unique,
bounded identifiers), values are non-empty and bounded, and the named reserved
table rejects `app`, `meter`, `metric`, `version`, `pid`, `unit`. Conversion,
`std::formatter` and non-throwing JSON are provided; hostile JSON leaves the
destination unchanged. `MetricIdentity` embeds the label set after `unit`
(`sizeof = 1 409 B`). `Meter::create_*` accepts a trailing optional label set;
uniqueness is `(meter_name, metric_name, canonical labels)` and
`MetricProvider::find_metric(name, labels)` looks up the exact series.

### D2. ObservableCounter

`nexigen::metrics::ObservableCounter<ValueType, ConcurrencyPolicy, AccessPolicy>`
supports `std::uint64_t` and `double`, stores the latest absolute observation
through `observe()` (single-cell write for single-threaded; sharded cumulative
aggregation for multi-threaded), reports `MetricKind::ObservableCounter` appended
after `State` (`metric_kind_count = 7`), and maps `uint64_t` to
`ScalarValue::counter` and `double` to `ScalarValue::gauge_double` with
`is_double = true`. Creation is factory-only through
`Meter::create_observable_counter` and capacity is bounded by
`MetricProviderConfig::max_observable_counters` (default 64). Counter resets and
invalid samples are carried by bridge gap metadata, never converted to deltas.

### D3. DescriptiveStatistics last_value

`StatisticsSnapshot` gains `last_value` (last accepted finite sample), carried
by `WelfordState`/`StatsBank` and returned by read/snapshot/harvest/JSON/
`to_string`. `Cumulative` retains the latest value; `ResetOnRead` clears it with
the window (`count == 0` means no value, `last_value == 0.0`); ignored
non-finite samples never update it. Multi-threaded semantics are the last value
of the merged non-empty slot in documented slot order, with no global hot-path
atomic; single-threaded is exact.

### D4. Gap/validity metadata and explicit publication

`MetricValidity` (`Valid`, `Gap`, `Unavailable`) and `MetricGapReason` (`None`,
`BufferOverflow`, `SourceUnavailable`, `CounterReset`, `Backpressure`, `Resync`,
`InvalidSample`, `Overflow`, `InternalError`) are public enums with conversion,
JSON and formatter support. `MetricRecord` carries `validity`, `gap_reason`,
`gap_start_ns`, `gap_end_ns` and `lost_count` before the payload union
(`sizeof = 5 632 B`). Gap records keep the affected identity/labels and never
replace a value with zero. `Iceoryx2MetricSink` exposes cold-path
`publish_frame`/`publish_batch` sharing the publisher, spool tap, notifier and
stamped header state with `on_event`.

### D5. One breaking layout: format 4, spool 2, schema 2

`MetricFrame` grows to **5 664 B** (32-byte header plus the new record) with
pinned size/offset static assertions. `builtin_schemas` updates
`nexigen.metrics.MetricFrame` to `version = 2` and enumerates labels, gap fields
and `StatisticsSnapshot::last_value` at the pinned offsets. Recorder
`kFormatVersion = 4`; manifests below 4 return `UnsupportedFormat` with no
legacy metric-frame decode or v2 video fallback. Telemetry spool
`kTelemetrySpoolMaxPayload = 8 192` and `kTelemetrySpoolVersion = 2`; an old
spool file reinitializes as a fresh ring and is not replayed. `metricsd`
history JSON flows through the updated `MetricBatchSnapshot`/`MetricRecord`
serialization.

### D6. Budget and headers

Four public headers are added: `contracts/metric_labels.hpp`,
`metrics/observable_counter.hpp`, `metrics/metric_validity.hpp` and
`metrics/metric_gap_reason.hpp`. Measured values: `public_headers = 579`
(575 + 4) and `header_ratio = 1.3721` (579 public headers over 422 source/TU
files = 1.3720379, after adding `src/contracts/metric_labels.cpp` to the 421
baseline; the gate reports 1.372).

## Rejected alternatives

- **Keep a v1 `.nxrec`/`MetricFrame`/spool compatibility reader.** Pre-release
  repository; a second decoder would double the layout surface and keep the
  unlabeled/zero-gapped wire vocabulary alive. Old sessions return
  `UnsupportedFormat`, old spool files start a fresh ring, and 4488-byte frames
  are rejected.
- **Unbounded or dynamic `std::string` labels.** Breaks the fixed POD
  `MetricFrame` contract and allocates on recording/harvest paths.
- **Use `Counter` deltas for absolute observations.** Cannot represent resets,
  probes, or host samplers without bridge-side state and fabricated deltas.
- **Add a global atomic sequence for multi-threaded `last_value`.** Adds
  cross-core contention on the recording hot path; documented slot-order
  approximation keeps the single-threaded bridge path exact.
- **Add Prometheus escaping/named-label rules.** Prometheus exposition was
  retired in ADR 0100; only the generic reserved canonical keys remain.
- **Keep legacy v2 video fallback while bumping format.** The format break is
  wholesale: there is one current layout and no fallback decode path.

## Verification

- Static/spec gates: strict change and specs validation, build-budget,
  public-surface, architecture-docs facts, scenario map, traceability, ratchet,
  docs-link, layering, detail-privacy, link-graph, definitions-support,
  header-closure and `scripts/run-quality-gates.sh`.
- Fixture/equivalence checks: refreshed COM and COM-free configure baselines,
  build-budget/header-cost metadata, recorder/export v4 fixtures.
- Build/test checks: targeted metrics/com/recorder/export/metricsd tests in
  Debug and Release, both coverage tiers and the sequential eight-cell test
  matrix in `-j 64` mode.
- Expected facts after archive: 19 modules, 632 headers (579 public + 53 detail),
  272 `src/` `.cpp`, 20 CLI tools, 212 capabilities, 1 693 requirements,
  4 978 scenarios, 100 ADRs, 389 archived changes, `public_headers` 579,
  `header_ratio` 1.3721.
