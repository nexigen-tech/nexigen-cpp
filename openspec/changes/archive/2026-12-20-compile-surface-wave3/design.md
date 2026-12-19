# Design

## Context

See `proposal.md` for the baseline measurements, affected headers and the
measured sample table. The change is a compile-surface wave only: runtime
behavior, public API, diagnostics text, JSON shape and formatter output must be
identical.

The pattern is an extension of the existing out-of-line JSON rule:

- A non-template pair already declares with `<nlohmann/json_fwd.hpp>` in the
  header and defines in the owning module's `.cpp` (ADR 0032).
- The remaining avoidable parser carriers are inline templates/helpers that
  write diagnostics to `nlohmann::json`. Their bodies cannot be moved wholesale
  into `.cpp` without losing the template API, but they can **delegate** to a
  non-template helper compiled in the owning module library. The header needs
  only the forward declaration of `nlohmann::json`, and the helper takes the
  typed values (or `std::string_view`/scalars) and writes the same object.

The existing module libraries already own the relevant compiled units, so this
wave adds no header, support header, `.cpp`, module, rank, edge or target.

Prototype graph result (to be verified in the implementation tree before
committing budgets; the graph transformations are deterministic):

| Metric | Before | After (prototype) |
|---|---:|---:|
| `json_direct_carriers` | 16 / 567 | 8 / 567 |
| `json_reach_share` | 7.9 % (45 / 567) | 1.8 % (10 / 567) |
| `header_closure_over_50` | 3 | 3 (out-of-scope public headers unchanged) |
| `public_headers` | 567 | 567 |
| `source_cpp` | 249 | 249 |
| `headers_total` | 620 (567 + 53) | 620 (567 + 53) |

The 8 remaining direct carriers are intentional keepers: the template/helper
headers under `chrono/composite_sink.hpp`, `core/{enum_traits,json_field,pch,
settings_io}.hpp`, `exec/instance/instance_file_io.hpp` and
`runtime/{thread_spec_settings_json,worker_thread_json}.hpp` (plus their
transitive header users). The remaining 10 reachable public headers are those
that transitively include `exec/instance/instance_file_io.hpp` or `runtime`
JSON helpers. They are recorded honestly as the new floor; no exclusion is used
to shrink the metric.

## Goals / Non-Goals

**Goals:**

- Remove the full JSON parser from the declaration/diagnostic include chains of
  `tracing`, `metrics`, `app/settings`, `logging/log_daemon_config` and the
  `exec/instance/detail/instance_stop.hpp` sample without adding compiled units
  or public headers.
- Preserve byte-identical JSON and formatter output, non-throwing
  `JSON_NOEXCEPTION=1` behavior, and the factory-bound `to_json`/no-`from_json`
  contract for `Tracer`, `ScopedSpan`, `CompositeTraceSink` and other live
  handles.
- Lower the JSON reach/direct-carrier ceilings and targets in the same change,
  add the newly parser-free headers to `cmake/json-free-headers.txt`, add
  closure budgets for touched headers, and record measured sampled include cost
  honestly in ADR 0059 / `quality/header-cost.tsv`.
- Update the `quality/json-out-of-line` spec and architecture/quality docs.

**Non-Goals:**

- Do not reduce `header_closure_over_50` from 3 in this change; its three
  remaining public headers (`app/application_events.hpp`,
  `logging/iceoryx2_logger.hpp`, `hw/can/com/virtual_can_driver.hpp`) need
  separate declaration-surface decisions.
- Do not convert the intentional keepers (`enum_traits`, `json_field`, `pch`,
  `settings_io`, `runtime/*_json`, `exec/instance/instance_file_io`), add a
  new public header/support header, or move a pair into a companion header.
- Do not change `hub`/`exec` decomposition or other headline architecture;
  `hub` headers are already JSON-free and small. Audit them in the measurement
  and record residual cost rather than forcing unrelated splits.
- No runtime/hot-path/behavior changes, no threshold relaxation, no new
  exclusions, no new CTest targets unless unavoidable (prefer assertions in
  existing unit tests).

## Decisions

### D1. Metrics: declaration-only JSON and compiled classification helper

- `include/nexigen/metrics/metric_record.hpp` changes
  `#include <nlohmann/json.hpp>` to `#include <nlohmann/json_fwd.hpp>`.
  `to_json`/`from_json`/`from_json_sink_record` are already out-of-line in
  `src/metrics/snapshot_format.cpp`; no definition moves.
- `include/nexigen/metrics/instrument_helpers.hpp` keeps `make_record` and
  `append_classification` inline (no parser) and replaces the inline
  `nlohmann::json classification_json(...)` constructor with a declaration of
  a non-template helper (for example
  `void write_classification_json(nlohmann::json&, MetricKind, ConcurrencyPolicy,
  AccessPolicy, ResetPolicy) noexcept;`) using `json_fwd`. Define it once in
  `src/metrics/snapshot_format.cpp` with the exact current initializer keys
  (`kind`, `concurrency`, `access`, `reset`, each rendered with the existing
  `to_string` vocabulary). Update the inline `to_json` methods in `counter.hpp`,
  `gauge.hpp`, `state_gauge.hpp`, `descriptive_statistics.hpp`,
  `explicit_histogram.hpp` and `exponential_histogram.hpp` to call the helper
  with the template's static policy pair values instead of assigning
  `classification_json(...)`; the emitted JSON must be byte-identical.
- Add closure-budget rows for the touched public headers using measured
  closures (prototype: `metrics/metric_record.hpp` 13,
  `metrics/metric_snapshot.hpp` 17, `metrics/instrument_helpers.hpp` 18);
  concrete instrument headers remain protected by their existing lockstep
  closures or are added at measured values if appropriate. Keep the meter /
  meter_impl budgets unchanged.

### D2. Tracing: compiled enum and diagnostic-template helpers

- `include/nexigen/tracing/span_record.hpp` switches to
  `<nlohmann/json_fwd.hpp>` and `core/enum_engine.hpp`. Replace the inline
  `to_json(nlohmann::json&, SpanAttributeType)` and
  `from_json(const nlohmann::json&, SpanAttributeType&) noexcept` definitions
  with declarations (same ADL signatures) and define them in
  `src/tracing/vocabulary_json.cpp` using `core::mandate::enum_to_json` /
  `enum_from_json` and an explicit parser include in that `.cpp`.
- `tracing/tracer.hpp`, `tracing/scoped_span.hpp` and
  `tracing/composite_trace_sink.hpp` switch to `<nlohmann/json_fwd.hpp>` and
  keep their `to_json` template signatures. Add declarations in a tracing
  `detail` namespace for non-template compiled writers, e.g.:
  - `write_tracer_json(nlohmann::json&, std::string_view scope)`;
  - `write_scoped_span_json(nlohmann::json&, std::string_view name, SpanKind,
    SpanStatus, bool active)`;
  - `write_composite_trace_sink_json(nlohmann::json&, std::size_t members)`.
  Define them in the existing `src/tracing/record_format.cpp` (which includes
  the parser) with the exact current objects and no `from_json` for these
  factory-bound handles. Any static assertions / `std::formatter`
  specializations stay in the headers and remain unchanged.
- Verify the tracing public JSON tests (including malformed input and
  `JSON_NOEXCEPTION=1`) still pass; update docs/traceability if a new helper is
  mentioned.

### D3. App settings, logging config and exec include trim

- `include/nexigen/app/supervision_settings.hpp` moves its inline
  `detail::read_supervision_string`, `read_claim_interval`, `read_claim` and
  `from_json(SupervisionSettings&)` / `from_json(SupervisionSettings::Claim&)`
  bodies into existing `src/app/supervision_settings.cpp`, leaving
  declarations in the header and switching the header to
  `<nlohmann/json_fwd.hpp>`. Preserve exact all-or-nothing field merge,
  unknown-field handling, diagnostics and non-throwing behavior. Keep
  `load_supervision_settings` and `to_json` definitions in that same `.cpp`.
- `include/nexigen/logging/log_daemon_config.hpp` switches to
  `<nlohmann/json_fwd.hpp>`; `to_json`/`parse_log_daemon_config`/`from_json`
  are already compiled in `src/logging/log_daemon_config.cpp`.
- `include/nexigen/exec/instance/detail/instance_stop.hpp` replaces the
  `instance_lifecycle.hpp` umbrella include with
  `<nexigen/exec/resource/resource_metadata.hpp>` (it already includes
  `terminated_by.hpp` and `result.hpp`); its `.cpp` keeps including
  `instance_file_io.hpp` for the JSON exit-record implementation. No behavior
  change.
- After the metrics/tracing/app/logging changes, confirm
  `app/app_settings.hpp`, `app/supervision_channels.hpp`,
  `app/detail/application_impl_definitions.hpp`,
  `app/detail/telemetry_core_impl.hpp`, `exec/control/execution_manager_metrics.hpp`
  and related headers become parser-free transitively; add the public ones to
  `cmake/json-free-headers.txt` and record private support closures in the
  ADR.

### D4. Budgets, JSON-free list, sampled cost and ADR

- `cmake/json-free-headers.txt` gains every newly parser-free public header.
  The prototype set is the 35 headers: `app/{app_settings,supervision_channels,
  supervision_settings}.hpp`, `exec/control/{execution_manager_metrics,
  execution_manager_metric_sink}.hpp`, `logging/log_daemon_config.hpp`, the 17
  public `metrics` headers that stop reaching the parser (concrete instruments,
  sinks, concepts, `metric_*`, `instrument_helpers`), and the 12 public
  `tracing` headers that stop reaching it (including `span_record`, `tracer`,
  `scoped_span`, `composite_trace_sink`, sinks and `tracer_provider`). Verify
  the exact set with `check_json_free.py` after the edits; do not list a header
  that still reaches the parser.
- `quality/build-budget.tsv` lowers the shrink-only rows to the measured
  values: `json_direct_carriers` value/target 16 → 8 and `json_reach_share`
  value/target 7.9 → 1.8 % (prototype; update both to the exact final measured
  one-decimal value if it differs), citing
  `0059-compile-surface-wave3.md` in the `adr` cell. Keep `public_headers` 567,
  `header_ratio` 1.422, `header_closure_over_50` 3 and the report-only
  `incremental_p95_ms` unchanged. Because `check_build_budget.py` resolves the
  ADR file, create ADR 0059 (or at least the final ADR text) before running the
  gate with the changed cells.
- `cmake/header-cost-sample.txt` adds the affected heavy headers that are not
  yet sampled: `tracing/tracer.hpp`, `tracing/scoped_span.hpp`,
  `tracing/composite_trace_sink.hpp`, `metrics/instrument_helpers.hpp`,
  `app/supervision_settings.hpp`, `logging/log_daemon_config.hpp` (sample
  35 → 41), and corrects stale closure notes (notably `instance_stop.hpp`).
  Re-measure `quality/header-cost.tsv` on `build-release-com` with
  `cmake/measure_header_cost.py --build-dir build-release-com --runs 3` and
  record before/after closure, median and p95 for every changed/sampled header
  in ADR 0059. Hard bound remains 5 000 ms maximum; any unexplained sample
  regression stops the change (re-measure on a quiet host; do not relax the
  bound).
- Write `docs/adr/0059-compile-surface-wave3.md` with the baseline/prototype
  table, exact helper split per module, before/after graph metrics, sampled
  cost table, closure budgets, residual keepers/floor, no-new-file facts and
  verification evidence. The spec delta is
  `specs/quality/json-out-of-line/spec.md` (one added requirement, three
  scenarios).

## Verification

- `openspec validate compile-surface-wave3 --strict`; fact counts after
  archive: requirements 1 522 → 1 523, scenarios 4 339 → 4 342, ADRs 56 → 57,
  archived changes 335 → 336; headers 620 (567 + 53), `source_cpp` 249, modules
  19, CLI tools 20 unchanged.
  _Historical planning verification target: the ADR/archive deltas above
  predate the sibling `coverage-debt-wave2` archive (ADR 0058) landing in the
  shared tree before this change was archived. The final recorded facts are
  ADRs 57 → 58 and archived changes 336 → 337 (see archived
  `expected-facts.tsv` and ADR 0059); requirements/scenarios and all other
  counts are unchanged._
- Targeted tests: tracing/metrics/app/logging/exec existing suites, JSON
  round-trip and `JSON_NOEXCEPTION=1` tests, app settings partial merge,
  logging daemon config, instance stop/IO, and `nexigen_json_free_gate` +
  self-test.
- Static gates: `check_build_budget.py --root .`,
  `check_header_closure.py --root .`, `check_public_surface.py`,
  `check_detail_privacy.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`; verify no new
  headers/`.cpp` and unchanged public/module/target/edge counts.
- Release header-cost measurement recorded (`quality/header-cost.tsv`) with
  all samples below the 5 000 ms hard bound; run coverage tiers sequentially
  (`--tier coverage` and `--tier coverage-com --j 64`) and full sequential
  `scripts/run-test-matrix.sh -j 64` (eight cells PASS, zero failures).
- Update docs and regenerate paired Russian docs if edited; refresh facts with
  `check_architecture_docs.py --write` after archive and verify a second
  `--write` is clean.

## Recorded evidence

- Implementation note: in addition to the six concrete metrics instrument
  headers, `metrics/composite_metric_sink.hpp`'s write-only `to_json` template
  was delegated to the compiled `detail::write_composite_metric_sink_json`
  writer so the newly parser-free header remains standalone-compilable under
  `-Wtemplate-body` (verified by packaging smoke).
- Graph: `json_direct_carriers` 16 → 8, `json_reach_share` 7.9 % → 1.8 %
  (10 / 567), `header_closure_over_50` 3 → 3, `public_headers` 567,
  `source_cpp` 249, headers 620 (567 + 53). `cmake/json-free-headers.txt`
  holds 242 entries (+35); closure budgets pass 38 rows.
- Header-cost (release flags, 41 samples, 2026-12-20): all maxima below the
  5 000 ms bound (largest median 2 052.3 ms; largest p95/max 2 095.9 ms);
  converted samples dropped 28–43 % despite 5.8–38.3 % host drift on unchanged
  samples. Full table in ADR 0059.
- Targeted Debug COM-free checks 6/6 and Release COM checks 13/13 (including
  `nexigen_configure_equivalence`, `nexigen_install_surface_test`), packaging
  smoke install/public-header build/consumers pass, `scripts/run-quality-gates.sh`
  green.
- Coverage tiers (sequential, `-j 64`): non-COM 50/50 tests, 28 072 / 29 065 =
  96.6 % lines (branch 15 871 / 18 680 = 85.0 %); COM 156/156 tests,
  54 057 / 56 761 = 95.2 % lines (branch 27 449 / 33 765 = 81.3 %), `metrics`
  96.8 %, `tracing` 96.9 %, `com` 97.2 % (branch 87.4 %). The first COM pass
  reached metrics 96.5 % vs 96.6 % floor; two existing-suite serialization
  assertions covered the new double-gauge/exponential-scale writers and both
  tiers re-ran green without floor/exclusion changes.
- Full eight-cell matrix: all eight cells PASS, zero failures; named skips
  only (`can_vcan_smoke` all cells, `nexigen_install_surface_test` COM-free
  cells). Per-cell counts and walls are recorded in ADR 0059 and CHANGELOG.
