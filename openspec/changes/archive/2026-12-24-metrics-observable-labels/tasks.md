# Tasks

Breaking metrics prerequisite for pass 12. No production hot-path regression,
no COM/Rust dependency in `nexigen::metrics`, no compatibility reader for old
`MetricFrame`/`.nxrec`/spool data, and no threshold/floor lowering. Heavy
builds/tests/coverage/matrix run sequentially with `-j 64`; never in parallel
(AGENTS.md).

## 0. Baseline and contract inventory

- [x] 0.1 Confirm current facts with `python3 cmake/check_architecture_docs.py --root . --show-facts` and ensure `retire-prometheus-exposition` is applied first (Prometheus renderer/HTTP/aggregator gone, `header_ratio` baseline updated by ADR 0100). Record all pinned layouts/descriptors/tests: `MetricIdentity`, `MetricRecord`, `MetricFrame`, `StatisticsSnapshot`, `kFormatVersion`, `kTelemetrySpoolMaxPayload`/`Version`, `builtin_schemas`, recorder/export tests, configure fixtures. Stop/report unexpected overlap with dirty files.

## 1. Public contracts and metrics module

- [x] 1.1 Add `include/nexigen/contracts/metric_labels.hpp` with named constants (`max_metric_labels=8`, key/value length/capacity constants), `MetricLabels`, canonical/reserved-key validation, conversion/format/JSON in `src/contracts/metric_labels.cpp` (added to `src/contracts/CMakeLists.txt`). Verify hostile JSON, duplicate/empty/overlong/reserved keys, canonical sorting, no-magic-literal layout tests.
- [x] 1.2 Embed `MetricLabels` in `MetricIdentity`, update `MetricIdentity::to_string`/JSON/formatter; add labels to `Meter::create_*` (trailing optional parameter) and `ProviderInstrumentRequest`/registry slot copy; change duplicate uniqueness to `(meter_name, metric_name, labels)` and add labels-aware `find_metric` overload. Update Doxygen/spec notes; run `clang-format -i`.
- [x] 1.3 Add `include/nexigen/metrics/observable_counter.hpp` and `MetricKind::ObservableCounter` (append-only; `metric_kind_count=7`, EnumTraits/JSON/formatter), `Meter::create_observable_counter<ValueType>` for `uint64_t`/`double`, `ScalarValue`/record harvest/value mapping, `MetricProviderConfig::max_observable_counters` (default 64) validation/registry block/JSON/diagnostics. Verify single-threaded exact observe, policy/kind layout, capacity exhaustion, serialization/hostile JSON, latency/allocation gates.
- [x] 1.4 Add `last_value` to `StatisticsSnapshot`, `WelfordState`/`StatsBank` and `DescriptiveStatistics` read/snapshot/harvest/JSON/to_string: exact SingleThreaded/Cumulative/ResetOnRead semantics (empty window `count==0`/last=0), ignored non-finite not updating last, documented approximate MT slot-order semantics without global hot-path atomic. Add conversion/JSON/hostile tests.
- [x] 1.5 Add `MetricValidity`/`MetricGapReason` public headers with conversion/format/JSON, add the five gap fields to `MetricRecord` before the union, include them in JSON/JSONL/to_string/type-safe accessors; pin exact sizes/offsets for `MetricLabels`, `MetricIdentity`, `MetricRecord`, `MetricFrame` (~5664 B) with constants/`static_assert`. Update `MetricIdentity`/`MetricRecord`/`MetricBatchSnapshot` JSON readers for hostile input.
- [x] 1.6 Add explicit `Iceoryx2MetricSink::publish_frame`/`publish_batch` API sharing publisher/spool/notifier with `on_event`; keep `publish_unchanged`/provider path unchanged; tests for valid/gap frames, spool buffer/replay, notify semantics, no concurrency race under single-threaded bridge use.

## 2. Recorder, spool, and consumers

- [x] 2.1 Update `builtin_schemas` `nexigen.metrics.MetricFrame` descriptor (labels keys/values/count, gap fields, `last_value`, new offsets) and descriptor `version=2`; update `recorder_codec_test` pins (`sizeof(MetricFrame)`, offsets, descriptor field checks). Run `clang-format -i`.
- [x] 2.2 Bump `kFormatVersion` to 4 and remove legacy `<4` acceptance/v2 video fallback from `SessionManifest::validate()`/read paths; ensure `SessionReader`/`SessionTail`/`nexigen-export` reject old sessions with `UnsupportedFormat` and decode only new labels/gap/statistics layout. Update recorder/export/rollback tests and docs.
- [x] 2.3 Bump `kTelemetrySpoolMaxPayload` to 8192 and `kTelemetrySpoolVersion` to 2; update `SpooledFrame`/static_asserts, open/scan/read compatibility so old spool files start a fresh ring, and tests for new payload size/old-version rejection; update spool-related docs/specs (coordinate with `platform-daemon-observability`).
- [x] 2.4 Update `metricsd` history/JSON tests and any producer/fixture that constructs `MetricFrame`/`MetricRecord`; ensure labels, validity/gap, and statistics `last_value` round-trip through JSONL and hostile input is unchanged. Update configure-equivalence fixtures and build-budget/header-cost sample metadata if needed.
- [x] 2.5 Add ADR 0101 (Accepted, 2026-12-24) recording labels/ObservableCounter/gap/last_value, breaking format 4/spool 2 and rejected compatibility alternatives; update `quality/build-budget.tsv` `public_headers`/`header_ratio` with exact measured values and `docs/adr/README.md`; update active architecture/metrics/recorder/export docs and GLOSSARY/GLOSSARY_RUS; leave historical ADRs/archive/explorations untouched.

## 3. Verification and closeout

- [x] 3.1 Add all new/changed scenarios to tests with `@scenario` bindings; regenerate `quality/scenario-map.tsv`, update risk metadata only as required by measured counts, keep all coverage/ratchet floors and risk floors intact. Document the four new public headers and symbols in Doxygen (`/// @brief`, `@param`, `@return`, `@tparam`).
- [x] 3.2 Run sequential static gates: `clang-format --dry-run --Werror`; `openspec validate metrics-observable-labels --strict`; `openspec validate --all --strict`; `check_build_budget.py` + self-test; `check_public_surface.py`; `check_architecture_docs.py` + self-test/change facts; `gen_scenario_map.py --check` + self-test; `check_traceability.py`; `check_ratchet.py`; `check_docs_links.py`; `check_layering.py`; `check_detail_privacy.py`; `check_link_graph.py`; `check_definitions_support.py`; `check_header_closure.py`; `tests/quality/spec_consistency_test.py`; `scripts/run-quality-gates.sh`.
- [x] 3.3 Build/test sequentially with `-j 64`: targeted metrics/com/recorder/export/metricsd tests in Debug/Release, configure-equivalence fixtures, both coverage tiers (`validate.sh --tier coverage`, `--tier coverage-com`), and canonical eight-cell `scripts/run-test-matrix.sh -j 64`; all pass with zero new skips. Verify Release latency/allocation gates and no hot-path allocation/lock regression.
- [x] 3.4 Closeout after review/archive: `graphify update .` (after code/doc changes), archive the change, verify expected facts/amendment (new headers/requirements/capabilities/ADR/archived count and measured `public_headers`/`header_ratio`), `check_architecture_docs.py --check-change-facts`, `openspec validate --specs --strict`/`--archived --strict`, scenario map/ratchet checks, and report clean/dirty status if no commit was requested.

## Fact amendment

See [amendment.md](amendment.md).
