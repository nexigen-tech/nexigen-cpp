# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). No retry masking, filters, lowered thresholds or unreviewed budget increases are
allowed. Update Doxygen comments in every touched/added `include/` header. Do not change module
ranks, edges, targets or Mermaid module graph; `docs/architecture.md` gets the metrics
declaration/support note and refreshed facts only.

## 0. Prototype, measurements and contract design

- [x] 0.1 Record baseline closure counts and standalone include costs (`--runs 3`, release
  flags) for `metrics/meter.hpp` (currently closure 35 / 3269.9 ms median), `metrics/metric_provider.hpp`
  (closure 48), `app/detail/telemetry_core_impl.hpp` (closure 126 / ~3887 ms same-session in
  ADR 0047), `app/detail/application_impl_definitions.hpp` (closure 180 / 4536.1 ms), and the
  planned `metrics/detail/meter_impl.hpp` prototype; confirm targets (closure ≤20 / ≤30 / ≤105
  / ≤160 / ≤60; median ≥60% lower meter, ≥20% lower telemetry_core_impl, ≥15% lower
  application_impl_definitions; provider sampled median materially lower) or stop and record
  why. Note `metrics/meter.hpp` is already in `cmake/header-cost-sample.txt`; plan the
  `metric_provider.hpp`/`telemetry_core_impl.hpp` sample additions.
- [x] 0.2 Prototype the declaration/support split in a scratch copy and verify it preserves
  public signatures, default template policy parameters, `MeterPasskey` friend rules,
  `sizeof(Meter)` static assertion, `Meter::create_*` behavior, provider worker/lock/quiescence
  ordering, diagnostics/JSON output, single aligned registry block semantics and zero
  allocations during creation/harvest; confirm declaration-only TUs compile and creation TUs
  fail without the support header. Do not commit scratch copies.

## 1. Metrics declaration surfaces and definitions support

- [x] 1.1 Refactor `include/nexigen/metrics/meter.hpp` into a declaration surface: keep
  `MeterPasskey`, free `to_string`, `Meter` (deleted copy/move, `identity()`, `to_string()`,
  all six `create_*` template declarations with defaults, private `create_instrument`
  declaration, friend `MetricProvider`), `std::formatter<MeterPasskey>`; forward-declare the
  six concrete instrument class templates (no repeated default template args) and include
  only lightweight identity/policy/core-result/concept/standard headers needed by declarations
  (no concrete instrument headers, no `metric_snapshot.hpp` umbrella). Move concept
  `static_assert`s needing complete instruments to `src/metrics/instrument_assertions.cpp` (or
  the support header) without losing guarantees; preserve all public API signatures/defaults.
- [x] 1.2 Refactor `include/nexigen/metrics/metric_provider.hpp` into a declaration surface
  over opaque `detail::MetricProviderImpl` state: keep public API, `worker_stack_size`, deleted
  copy/move, template sink constructors and `bind_diagnostics(L&)` inline delegating to
  private non-template constructor/method, and declarations of non-template methods; move all
  inline state (config, pools, block pointers, records/occupied arrays, mutexes, condition
  variable, atomics, `WorkerThread`, destructor body) into
  `detail::MetricProviderImpl` in `src/metrics/provider.cpp` and define all non-template
  `MetricProvider` methods/destructor there (no new `.cpp` required; `source_cpp` stays 247).
  Remove unnecessary heavy includes from the header (standard mutex/thread/atomic/
  condition-variable, `runtime/{thread_management,worker_thread}.hpp`, `instrument_helpers.hpp`,
  `metric_snapshot` umbrella and concrete instruments where legal); keep declarations
  standalone-compilable and preserve exact lock order, worker lifetime/affinity, diagnostics,
  quiescence, JSON/to_string and the single aligned registry allocation semantics. Add narrow
  private non-template provider hooks/accessor if needed for Meter factory definitions without
  exposing impl state in installed headers.
- [x] 1.3 Create `include/nexigen/metrics/detail/meter_impl.hpp` (COM-free installed definitions
  support, not public API): include concrete instrument headers and lightweight provider
  declaration/private hooks, and define `Meter::create_instrument` plus all six
  `Meter::create_*` template bodies verbatim from `metric_provider.hpp` (same `MetricKind`,
  validation order, bounds/scale checks, placement construction with `MeterPasskey`, identity
  wiring, lock/publication ordering, error codes). Keep `MeterPasskey` construction private to
  `Meter` and preserve `sizeof(Meter)`/concept guarantees. Update all in-tree consumers that
  instantiate `create_*` (metrics/provider/instrument assertion units, `src/canopen/
  observability/detail/runtime_metrics.cpp`, `include/nexigen/app/detail/*` support headers
  where needed, tests/metrics/synchro/canopen, examples/metrics and
  examples/diagnostics/ex_stopwatch_histogram, packaging consumer) to include
  `nexigen/metrics/detail/meter_impl.hpp`; leave declaration-only consumers (for example
  synchro headers) on the lightweight declarations. Add/register positive declaration-only and
  negative missing-support compile/link probes under `tests/metrics/` and wire them in
  `tests/CMakeLists.txt`/traceability as appropriate.

## 2. Telemetry floor, budgets and packaging

- [x] 2.1 Re-measure and, if needed, legally trim remaining heavy includes in
  `app/detail/telemetry_core_impl.hpp` (e.g. concrete settings/sink headers not needed by its
  declarations; consider lightweight split of `metrics_settings.hpp` only if behavior/API stays
  identical) so the lighter meter/provider declarations reduce the 126-header floor and the
  median include cost; verify no behavior/semantics change in telemetry/app. Lower/add budgets
  in `cmake/header-closure-budget.tsv`: rows for `metrics/meter.hpp` (≤20),
  `metrics/metric_provider.hpp` (≤30), `metrics/detail/meter_impl.hpp` (≤60),
  `app/detail/telemetry_core_impl.hpp` (≤105/measured), and lower
  `app/detail/application_impl_definitions.hpp` 180 → measured (≤160); keep all existing
  budgets passing. If a target is blocked, record measured floor/rationale in ADR 0050 rather
  than hiding includes or lowering below measured.
- [x] 2.2 Add `metrics/detail/meter_impl.hpp` to `src/metrics/CMakeLists.txt` private sources
  and root `CMakeLists.txt` install rules for both COM modes under
  `include/nexigen/metrics/detail`; verify `check_detail_privacy`, `check_public_surface`
  (567 public), `check_layering`, `check_link_graph` (19/68/32, 0 baseline),
  `check_json_free`, `check_rtti_policy`. Update `tests/packaging/smoke_test.sh` and
  `tests/quality/install_surface_test.py` to the nine documented support headers (metric
  support present in both COM modes; three COM-free support headers in both, all nine in COM;
  only documented details allowed), and add a `tests/packaging/consumer/metrics_meter.cpp`
  consumer/target using installed `metrics/detail/meter_impl.hpp` to create counter/gauge/
  histogram and verifying behavior. Update `docs/agents/architecture-rules.md` rules 3.6/7.2
  (nine support headers: three COM-free supported in both modes and six COM-only, all nine in a
  COM build) and Refinement log,
  `docs/agents/quality-gates.md` detail-privacy/packaging support notes, and
  `docs/architecture.md` metrics declaration/support note.
- [x] 2.3 Update `cmake/header-cost-sample.txt` to add `metrics/metric_provider.hpp` and
  `app/detail/telemetry_core_impl.hpp` as recorded heavy samples (adjust the fixed-sample count
  note in `docs/agents/quality-gates.md` if it states 30), re-measure `quality/header-cost.tsv`
  with `cmake/measure_header_cost.py` on a release build (`--runs 3`), record before/after
  closure/median/p95 for the target headers and confirm other samples do not regress beyond
  run drift. Keep `quality/build-budget.tsv` unchanged unless a measured row genuinely needs
  adjustment; if any ceiling/target/date changes, follow ADR 0049 (ADR-backed row; no silent
  relaxation) and record it in ADR 0050. Update `tests/quality/fixtures/configure-baseline-{
  com,nocom}.tsv` if the new private metrics header changes the `SOURCES` dump, and verify
  `nexigen_configure_equivalence` in both modes.

## 3. ADR, docs, verification and archive

- [x] 3.1 Write `docs/adr/0050-metrics-meter-compile-surface.md` with the prototype and
  measured before/after closure/median/p95 table for `metrics/meter.hpp`,
  `metrics/metric_provider.hpp`, `metrics/detail/meter_impl.hpp`,
  `app/detail/telemetry_core_impl.hpp` and `app/detail/application_impl_definitions.hpp`, the
  declaration/support/packaging decision (nine support headers), budget changes, provider
  opaque-state/allocation evidence, honestly noted missed targets if any, and links to
  ADRs 0018/0046/0047/0048/0049. Update `CHANGELOG.md` with an Unreleased entry; update
  `quality/traceability.tsv` notes/tests for new probe/consumer identifiers if added and sync
  `openspec/specs/metrics/metric-provider/spec.md` + `packaging/spec.md` via archive.
- [x] 3.2 Run targeted verification: metrics unit/allocation/compile-surface/negative probes,
  `nexigen_app_tests`/telemetry core/custom policy probes, packaging smoke + installed meter
  consumer in COM and COM-free, examples using Meter, `nexigen_configure_equivalence` both
  modes, `nexigen_rtti_gate` both modes, `scripts/run-quality-gates.sh`,
  `check_header_closure`, `check_build_budget` (no un-ADR'd relaxations),
  `check_detail_privacy`, `check_public_surface` (567), `check_layering`, `check_link_graph`,
  `check_json_free`, `check_architecture_docs`, `check_traceability`, `check_vocabulary`,
  `check_ratchet`, and coverage tiers `scripts/validate.sh --tier coverage` and
  `--tier coverage-com --j 64` (sequential, `-j 64`). Confirm installed public headers still
  self-compile and `nexigen_app_custom_*`/telemetry probes pass.
- [x] 3.3 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
  (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including COM and COM-free configurations, via
  `scripts/run-test-matrix.sh -j 64` on the final change tree (all eight cells sequentially, no
  concurrent heavy jobs). Record in `design.md` "Recorded evidence" the tested revision
  (`git rev-parse HEAD` plus applied change working-tree state), date/host, exact command and
  whether `NEXIGEN_ICEORYX2_SOURCE_DIR` was set (plus path), per-cell configure/build/ctest wall
  times and passed/failed/skipped totals with named skips, all eight `PASS` and zero failures.
  If any cell is red, diagnose/fix root cause; never retry/filter/lower flags or thresholds.
  Do not commit generated logs/summary.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (no unexpected module/target
  changes; public headers stay 567, total 617 = 567 + 50, source_cpp 247, nine support headers);
  run `openspec validate metrics-meter-compile-surface --strict`, `graphify update .`, archive
  the change, then run `python3 cmake/check_architecture_docs.py --root . --write` and verify
  only expected fact cells change (`requirements 1503 -> 1504`, `scenarios 4285 -> 4289`,
  `adrs 48 -> 49`, `archived_changes 316 -> 317`, `headers_total 616 -> 617`,
  `headers_detail 49 -> 50`; `headers_public 567`, modules 19, source_cpp 247 unchanged). Update
  any module table header count that the architecture-docs gate reports for `metrics` (+1);
  run `--write` again (no changes), check mode, and verify `openspec validate --archived
  --strict` marks `2026-12-17-metrics-meter-compile-surface` valid (frozen older incomplete
  archives untouched).

## Workflow follow-up

- Keep this change focused on the metrics declaration/provider seam and the telemetry/app
  compile-floor reduction; do not mix in P3-30 hub decomposition or GUI/exec work. If a future
  change needs another metrics definitions-support header or changes provider state layout,
  update `docs/agents/architecture-rules.md`, packaging support set and closure budgets with
  the same ADR/probe evidence.
- After archive, the next architecture step in the roadmap is P3-30 `hub/http_server.cpp`
  decomposition unless the recorded telemetry floor shows a higher-priority follow-up.
