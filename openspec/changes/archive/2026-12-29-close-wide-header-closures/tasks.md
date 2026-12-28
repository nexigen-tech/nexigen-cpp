# Tasks

Close the last two public headers over closure 50 (`app/application_events.hpp`
63, `logging/iceoryx2_logger.hpp` 61) to ≤49 each with no budget increase,
lower `header_closure_over_50` 2 → 0, register both in the closure budget,
refresh header-cost evidence, and add capability/ADR 0132. No runtime/API/
schema/contract/hot-path change; new capability/records only. Heavy runs
sequential `-j 64`; full matrix final wave.

## 0. Baseline and include-graph inventory

- [x] 0.1 Confirm clean baseline `HEAD c0ddcea8`: facts 19 modules, 548
  headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 249 capabilities,
  1 937 requirements, 5 938 scenarios, 130 ADRs, 422 archived; build budget
  494 / 0.946360153256705 / 1.4 % (7/494) / direct 6 / `header_closure_over_50`
  2; closure report `app/application_events.hpp` 63 and
  `logging/iceoryx2_logger.hpp` 61; closure-budget rows 40; public-surface
  header-only; verify expected-facts before matches with
  `check_architecture_docs --root . --check-change-facts
  openspec/changes/close-wide-header-closures`.
- [x] 0.2 Record include graph and decomposition inventory: module breakdown
  (application_events: com 25/core 11/tracing 9/app 6/metrics 6/contracts 4/
  chrono 1/phm 1; iceoryx2_logger: logging 24/com 16/core 14/runtime 5/
  chrono 2), direct dependency closures, chosen A1/L1 steps, and all active
  docs/tests hardcoding 2 closure(s)/40 rows/measured 38/63/61. Save baseline
  `quality/header-cost.tsv` (49 rows) and note stale `quality/release-bar.tsv`
  (dated artifact, not authoritative).

## 1. Application façade include diet (A1)

- [x] 1.1 In `include/nexigen/app/telemetry_identity.hpp` extend existing
  `nexigen::metrics` forward block with `Counter`, `Gauge`,
  `ExplicitBucketHistogram` template declarations (with opaque metric policy
  enum forward declarations and a single `core::ConcurrencyPolicy` forward
  declaration in `core/enum_engine.hpp` so policy header closures stay
  unchanged) and existing `nexigen::tracing` block with
  `template <std::size_t, std::size_t> class Tracer;`; do not add a
  module-namespace exception row.
- [x] 1.2 In `include/nexigen/app/application.hpp`: replace
  `<nexigen/tracing/tracer.hpp>` with `<nexigen/app/telemetry_identity.hpp>`,
  remove `<nexigen/metrics/meter.hpp>` (keep direct access/reset/policy enum
  includes required by aliases), replace `<nexigen/core/settings_diagnostic.hpp>`
  with `<nexigen/core/settings_source.hpp>`; add `struct SettingsDiagnostic;`
  forward declaration in `include/nexigen/core/settings_source.hpp` (core
  module namespace, no new exception). Do not change any public member
  declaration, alias or behavior.
- [x] 1.3 In `include/nexigen/app/application_events.hpp` remove
  `<nexigen/app/application_templates.hpp>` and update file docs; add explicit
  `#include <nexigen/app/application_templates.hpp>` in TUs that call
  `Application::run(Tick)`/`logger()` without the definitions support, and
  explicit `#include <nexigen/core/settings_diagnostic.hpp>` in
  `detail/application_impl_state.hpp`, `detail/application_impl_definitions.hpp`
  and any tool/test that accesses diagnostic fields. Update header
  comments/docs for the explicit-include rule.
- [x] 1.4 Verify `app/application.hpp` closure 24 (from 37) and
  `app/application_events.hpp` closure **49** (from 63); no new public/detail
  header, module exception, shim or target/edge; compile app examples,
  compile-surface custom-policy fixtures (with/without events), packaging
  consumer tests and COM/COM-free builds; run targeted app tests and ensure
  event behavior/diagnostics unchanged.

## 2. Iceoryx2 logger config encapsulation (L1)

- [x] 2.1 In `include/nexigen/logging/iceoryx2_logger.hpp` forward-declare
  `LoggerPolicyConfig`, `ThrottleConfig` and `Settings` in
  `namespace nexigen::logging`; move `ValidatedIceoryx2LoggerConfig` and
  nested `Builder` private storage behind private `Impl`/`State` pointers;
  declare (with inline/out-of-line definitions as appropriate) public copy/
  move/destructor, accessors, `Builder` setters/build, `from_json`/`to_json`
  and factory signatures unchanged. Keep the config class non-default-
  constructible/non-aggregate with private immutable storage and nested
  Builder so `check_config_api.py` stays green.
- [x] 2.2 Implement the config/builder pimpl, out-of-line default
  `Builder()` (including `com::run_scoped_service` default service name) and
  compiled capacity-check helper in existing
  `src/logging/iceoryx2_logger_config.cpp` (no new `.cpp`/target); make the
  inline `initialize(const Settings&)` call the compiled helper with
  `ShardCapacity`/`MaxThreads`/`MessageCapacity` and preserve the single
  capacity rule (share implementation with `check_capacity` or equivalent) and
  exact error field/order/diagnostics.
- [x] 2.3 Remove from `iceoryx2_logger.hpp` the includes
  `logging/settings.hpp`, `logging/logger_options.hpp`,
  `logging/logger_cold_path.hpp`, `logging/concepts/logger_concept.hpp`,
  `com/pubsub/run_scope.hpp` and `com/pubsub/service_naming.hpp`; move the
  `static_assert(concepts::Logger<Iceoryx2Logger<>>, ...)` pin to
  `tests/logging/iceoryx2_logger_test.cpp` (or equivalent COM test; keep the
  existing `QuiescableLogger` pin) as FileLogger did per ADR 0077; keep
  `LoggerCore`/`Producer`/`AsyncWorker`/`Iceoryx2Sink`/LogFrame/hot-path
  includes and behavior unchanged.
- [x] 2.4 Verify `logging/iceoryx2_logger.hpp` closure **49** (from 61), no
  added headers/cpp/target/module/edge, COM-free and COM config paths compile,
  `check_config_api.py` passes (72 types/258 rows/23 headers), value copy/move/
  immutability and JSON/settings/default diagnostics unchanged; run targeted
  logging/config/log-daemon/logger suites and packaging install tests.

## 3. Zero closure ceiling, guards and active documentation/tests

- [x] 3.1 Update `quality/build-budget.tsv`:
  `header_closure_over_50 0 0 - 0132-close-wide-header-closures.md`; keep
  `public_headers` 494/494, `header_ratio` 0.946360153256705,
  `json_reach_share` 1.4/1.4, `json_direct_carriers` 6/6 and all other rows
  unchanged. Add two rows to `cmake/header-closure-budget.tsv`:
  `app/application_events.hpp 49 ...` and `logging/iceoryx2_logger.hpp 49 ...`
  citing ADR 0132/measured value (rows 40 → 42); do not raise any existing
  budget.
- [x] 3.2 Update specs: `app/compile-surface` MODIFIED requirements/scenarios —
  "Policy headers stay lightweight" `header_closure_over_50` at most 0;
  "The application header declares the facade and does not define the runtime"
  mentions `tracing::Tracer` forward declaration if body length stays <=500;
  "The application runtime body separates supervision from lifecycle" measured
  closure 38 → 24. Keep modified scenario headings/counts and requirement
  bodies <=500 chars. Do not modify historical ADRs/archives.
- [x] 3.3 Refresh `quality/header-cost.tsv` on `build-release-com` using
  `cmake/measure_header_cost.py --root . --build-dir build-release-com --runs
  5 --warmup 1`; keep sample 49 rows/protocol v1/hard bound 5 000 ms/spread
  policy unchanged; verify every row below hard bound and record controls/drift
  notes; do not treat stale `quality/release-bar.tsv` as current evidence.
  Update `docs/agents/quality-gates.md` (closure 0, accepted residual floors
  remove 2 >50 headers, 42 rows, header-cost notes), `docs/agents/architecture-rules.md`
  rule 7.3 (0/0 ADR 0132, refinement log), `openspec/config.yaml`, `AGENTS.md`,
  `README.md`, `docs/architecture.md` (Mermaid only if affected),
  project-brief/overview/Russian overview, `GLOSSARY*.md`, `CHANGELOG.md`.
- [x] 3.4 Update all active tests/fixtures hardcoding current closure values:
  `tests/quality/public_surface_compression_test.py`,
  `public_surface_retirement_test.py`,
  `public_surface_exception_closure_test.py`,
  `json_schema_compiled_data_ownership_test.py`,
  `test_suite_retirement_test.py`, `spec_consistency_test.py`,
  `quality_gates_docs_gate_test.py` (header_closure_rows 40→42 fixtures/values)
  and any other current `2 closure(s) over 50`/`header_closure_over_50 2 2`/
  `ok (40 header(s)`/at-most-2 expectation; keep 42 rows consistent across
  docs/tests.

## 4. ADR, capability, records and verification

- [x] 4.1 Add ADR `docs/adr/0132-close-wide-header-closures.md` (Accepted,
  2026-12-29) recording baseline include graphs, A1/L1 decisions, rejected
  options, exact measured closures (49/49, app 24), zero
  `header_closure_over_50` with ADR citation, 42 closure rows, unchanged
  budgets/JSON/header-size/API/hot-path and verification; add
  `docs/adr/README.md` row and CHANGELOG entry.
- [x] 4.2 Add capability `quality/wide-header-closure` (5 requirements / 20
  scenarios, standard floor 100.0) and
  `tests/quality/wide_header_closure_test.py` (<=500 lines, exactly 20
  `@scenario quality/wide-header-closure#...` annotations) covering A1/L1
  include reductions, forward/pimpl behavior and include migration, zero
  closure ceiling/42 rows/no budget raises, refreshed header-cost and negative
  fixtures (new >50 closure, stale budget row, heavy include in logger/app
  façade, pimpl config API drift, COM-free config compile, traceability/final
  verification). Register `nexigen_wide_header_closure_test` in both Python
  branches of `tests/CMakeLists.txt` (`quality`, timeout 120, skip-77) and run
  it.
- [x] 4.3 Update `quality/traceability.tsv` and
  `quality/traceability-risk.tsv` with `quality/wide-header-closure`
  (standard 100.0, measured 20/20); refresh stale current closure/40-row
  reasons; after archive run `gen_scenario_map.py --update-floors --root .`
  without lowering floors; verify `check_traceability`, `check_ratchet`,
  `gen_scenario_map --check` (risk rows 250, capabilities 250, 0 below floor).
- [x] 4.4 Run strict OpenSpec validation, `check_architecture_docs --root .
  --check-change-facts`, architecture docs/facts, quality summary, docs links,
  spec consistency and all fast gates; confirm new capability 5 req/20
  scenarios and modified spec counts preserved; verify expected facts after
  archive: 19 modules, 548 headers (494 public + 54 detail), 283 `source_cpp`,
  23 CLI, 250 capabilities, 1 942 requirements, 5 958 scenarios, 131 ADRs, 423
  archived changes.
- [x] 4.5 Sequential heavy verification: `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers and canonical
  eight-cell `scripts/run-test-matrix.sh -j 64`; all PASS zero failures only
  existing skips; +1 CTest per config; no budget/floor raised; no new public/
  detail header, source unit, module, target or edge; matrix/quality evidence
  fresh.
- [x] 4.6 Archive closeout: archive change, run once
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-wide-header-closures --date 2026-12-29`; verify one snapshot
  per unresolved archive, no duplicate `(archive,successor,date)` rows,
  predecessor archives byte-identical, zero amendment changes; run
  `gen_scenario_map.py --update-floors --root .`,
  `check_architecture_docs.py --root . --write`,
  `check_quality_gates_docs.py --root . --write`; revalidate strict active/
  specs/archived; `graphify update .`; confirm clean tree and commit.

## Workflow follow-up

- This change closes closure >50 to zero; do not lower or modify other
  compile/header budgets. Do not touch historical ADR/archive facts. Keep the
  long-lived guard: any new public header with >50 closure fails
  `header_closure_over_50 = 0`; the two former offenders stay registered at 49.
