# Tasks

Build with `-j 64`. Measure header cost with `cmake/measure_header_cost.py` (release flags,
standalone, 3 runs) before and after; keep behavior/JSON/text/formatters identical. Update
Doxygen comments in every touched header.

## 0. Prototype and budgets

- [x] 0.1 Create a scratch copy of `include/` and prototype the D1/D2 split (policy declaration
  surfaces + support headers; `ApplicationImpl` declaration/state + core/optional definitions).
  Measure closure counts and standalone median/p95/max of
  `app/detail/application_impl_definitions.hpp`, `app/detail/application_impl.hpp`,
  `app/policies/iceoryx2_policy.hpp`, `console/file/null/policies` and record before/after in
  ADR 0047. Confirm targets from design D3 (`application_impl.hpp` closure ≤ 50 and ≥ 50 %
  median drop; `iceoryx2_policy.hpp` ≤ 30 and ≥ 60 %; `application_impl_definitions.hpp`
  ≤ 180 and ≥ 15 %; public policy headers/policies ≤ 30; `header_closure_over_50 = 6`,
  `json_direct_carriers = 16`) or stop and record why.
- [x] 0.2 Confirm the prototype preserves policy/Application signatures, diagnostics,
  formatters and JSON behavior, and that all policy direct include orders compile.

## 1. Policy declaration surfaces and definitions support

- [x] 1.1 Turn `include/nexigen/app/policies/{console_policy,file_policy,null_policy,
  iceoryx2_policy}.hpp` into declaration surfaces and make `policies.hpp` the shared
  forward-declaration/umbrella header: keep policy structs, aliases, static hook declarations,
  `to_string`, formatter and JSON declarations; remove concrete logger/sink/settings and
  `<nlohmann/json.hpp>` includes; keep `com/pubsub/node.hpp` or a justified forward declaration
  in `iceoryx2_policy.hpp`. Add the justified `logging`/`metrics`/`tracing` namespace rows for
  `app/policies/policies.hpp` (and `com` only if forward-declared) to
  `cmake/module-namespace-exceptions.tsv`.
- [x] 1.2 Create `include/nexigen/app/detail/policies_impl.hpp` (COM-free definitions for
  Console/File/Null hook bodies and capacity checks) and
  `include/nexigen/app/detail/iceoryx2_policy_impl.hpp` (COM definitions for shared node,
  `SharedNodeProvider::get`, Iceoryx2 hooks and template `to_json`/`from_json`), preserving
  every body/diagnostic/output verbatim and updating Doxygen comments. Update
  `src/app/application_{console,file,null,iceoryx2}.cpp`, `src/app/telemetry_core.cpp`,
  `src/app/telemetry_core_iceoryx2.cpp`, `src/app/policies_json.cpp` and policy consumers to
  include the needed support header; verify no public policy header includes concrete
  implementations or parser.
- [x] 1.3 Update tests/examples/probes/packaging consumers that call policy hooks, serialize
  policies or `static_assert(TelemetryCorePolicy<...>)` to include the appropriate policy
  support header; add a compile-surface probe/direct-include check that policy declaration
  headers compile without the support headers; add negative/positive checks for a custom
  Iceoryx2 tag and COM-free policy hooks where useful.

## 2. Application runtime declaration surface and optional definitions

- [x] 2.1 Refactor `include/nexigen/app/detail/application_impl.hpp` into the declaration
  surface for `ApplicationImpl<Policy>` over `std::unique_ptr<detail::ApplicationImplState<
  Policy>>`; create `include/nexigen/app/detail/application_impl_state.hpp` with the state and
  core lifecycle/supervision/event-bookkeeping bodies (no `application_events.hpp`, concrete
  metric instrument headers or `telemetry_core_impl.hpp` includes), keeping all behavior,
  rollback order, supervision and diagnostics identical.
- [x] 2.2 Split definitions: keep `application_impl_definitions.hpp` as the custom-policy core
  (includes `application_impl.hpp`, state, `application_templates.hpp`, `telemetry_core_impl.hpp`;
  defines lifecycle/supervision/node/logger/tracer/diagnostics/event-bookkeeping facade
  members; no events/instruments definitions); create
  `include/nexigen/app/detail/application_instruments_definitions.hpp` for
  `counter`/`gauge`/`histogram` facade/state definitions including concrete metrics headers;
  keep event definitions in public `application_events.hpp`. Ensure built-in
  `src/app/application.cpp`/`application_<policy>.cpp` include every definitions header they
  instantiate, and update custom-policy examples/tests/consumers to include core + optional
  instruments/events headers they use.
- [x] 2.3 Update CMake ownership and install: list new support headers in
  `src/app/CMakeLists.txt` PRIVATE sources (COM gate where COM-only; `policies_impl.hpp`
  unconditionally), root `CMakeLists.txt` support-install list, and
  `tests/packaging/smoke_test.sh` allowlist/presence rules for eight `app/detail/` support
  files (COM-free: `telemetry_core_impl.hpp` and `policies_impl.hpp`; COM-only: the other six).
  Update packaging consumer custom-policy includes and add/verify compile/link probes for
  core-only, core+instruments, core+events, missing optional header and missing core header.
  Verify `check_detail_privacy`, `check_public_surface` (567 public), `check_layering` and
  `check_link_graph` (68 edges/32 targets/0 baseline).

## 3. Budgets, measurements, tests and metadata

- [x] 3.1 Add `cmake/header-closure-budget.tsv` rows for policy declaration headers
  (≤ 30; `policies.hpp` ≤ 30), `application_impl.hpp` (≤ 50),
  `application_impl_definitions.hpp` (≤ 180), `application_instruments_definitions.hpp`
  (≤ 110) and policy support headers (`policies_impl.hpp` ≤ 145,
  `iceoryx2_policy_impl.hpp` ≤ 150), using measured values/lower ceilings after the prototype.
  Update `cmake/header-cost-sample.txt` reason/closure notes if needed and
  `docs/agents/architecture-rules.md` rule 3.6/7.2 support-header wording.
- [x] 3.2 Run full builds/tests for app/policies/compile-surface/examples/packaging:
  `nexigen_app_tests`, `nexigen_app_policies_com_tests`,
  `nexigen_app_compile_surface_tests`, all `nexigen_app_builtin_*_link_probe`,
  `nexigen_telemetry_core_*`, `nexigen_can_tool_common_tests`/CAN examples using policies,
  custom-policy packaging consumer and `ex_app_*` examples in COM and COM-free where
  applicable. Verify all `app/runtime`, `app/application`, `app/policies`,
  `app/compile-surface` behavior/diagnostics/JSON/text unchanged.
- [x] 3.3 Re-measure `quality/header-cost.tsv` with `cmake/measure_header_cost.py` on a
  release compile database (3 runs); lower `quality/build-budget.tsv` shrink-only ceilings to
  measured values (`header_closure_over_50` 11 -> measured 6, `json_direct_carriers` 17 ->
  measured 16, `json_reach_share` measured lower; public_headers stays 567, header_ratio
  measured, source_cpp measured unchanged unless a compiled unit is added). Verify
  `python3 cmake/check_header_closure.py`, `check_build_budget.py`,
  `check_module_namespace.py` and `check_json_free.py` pass.

## 4. Docs, ADR, specs and close-out

- [x] 4.1 Update `docs/architecture.md` app section (declaration surfaces, eight support
  headers, usage rules) and module table (`app` headers 33 -> 37, total headers 612 -> 616 =
  567 public + 49 detail), the four `docs/project-*.md`/`project-brief.md` tables, `README.md`
  facts, `docs/agents/architecture-rules.md` (rules 1.7/3.6/7.2/refinement log),
  `docs/agents/quality-gates.md` packaging/header-cost/allowlist notes, and GLOSSARY/RUS if
  new support-header terminology is documented. Sync the `app/compile-surface` delta into
  `openspec/specs/app/compile-surface/spec.md` at archive; run
  `check_architecture_docs.py --root . --write` and verify a second `--write` is clean, check
  mode passes, and facts show only expected `app` header/detail + requirements/scenarios/ADR/
  archive deltas.
- [x] 4.2 Write `docs/adr/0047-app-compile-surface-wave2.md` with the prototype and measured
  before/after table (closure/median/p95), the policy and ApplicationImpl split decisions, the
  eight support-header packaging rule, the `telemetry_core_impl` 126-header floor/follow-up,
  budget updates and risks. Update `CHANGELOG.md` with the change summary. Run
  `python3 cmake/check_vocabulary.py`, `check_traceability.py` and `check_ratchet.py`.
- [x] 4.3 Run the full static gate ladder `scripts/run-quality-gates.sh` plus
  `check_header_closure.py`, `check_build_budget.py`, `check_module_namespace.py`,
  `check_detail_privacy.py`, `check_public_surface.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_com_dependencies.py`, `check_json_free.py`; verify all green
  and zero baseline/shim rows. Confirm only planned files changed and no public header count
  growth.

## 5. Verification

- [x] 5.1 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan and ASan with `-j 64`, including COM
  and COM-free configurations and all app/policy/compile-surface/packaging tests. **Archive closure (2026-12-19):** verification debt closed by archived `2026-12-17-close-full-test-matrix` (8/8 matrix cells PASS on `HEAD 9ab088f` plus applied working tree; recorded in its design.md and CHANGELOG.md); no code/test edits here.
- [x] 5.2 Run `tests/packaging/smoke_test.sh` on COM and COM-free builds; verify all eight
  documented support headers install/compile as expected, public header count 567 and
  installed-header self-compilation passes.
- [x] 5.3 Run coverage tiers (`scripts/validate.sh --tier coverage` and
  `--tier coverage-com --j 64`) and tidy (`--tier tidy`) where code moved; update only
  measured ratchet rows under ADR 0047 if needed. Run
  `python3 cmake/check_latency.py --root . --self-test` and release-bar selftest; confirm no
  hot-path/latency regression.
- [x] 5.4 Run `graphify update .`, `openspec validate app-compile-surface-wave2 --strict`,
  inspect `git diff --name-status`, and archive the change with `openspec-archive` after
  review; verify final facts/docs/check mode green.

## Workflow follow-up

- Archive after all measurements and spec/docs sync; verify `quality/header-cost.tsv`,
  `quality/build-budget.tsv`, `cmake/header-closure-budget.tsv`, packaging allowlist and
  `openspec/specs/app/compile-surface/spec.md` match the final tree.
- Schedule `telemetry_core_impl.hpp` include reduction / `metrics/meter.hpp` compile-surface
  work as separate follow-ups if measurements still leave a heavy app/metrics floor.
