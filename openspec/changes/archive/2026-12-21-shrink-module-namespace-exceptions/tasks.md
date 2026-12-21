# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Scope: existing header includes (including
the `com/pubsub/node.hpp` module-local `EventConsumerSet` forward declaration),
exception table shrink, six dependent closure-budget row updates, ADR/docs/
changelog and fact refresh. No new headers, no public API/ABI/rank/target
changes, no public facade closure-budget raises, no ratchet/coverage/
compile/test-cycle budget changes. Keep all public declarations/Doxygen
comments intact; remove only forward declarations that the added owning-module
header now supplies.

## 0. Baseline

- [x] 0.1 Confirm current baseline (after `canview-default-timebase`): 19
  modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 526 requirements, 4 356 scenarios, 73 ADRs,
  357 archived changes; no active changes. `cmake/module-namespace-exceptions.tsv`
  has 25 rows; `check_layering`/`check_link_graph`/`check_detail_privacy`
  baseline rows are 0; `check_header_closure` is green; all 26 archives with
  `expected-facts.tsv` pass `--check-change-facts`; 64 ratchet gates.
- [x] 0.2 Record current closures for affected headers from
  `python3 cmake/check_header_closure.py --root . --report` (expected
  `app/application.hpp` 23/50, `app/application_ports.hpp` 0, `app/telemetry_layout.hpp`
  6, `canopen/observability/detail/runtime_metrics.hpp` 31,
  `synchro/sync_consumer.hpp` 34/50, `sync_generator.hpp` 28/50,
  `sync_runner.hpp` 36/50, `hw/can/com/can_receiver.hpp` 48,
  `can_transmitter.hpp` 40) and confirm none of the affected headers is on
  `cmake/json-free-headers.txt` or has a JSON-parser chain.

## 1. Remove 14 namespace exceptions via existing owning-module headers

- [x] 1.1 `app/application.hpp`: include
  `<nexigen/metrics/meter.hpp>` and `<nexigen/tracing/tracer.hpp>`; remove the
  `nexigen::metrics` and `nexigen::tracing` forward-declaration blocks and
  their exception rows; keep the `nexigen::com` block/row. Confirm closure
  23 → 38 (budget 50) and public signatures unchanged.
- [x] 1.2 `app/application_ports.hpp`: include
  `<nexigen/com/event/i_event_consumer.hpp>`; remove the `nexigen::com` block
  and row; confirm closure 0 → ≤10 and the virtual interface unchanged.
- [x] 1.3 `app/telemetry_layout.hpp`: include
  `<nexigen/metrics/metrics_settings.hpp>` and
  `<nexigen/tracing/tracing_settings.hpp>`; remove both namespace blocks and
  rows; confirm closure 6 → ≤19 and signatures unchanged.
- [x] 1.4 `canopen/observability/detail/runtime_metrics.hpp`: include
  `<nexigen/metrics/meter.hpp>`; remove the `nexigen::metrics` block/row;
  confirm closure 31 → ≤33 and instrument aliases unchanged.
- [x] 1.5 `synchro/sync_consumer.hpp`, `sync_generator.hpp`,
  `sync_runner.hpp`: include `<nexigen/com/pubsub/node.hpp>` and
  `<nexigen/metrics/meter.hpp>` in each; add the module-local
  `com::EventConsumerSet` forward declaration to
  `include/nexigen/com/pubsub/node.hpp`; remove the `nexigen::com` and
  `nexigen::metrics` blocks/rows (6 rows); confirm closures 42/38/44 within
  the 50 budgets and public APIs unchanged.
- [x] 1.6 `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp`: include
  `<nexigen/com/event/event_producer.hpp>` in each; remove the `nexigen::com`
  blocks/rows (2 rows); confirm closures 55/53 and public APIs unchanged.
- [x] 1.7 Delete exactly the 14 removed rows from
  `cmake/module-namespace-exceptions.tsv` (keep the header/comments and the 11
  retained rows byte-identical); do not add rows or edit reasons. Update the
  six dependent closure-budget rows in `cmake/header-closure-budget.tsv` to the
  measured closures (`app/detail/application_impl.hpp` 39,
  `app/detail/application_impl_definitions.hpp` 102,
  `app/detail/application_impl_state.hpp` 55,
  `synchro/detail/sync_generator_impl.hpp` 88,
  `synchro/detail/sync_consumer_impl.hpp` 77,
  `synchro/detail/sync_runner_impl.hpp` 86) with updated notes; add no budget
  rows and do not raise public facade budgets. Update
  `quality/build-budget.tsv` `header_closure_over_50` from 2 to 4 with
  `0075-shrink-module-namespace-exceptions.md` as its ADR reference (the ADR
  must mention `header_closure_over_50`); all other build-budget rows stay
  unchanged. Run `python3 cmake/check_module_namespace.py --root .` and verify
  `ok (11 exception(s))`; verify `check_layering.py`, `check_link_graph.py`,
  `check_header_closure.py`, `check_json_free.py`,
  `check_public_surface.py`, `check_build_budget.py` remain green.

## 2. ADR and documentation

- [x] 2.1 Add `docs/adr/0075-shrink-module-namespace-exceptions.md`
  (Accepted, 2026-12-21) recording the 14 removed rows/includes, the
  `com/pubsub/node.hpp` forward declaration, closure impact (including the six
  dependent closure-budget updates and the `header_closure_over_50` 2 → 4
  build-budget update), the 11 retained rows and reasons, rejected
  alternatives (new `fwd.hpp` headers vs `public_headers` 567 / `header_ratio`
  1.422 ceilings; moving types to `contracts`; including heavy settings trees
  vs ADR 0036; changing generic `nexigen::to_string`), consequences and
  verification.
- [x] 2.2 Update `docs/agents/architecture-rules.md` Refinement log and
  `docs/agents/quality-gates.md` module-namespace section with the 25 → 11
  shrink, the dependent closure-budget and `header_closure_over_50` 2 → 4
  updates and retained categories. Add an Unreleased
  `shrink-module-namespace-exceptions` section to `CHANGELOG.md` recording the
  removed rows, retained 11, the node.hpp forward declaration, the six
  dependent closure-budget updates, the build-budget 2 → 4 change, unchanged
  public headers/public facade budgets and ADR 0075. No spec delta
  (`skip_specs: true`).

## 3. Verification and archive

- [x] 3.1 Run static gates sequentially: `openspec validate
  shrink-module-namespace-exceptions --strict`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`; `openspec validate --archived --strict` (357 passed / 0 failed
  before archive).
- [x] 3.2 Build and run affected compile-surface/header probes and suites in
  COM and COM-free trees (`app` compile-surface probes, `synchro`
  compile-surface probes, `hw` CAN tests, canopen observability, packaging/
  install-surface tests, `nexigen_canview_tests` if built); confirm public
  headers compile declaration-only and definitions-support consumers still
  work. Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no coverage floors/exclusions or test-cycle budget changes. Run
  `report_test_cycle.py --root .` report-only; do not tighten budgets. Do not
  commit generated logs.
- [x] 3.3 Inspect `git diff --name-status` for planned files only (the ten
  existing headers, `cmake/module-namespace-exceptions.tsv`,
  `cmake/header-closure-budget.tsv`, `quality/build-budget.tsv`, ADR 0075,
  architecture-rules/quality-gates/changelog, OpenSpec proposal/design/tasks,
  generated facts regions; no new headers, no `include/nexigen/<module>/fwd*`,
  no `include/`/`src/`/`tools/` public API/CMake target changes, no
  `cmake/layering.tsv`/link-targets/public-surface/definitions-support/
  ratchet/coverage-exclusion edits). Run `graphify update .`, archive the
  change, run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 526, scenarios 4 356
  unchanged; ADRs 73 → 74, archived changes 357 → 358. Run
  `--check-change-facts` on the new archive and all 26 predecessor archives
  with `expected-facts.tsv`; append `adrs: 74` / `archived_changes: 358`
  corrections to their `amendment.md` files (and exact references where
  missing) in the same commit; verify `scripts/run-quality-gates.sh` green,
  `openspec list` empty and `git status` clean after commit.
