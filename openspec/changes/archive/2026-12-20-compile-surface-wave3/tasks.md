# Tasks

Build/test/measure sequentially with `-j 64`; never run heavy builds, coverage,
or the matrix in parallel (AGENTS.md). Use release flags for the header-cost
sample, preserve all public behavior and diagnostics, and do not add new
headers, support headers, `.cpp` files, modules, ranks, edges, targets or
exclusions.

## 0. Baseline and prototype

- [x] 0.1 Confirm the tree is clean at `ea36ff4` with no active changes; record
  in `docs/adr/0059-compile-surface-wave3.md`: 19 modules, 620 headers (567
  public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 522 requirements, 4 339 scenarios, 56 ADRs, 335 archived changes; build
  budget `public_headers` 567, `header_ratio` 1.421/1.422,
  `json_reach_share` 7.9 % (45/567), `json_direct_carriers` 16,
  `header_closure_over_50` 3, 35 header-cost samples. Record the current top
  `quality/header-cost.tsv` values from `proposal.md` and closure values from
  `cmake/header-closure-budget.tsv`.
- [x] 0.2 Prototype the include/helper split in a scratch copy (never commit
  scratch trees) and verify both COM and COM-free compile outcomes for touched
  headers/tests. Confirm graph metrics: `json_direct_carriers` 16 → 8,
  `json_reach_share` 7.9 → 1.8 % (10/567), `header_closure_over_50` stays 3,
  `public_headers` 567, `source_cpp` 249; inspect all 8 remaining direct
  carriers and record them as keepers. Verify JSON bytes/keys and behavior are
  unchanged and `from_json` remains absent for `Tracer`, `ScopedSpan` and
  `CompositeTraceSink`. If a prototype metric differs, record the exact
  measured value in ADR 0059 before changing budget cells.

## 1. Metrics declaration and compiled classification helper

- [x] 1.1 In `include/nexigen/metrics/metric_record.hpp`, change
  `<nlohmann/json.hpp>` to `<nlohmann/json_fwd.hpp>` without changing any
  declaration or moving any body (definitions are already in
  `src/metrics/snapshot_format.cpp`). Verify standalone/self compile through
  existing metrics tests and any consumer that calls `to_json`/`from_json` links
  `nexigen_metrics`.
- [x] 1.2 In `include/nexigen/metrics/instrument_helpers.hpp`, replace the
  inline `classification_json` parser construction with a declaration of a
  non-template writer helper taking `nlohmann::json&`, `MetricKind`,
  `ConcurrencyPolicy`, `AccessPolicy` and `ResetPolicy`, using `json_fwd` and
  no inline JSON construction. Define it in the existing
  `src/metrics/snapshot_format.cpp` with exactly the current keys and
  string/JSON values. Update the inline `to_json` bodies in
  `counter.hpp`, `gauge.hpp`, `state_gauge.hpp`, `descriptive_statistics.hpp`,
  `explicit_histogram.hpp` and `exponential_histogram.hpp` to call it; leave
  `make_record`/`append_classification` semantics unchanged. Verify
  `nexigen_metrics_tests` and metrics COM tests pass and JSON output matches.
- [x] 1.3 Add closure-budget rows in `cmake/header-closure-budget.tsv` for the
  touched metrics headers at measured values (prototype: `metric_record.hpp`
  13, `metric_snapshot.hpp` 17, `instrument_helpers.hpp` 18) and add newly
  parser-free metrics public headers to `cmake/json-free-headers.txt` (see
  task 5.1 for the complete expected set). Verify `check_header_closure.py`,
  `check_json_free.py` and `check_build_budget.py` parse.

## 2. Tracing parser-free record, tracer and sink headers

- [x] 2.1 In `include/nexigen/tracing/span_record.hpp`, switch to
  `<nlohmann/json_fwd.hpp>` and `<nexigen/core/enum_engine.hpp>`. Replace the
  inline `SpanAttributeType` ADL `to_json`/`from_json` definitions with
  declarations and define them in existing `src/tracing/vocabulary_json.cpp`
  using `core::mandate::enum_to_json`/`enum_from_json` and a parser include in
  that `.cpp`. Preserve exact spelling, non-throwing under
  `JSON_NOEXCEPTION=1`, unknown-value behavior and ADL discoverability. Verify
  tracing vocabulary tests and add/strengthen `SpanAttributeType` JSON cases in
  existing tests if not already covered.
- [x] 2.2 In `tracing/tracer.hpp`, `tracing/scoped_span.hpp` and
  `tracing/composite_trace_sink.hpp`, switch to `<nlohmann/json_fwd.hpp>`.
  Declare non-template compiled diagnostic writers in a tracing `detail`
  namespace (taking `nlohmann::json&` plus scalar/string/typed values, not
  complete parser types) and define them in existing
  `src/tracing/record_format.cpp` with the exact current JSON objects
  (`{"scope": ...};` `{"name","kind","status","active"};`
  `{"type":"CompositeTraceSink","members":...}`). Keep the existing inline
  `to_json` templates and formatter specializations delegating to the helpers;
  deliberately add no `from_json` for these factory-bound types. Verify
  tracing tests in COM and COM-free trees link and produce identical JSON.
- [x] 2.3 Add closure-budget rows for touched tracing headers at measured
  values (prototype `span_record.hpp` 9, `tracer.hpp` 16,
  `scoped_span.hpp` 14, `composite_trace_sink.hpp` 16) and add all newly
  parser-free tracing public headers to `cmake/json-free-headers.txt`; verify
  `check_json_free.py` and tracing tests.

## 3. App settings, logging config and exec include trim

- [x] 3.1 Move the inline `detail::read_supervision_string`,
  `read_claim_interval`, `read_claim` and `from_json(SupervisionSettings&)` /
  `from_json(Claim&)` bodies from `include/nexigen/app/supervision_settings.hpp`
  into existing `src/app/supervision_settings.cpp`; declare `from_json`
  overloads in the header, leave `to_json`/`load_supervision_settings` as
  declarations and switch the header to `<nlohmann/json_fwd.hpp>`. Preserve
  all-or-nothing field updates, unknown-field handling, diagnostics, null/typed
  rejection and non-throwing behavior exactly. Run the app settings tests and
  add/strengthen existing hostile/partial JSON cases where needed.
- [x] 3.2 In `include/nexigen/logging/log_daemon_config.hpp`, switch
  `<nlohmann/json.hpp>` to `<nlohmann/json_fwd.hpp>` (its JSON definitions
  already live in `src/logging/log_daemon_config.cpp`). Verify the logging
  config/daemon tests and COM tests unchanged.
- [x] 3.3 In `include/nexigen/exec/instance/detail/instance_stop.hpp`, replace
  `#include <nexigen/exec/instance/instance_lifecycle.hpp>` with
  `#include <nexigen/exec/resource/resource_metadata.hpp>` (keep
  `terminated_by.hpp`/`result.hpp` and the existing `.cpp` includes). Verify
  standalone inclusion and `nexigen_instance_stop_tests`/instance I/O tests in
  both modes. Add a closure-budget row for
  `exec/instance/detail/instance_stop.hpp` at measured value (prototype 7) and
  update its stale sample reason (prototype remove “109”).
- [x] 3.4 Confirm transitively parser-free status for
  `app/app_settings.hpp`, `app/supervision_channels.hpp`,
  `app/detail/application_impl_definitions.hpp`,
  `app/detail/telemetry_core_impl.hpp`, `app/detail/application_impl_state.hpp`,
  `exec/control/execution_manager_metrics.hpp` and
  `exec/control/execution_manager_metric_sink.hpp`; add the public ones to
  `cmake/json-free-headers.txt`. Audit remaining `exec`/`hub` headers
  (`execution_time_monitor.hpp`, `suite_runtime_state.hpp`, `hub_tree.hpp`);
  measure closures/cost and record residual values in ADR 0059; do not make
  structure-only edits without measurable payoff.

## 4. Measurements, budgets and ADR 0059

- [x] 4.1 Create `docs/adr/0059-compile-surface-wave3.md` (Accepted,
  2026-12-19) before changing `quality/build-budget.tsv`, with baseline and
  prototype metrics, exact helper-split decisions per module, touched header
  set, budget/ceiling changes, residual keepers and floor, and an evidence
  section to fill after verification. The ADR must mention every changed budget
  metric name (`json_reach_share`, `json_direct_carriers`).
- [x] 4.2 Update `cmake/header-cost-sample.txt`: append
  `tracing/tracer.hpp`, `tracing/scoped_span.hpp`,
  `tracing/composite_trace_sink.hpp`, `metrics/instrument_helpers.hpp`,
  `app/supervision_settings.hpp` and `logging/log_daemon_config.hpp` as
  recorded heavy/helper samples (35 → 41 headers), update reasons/closure notes
  (including `instance_stop.hpp` and affected app/tracing/metrics notes), and
  update the sample-count prose in `docs/agents/quality-gates.md` (35 → 41).
- [x] 4.3 Update `quality/build-budget.tsv`: lower `json_reach_share` from
  `7.9 / 10.9` to the final measured one-decimal share (prototype `1.8 / 1.8`)
  and `json_direct_carriers` from `16 / 16` to the final measured count
  (prototype `8 / 8`), with `adr` cell
  `0059-compile-surface-wave3.md`. Leave `public_headers` 567, `header_ratio`
  1.422, `header_closure_over_50` 3 (dated target unchanged), and the
  report-only `incremental_p95_ms` row unchanged. Run
  `python3 cmake/check_build_budget.py --root .`; if a row differs from the
  prototype, record the exact value in ADR 0059 and in the spec delta scenario
  where it states the floor.
- [x] 4.4 Build/measure the release COM tree and run
  `python3 cmake/measure_header_cost.py --build-dir build-release-com
  --runs 3 --output quality/header-cost.tsv` (or the repository equivalent).
  Record before/after closure/median/p95 for `span_record`, `metric_snapshot`,
  `instance_stop`, `application_impl_definitions`, `telemetry_core_impl`, the
  six newly sampled headers and every other sample's drift; all maxima must be
  below the 5 000 ms hard bound. If a sample shows unexplained regression,
  re-measure on a quiet host and diagnose before committing; never relax the
  bound. Record actuals in ADR 0059.

## 5. Spec, JSON-free list, docs and traceability

- [x] 5.1 Add the 35 newly parser-free public headers (the exact list from
  the prototype: 3 app, 2 exec-control metrics, 1 logging, 17 metrics, 12
  tracing headers; see `design.md` D4) to `cmake/json-free-headers.txt`; keep
  existing entries, no duplicates/stale paths. Run
  `python3 cmake/check_json_free.py --root .` and the JSON-free self-test.
- [x] 5.2 Keep the spec delta at
  `openspec/changes/compile-surface-wave3/specs/quality/json-out-of-line/spec.md`
  (one added requirement, three scenarios) consistent with the final code and
  the exact measured floor; run
  `openspec validate compile-surface-wave3 --strict`.
- [x] 5.3 Update `docs/agents/quality-gates.md` (JSON reach 7.9 → measured
  1.8 %, direct carriers 16 → 8, new 8-carrier floor/remaining keepers, sample
  count 41, closure budgets), `docs/agents/architecture-rules.md` refinement
  log with the compiled diagnostic-helper rule and wave summary,
  `docs/architecture.md` (metrics/tracing/app/exec compile-surface notes and
  facts), `docs/project-brief.md`, both project-overview articles,
  `quality/traceability.tsv` notes for `quality/json-out-of-line` and affected
  modules, and `CHANGELOG.md`. If the Russian article changes, run
  `python3 scripts/regenerate-rus-docs.py` for the paired `.doc`. Run
  `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_vocabulary.py`.

## 6. Verification, archive and facts

- [x] 6.1 Run targeted tests/gates sequentially: `nexigen_tracing_tests`,
  `nexigen_tracing_com_tests`, `nexigen_metrics_tests`,
  `nexigen_metrics_com_tests`, `nexigen_app_tests`,
  `nexigen_app_runtime_com_tests`, `nexigen_logging_tests`/COM logging tests,
  `nexigen_instance_stop_tests`, `nexigen_instance_io_tests`, app settings and
  packaging smoke/install surface where relevant, plus
  `check_json_free`, `check_build_budget`, `check_header_closure`,
  `check_public_surface`, `check_detail_privacy`, `check_layering`,
  `check_link_graph`, `check_rtti_policy`, `check_complexity --threshold 15`,
  `check_architecture_docs`, `check_traceability`, `check_vocabulary` and
  `scripts/run-quality-gates.sh`. Confirm no new headers/modules/edges/targets/
  `.cpp` and unchanged public surface (567).
- [x] 6.2 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com`) to verify
  moved/edited code keeps all floors green; add existing-suite coverage cases
  only if a touched branch moves below a floor. Then run the full sequential
  eight-cell matrix `scripts/run-test-matrix.sh -j 64`; all eight cells PASS,
  zero failures, named skips only. Record evidence (revision, date/host,
  commands, environment, times/counts, skips) in ADR 0059/design and
  CHANGELOG; do not commit generated logs.
- [x] 6.3 Inspect `git diff --name-status` for planned files only (no new
  headers/`.cpp`/fixtures unless required and recorded); run
  `openspec validate compile-surface-wave3 --strict`, `graphify update .`,
  archive the change, then
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  second `--write` is clean. Confirm facts after archive: headers 620 (567
  public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20 unchanged;
  capabilities 198; requirements 1 522 → 1 523; scenarios 4 339 → 4 342; ADRs
  56 → 57; archived changes 335 → 336. Run `--check-change-facts` on the
  archived change and verify `openspec validate --archived` stays green.
  _Historical planning target: the ADR/archive deltas above predate the sibling
  `coverage-debt-wave2` archive (ADR 0058) landing in the shared tree before
  this change was archived. The final recorded facts are ADRs 57 → 58 and
  archived changes 336 → 337 (see archived `expected-facts.tsv` and ADR 0059);
  requirements/scenarios and all other counts are unchanged._

## Workflow follow-up

- Residual compile-surface debt: the three public headers over closure 50
  (`app/application_events.hpp`, `logging/iceoryx2_logger.hpp`,
  `hw/can/com/virtual_can_driver.hpp`), the 8 intentional JSON keepers, and
  remaining heavy support headers (`app/detail/application_impl_definitions.hpp`,
  `app/detail/telemetry_core_impl.hpp`, `synchro/detail/*_impl.hpp`) are
  separate future waves with their own measurement and ADR. Do not mix them
  into coverage wave 2.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
