# Proposal

## Why

`compile-surface-wave4` (ADR 0062) lowered the heaviest app/synchro/exec support
closures and made the sample protocol-v1 based, but the next compile-cost floor
is still measurable on the consumer path. Baseline on clean `HEAD` `c616bec`
(2026-12-20, after scenario-traceability-wave1):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 348 scenarios,
  63 ADRs, 342 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.421/1.422,
  `json_reach_share` 1.8 % (10/567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 740.9.
- Header-cost sample: **48 headers**, protocol v1 (`--runs 5 --warmup 1`),
  max median **1 418.5 ms**, max p95 **1 448.4 ms**, worst spread 19.1 %.
  Top remaining sampled headers:
  - `app/detail/application_impl_definitions.hpp` closure **129**,
    1 418.5 / 1 448.4 ms (spread 5.2 %);
  - `synchro/detail/sync_generator_impl.hpp` closure **97**, 949.6 / 964.0 ms;
  - `app/detail/telemetry_core_impl.hpp` closure **90**, 933.4 / 960.0 ms;
  - `synchro/detail/sync_runner_impl.hpp` closure **94**, 910.3 / 961.3 ms;
  - `app/detail/application_impl_state.hpp` closure **47**, 902.4 / 933.7 ms;
  - `synchro/detail/sync_consumer_impl.hpp` closure **86**, 892.6 / 913.1 ms;
  - `synchro/sync_consumer.hpp` closure 34, 844.6 / 847.7 ms and
    `synchro/sync_runner.hpp` closure 36, 840.7 / 850.5 ms;
  - `app/policies/iceoryx2_policy.hpp` closure 10, 765.0 / 774.0 ms and
    `com/pubsub/node.hpp` closure 4, 746.8 / 761.0 ms — low closure but high
    front-end cost, requiring time-trace diagnosis rather than blind include
    trimming;
  - `exec/suite/detail/suite_runtime_state.hpp` closure 46, 715.8 / 732.4 ms;
  - `exec/control/detail/execution_time_monitor.hpp` closure 43, 667.5 / 677.0 ms.
- ADR 0062 records the irreducible residual of `telemetry_core_impl.hpp` at
  closure **90** because concrete fixed template members
  (`chrono::TimeBaseClient`, `tracing::TracerProvider`,
  `metrics::MetricProvider`, `BootstrapDiagnostics`) remain in the support
  header; further reduction requires a source-private runtime/opaque boundary,
  not more include deletion.
- `header_closure_over_50` remains **3** public headers:
  `app/application_events.hpp` 55, `logging/iceoryx2_logger.hpp` 64,
  `hw/can/com/virtual_can_driver.hpp` 60. The virtual driver is non-template
  and already has a compiled `.cpp`; the other two are template-heavy and are
  audited rather than forced.
- The ADR 0060 timing rule applies: deterministic closures are authoritative;
  sampled timing is corroborating only if unchanged control medians drift
  ≤ 15 % on a quiet host. The previous wave-4 timing run was recorded as
  inconclusive (spread 19.1 %), so wave 5 must start with a time-trace audit
  and treat timing claims conservatively.

## What Changes

- **Time-trace-driven target selection (prototype first).** Before editing,
  collect `-ftime-trace` evidence for the top ten headers above and select
  2–3 targets whose cost is genuinely reducible without public API, behavior,
  allocation or hot-path regression. Prioritize:
  1. `app/detail/telemetry_core_impl.hpp` + `app/detail/application_impl_definitions.hpp`:
     prototype a source-private compiled runtime/opaque boundary for the
     remaining concrete provider/time-base/logging state, keeping Policy
     component hooks/template semantics and allocation profile intact; target
     closures `telemetry_core_impl` 90 → measured (goal ≤75) and
     `application_impl_definitions` 129 → measured (goal ≤110), median
     improvement ≥15 % on protocol v1 if stable.
  2. `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`: prototype
     further non-template helper/compiled boundary for remaining cold/state
     plumbing, keeping hot-path metric increments/observes and event handling
     inline and latency/allocation unchanged; goal closures 97/86/94 → ≤88/78/85
     (or measured legal floor) and no hot-path regression.
  3. `app/detail/application_impl_state.hpp` / exec support headers: narrow
     remaining includes or move legal non-template pieces to existing compiled
     units; goal `application_impl_state` 47 → ≤40, exec supports 46/43 → ≤40/38
     if prototype confirms; record honest floors if types require completeness.
- **Audit the remaining public >50 closure set and low-closure heavy headers.**
  - Prototype converting `hw/can/com/virtual_can_driver.hpp` (non-template,
    existing `src/hw/can/com/virtual_can_driver.cpp`) to a declaration surface
    with compiled implementation; if it lowers closure below 50 and keeps
    behavior/latency/allocation, lower `header_closure_over_50` 3 → **2** in
    `quality/build-budget.tsv` with ADR 0065 and add the header to the sample.
    If the prototype risks public ABI/ownership semantics, record it as a
    residual and leave the row at 3.
  - Audit `app/application_events.hpp` and `logging/iceoryx2_logger.hpp`
    (template/full-class definitions) and `app/policies/iceoryx2_policy.hpp`/
    `com/pubsub/node.hpp` via time-trace; do not force splits without measured
    payoff, and never introduce a new public/support header to game closure.
  - Leave the 8 intentional JSON direct carriers, 10 reachable public headers
    and JSON budgets untouched.
- **Budgets, sample and ADR 0065.**
  - Lower/add `cmake/header-closure-budget.tsv` rows only at measured closures
    for headers actually improved; keep all 42 existing rows green.
  - If `virtual_can_driver.hpp` is converted, append it to
    `cmake/header-cost-sample.txt` (48 → 49) and update docs count; otherwise
    keep 48. Re-measure `quality/header-cost.tsv` on a quiet host with protocol
    v1 (`--runs 5 --warmup 1`), recording before/after closure/median/p95/
    spread and control drift; if timing is inconclusive under ADR 0060, say so
    and rely on deterministic closures. Remeasure report-only
    `incremental_p95_ms` only if a stable Clang protocol run is available;
    keep all enforced build-budget rows except an ADR-backed
    `header_closure_over_50` lowering unchanged.
  - Add `docs/adr/0065-compile-surface-wave5.md` with time-trace evidence,
    prototype results, exact before/after closures/costs, allocation/behavior
    evidence, residual floors and rejected alternatives. Update
    `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`
    refinement log, `docs/architecture.md`, project briefs/overviews (including
    residual floor summary), `quality/traceability.tsv`, `CHANGELOG.md` and
    paired Russian `.doc` if changed. No spec delta; set `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. Internal compile-surface/declaration-surface changes preserve all public
API, runtime behavior, diagnostics, allocations and packaging/support registry
contracts. `skip_specs: true` applies.

## Impact

- **Files:** touched `include/nexigen/{app,synchro,exec,hw}/...` support/public
  headers (no new installed headers expected), existing `src/app/`,
  `src/synchro/`, `src/exec/`, `src/hw/can/com/virtual_can_driver.cpp` units,
  affected existing tests/compile probes/examples if include dependencies
  change, `cmake/{header-closure-budget.tsv,header-cost-sample.txt}`,
  `quality/{header-cost.tsv,build-budget.tsv as needed,traceability.tsv}`,
  `docs/adr/0065-compile-surface-wave5.md`, docs listed above, `CHANGELOG.md`.
- **No production feature/API/behavior change:** no new headers, support
  headers, `.cpp`, modules, ranks, edges, targets, packaging rows or exclusions
  unless a prototype proves a new source-private header is strictly required
  and records the resulting fact updates; default plan uses existing files.
- **Gates:** `check_header_closure.py`, `check_build_budget.py`,
  `check_json_free.py`, `check_public_surface.py`, `check_detail_privacy.py`,
  `check_definitions_support.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py`, `check_traceability.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`, packaging smoke COM/
  COM-free, `nexigen_configure_equivalence`, targeted app/synchro/exec/hw
  suites and compile probes, canonical coverage tiers sequentially (`-j 64`)
  and full sequential `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 524, scenarios 4 348 unchanged; ADRs 63 → 64, archived
  changes 342 → 343. Refresh baseline cells if another active change archives
  first.
