# Tasks

Do not apply this change in parallel with the active
`public-installable-closeout`: wait until that change archives, then rebase
the `before` facts as described in task 0.1. Tests, ratchet/map records, ADR
and docs only: no production `include/`/`src/`/`tools/` implementation,
no CMake targets or new compiled test targets, no threshold/ratchet/coverage/
compile-budget/test-cycle-budget changes, no test removal/relaxation, and no
spec delta (`skip_specs: true`).

## 0. Baseline and active-change rebase

- [x] 0.1 Confirm `public-installable-closeout` is archived and the clean tree
  facts are: 19 modules, 608 headers (555 public + 53 detail), 249 `src/`
  `.cpp`, 20 CLI tools, 198 capabilities, 1 532 requirements, 4 374 scenarios,
  81 ADRs, 365 archived changes. Update this change's `expected-facts.tsv`
  `before` `archived_changes` 364 → **365** (after stays 366). If the active
  change is still active, do not start annotation work; when it archives
  apply the rebase first. Confirm no other active changes and that
  `quality/scenario-map.tsv` has 1 070 data rows / 1 070 unique annotations
  (1 070 / 4 374 = 24.46 %, floor 23.92, residual 3 304) and 64 ratchet gates.
- [x] 0.2 Record the selected capability inventory: `recorder/raw-storage` 54
  scenarios, `hub/http-api` 54, `tracing/tracer-provider` 53,
  `app/command-line` 49; total **210** additions, all currently 0 bound.
  Verify all headings are unique (no duplicate scenario headings) and that
  the target test suites exist:
  `tests/recorder/recorder_test.cpp`,
  `tests/hub/{http_server_test,http_routes_test,http_sse_hub_test,web_assets_test,streaming_test,discovery_test,model_test}.cpp`
  and `tests/hub/hub_cli_test.sh`,
  `tests/tracing/{tracer_provider_test,provider_counters_test,tracer_concept_test,latency_test}.cpp`,
  `tests/app/{command_line_test,telemetry_core_test}.cpp`.

## 1. Bind `recorder/raw-storage` (54 scenarios)

- [x] 1.1 Read `openspec/specs/recorder/raw-storage/spec.md` and map all 54
  scenario headings to assertions in `tests/recorder/recorder_test.cpp`
  (existing test functions/sections cover session triplet/manifest,
  allocation-free write path, framing/CRC, timestamp index, embedded schema
  and channels, portability, time/sequence mapping, rotation/retention,
  crash recovery, COM-free boundary, serialization, safe paths, time-base
  history, `TimeSnapshot`, built-in descriptors and run identity).
- [x] 1.2 Add exact `// @scenario recorder/raw-storage#<heading>` annotations
  immediately above the verifying assertions/tests. Add focused deterministic
  assertions in the same existing file where a scenario lacks a verifier;
  preserve existing test names/order/assertions; no fixed sleeps/retries/
  production hooks. Do not edit production recorder code.
- [x] 1.3 Run `python3 cmake/gen_scenario_map.py --root .` and verify 54 new
  recorder rows (0 duplicate annotations/headings) and the recorder test
  binary passes in COM and COM-free builds.

## 2. Bind `hub/http-api` (54 scenarios)

- [x] 2.1 Read `openspec/specs/hub/http-api/spec.md` and map all 54 scenario
  headings to assertions in the existing `tests/hub/` suites:
  `http_server_test.cpp`, `http_routes_test.cpp`, `http_sse_hub_test.cpp`,
  `web_assets_test.cpp`, `streaming_test.cpp`, `discovery_test.cpp`,
  `model_test.cpp`, `hub_cli_test.sh` as appropriate (listen/IPv6 rules,
  JSON endpoints, SSE replay/live/heartbeat/backpressure, bounded
  parsing/errors, web assets, observation-only boundary, refresh failures,
  header case, malformed requests, setup-phase split, client read layering,
  run-loop stepper, behavior preservation, routing/SSE/transport seams).
- [x] 2.2 Add exact annotations beside real assertions/tests; add focused
  deterministic assertions in the same existing suites where missing. Bind
  `Post-refactor lizard report` and `Existing HTTP API tests pass unchanged`
  only beside real deterministic complexity/suite checks, never comment-only.
  Preserve existing test names/order/assertions and production hub code.
- [x] 2.3 Run the scenario-map generator and verify 54 new hub rows; run
  `nexigen_hub_tests` and the hub CLI smoke test in a configured build.

## 3. Bind `tracing/tracer-provider` (53 scenarios)

- [x] 3.1 Read `openspec/specs/tracing/tracer-provider/spec.md` and map all 53
  scenario headings to assertions in `tests/tracing/tracer_provider_test.cpp`,
  `provider_counters_test.cpp`, `tracer_concept_test.cpp`,
  `latency_test.cpp` and support headers (factory hierarchy, preallocated
  memory, shards, pinned worker, dynamic control, drop visibility,
  shutdown/flush barrier, serialization, meter counters, quiescence,
  diagnostics binding/transitions, start-path latency and complexity
  metascenario).
- [x] 3.2 Add exact annotations beside real assertions/tests; add focused
  deterministic assertions in existing suites where missing. Bind
  `Start-span latency benchmarks are unchanged` and `Post-refactor lizard
  report` beside real deterministic checks (no timing-only flaky assertions);
  preserve existing test names/order/assertions and production tracing code.
- [x] 3.3 Run the scenario-map generator and verify 53 new tracing rows; run
  `nexigen_tracing_tests` in COM and COM-free builds.

## 4. Bind `app/command-line` (49 scenarios)

- [x] 4.1 Read `openspec/specs/app/command-line/spec.md` and map all 49
  scenario headings to assertions in `tests/app/command_line_test.cpp`
  (and `telemetry_core_test.cpp`/support headers where appropriate): long/
  short option forms, app name, terminator, canonical levels, CLI precedence,
  help short-circuit, error handling, serialization, defaults, cold-path
  contract, documented README flow, app identifier validation/round-trip,
  settings-directory validation/optionality and four fixed paths.
- [x] 4.2 Add exact annotations beside real assertions/tests; add focused
  deterministic assertions in the same suite where missing. Preserve existing
  test names/order/assertions and production app code.
- [x] 4.3 Run the scenario-map generator and verify 49 new app rows; run
  `nexigen_app_tests` in COM and COM-free builds.

## 5. Ratchet, ADR and documentation

- [x] 5.1 Update only `traceability.scenario` rows in
  `quality/ratchet.tsv` (64 → 67 gates), keeping all other rows and unchanged
  module rows byte-identical:
  - global `-` floor 23.92 → **29.26**, ADR `0083-scenario-traceability-wave5.md`;
  - `app` floor 40.82 → **59.17**, ADR 0083;
  - add `recorder` **29.67**, `hub` **40.0**, `tracing` **19.55**, each
    target `100.0`, date `2027-03-31`, ADR 0083;
  - keep `com` 68.02, `core` 8.63, `canopen` 8.10, `exec` 61.43,
    `metrics` 23.68, `logging` 30.22, `chrono` 24.46, `hw` 33.24, `synchro`
    100.0 unchanged. If final counts differ, use actual truncated measured
    floors and record them in ADR 0083; never lower/remove a row.
- [x] 5.2 Regenerate `quality/scenario-map.tsv` with
  `python3 cmake/gen_scenario_map.py --root .` and verify
  `--check`: **1 280 data rows / 1 280 unique annotations**, global
  **1 280 / 4 374 = 29.26 %**, residual **3 094**, 67 gates, all headings
  recognized, no duplicate annotation pairs/headings, existing 1 070 rows
  preserved.
- [x] 5.3 Add `docs/adr/0083-scenario-traceability-wave5.md` (Accepted,
  2026-12-22) with baseline, capability table, truthful annotation-to-test
  mapping/evidence, new floors/67 gates, residual 3 094, deferred next-wave
  candidates (`quality/definition-of-done` 55, `recorder/telemetry-capture`
  47, `recorder/export` 47, `logging/logging-settings` 47, `canopen/core` 47,
  `hw/can/canopen-viewer` 44, etc.), rejected alternatives and verification.
  Add its row to `docs/adr/README.md` (area map and ADR index). Add ADR 0083
  in closeout after pre-archive static gates; if added earlier, update
  `expected-facts.tsv` `before` `adrs` from 81 to 82 (after stays 82).
- [x] 5.4 Update `docs/agents/quality-gates.md` scenario-binding section
  (1 280 / 4 374 = 29.26 %, floors above, 67 gates, residual 3 094, deferred
  next candidates); `docs/architecture.md` traceability row;
  `docs/project-brief.md`; `docs/project-overview.md`;
  `docs/project-overview-rus.md` (+ regenerate `docs/project-overview-rus.doc`
  with `python3 scripts/regenerate-rus-docs.py`); `quality/traceability.tsv`
  `quality/definition-of-done` note if needed; `CHANGELOG.md`. Sync stale
  active-prose scenario counts to final wave-5 values. No spec delta; keep
  `.openspec.yaml` `skip_specs: true`.

## 6. Verification, full matrix and archive

- [x] 6.1 Run targeted/static checks sequentially: `openspec validate
  scenario-traceability-wave5 --strict`; `python3 cmake/gen_scenario_map.py
  --self-test` and `--root . --check`; `python3 cmake/check_ratchet.py --root
  .` (67 gates); `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`.
- [x] 6.2 Run affected suites in COM and COM-free builds
  (`nexigen_recorder_tests`, `nexigen_hub_tests`, hub CLI smoke,
  `nexigen_tracing_tests`, `nexigen_app_tests`, and any complexity/latency
  checks bound to metascenarios). Run canonical coverage tiers sequentially
  with `-j 64` and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all eight PASS, zero failures, existing
  named skips only; record timings in ADR 0083/CHANGELOG; do not commit
  generated logs.
- [x] 6.3 Archive closeout: `graphify update .`; archive the change (skip
  specs); regenerate `quality/scenario-map.tsv` (1 280 / 4 374 = 29.26 %);
  refresh generated facts regions with `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean);
  verify facts: modules 19, headers 608 (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 82, archived changes 366. Regenerate
  `docs/project-overview-rus.doc`.
- [x] 6.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`adrs: 82`, `archived_changes: 366`, plus
  ensure the `public-installable-closeout` archive and predecessors carry
  `headers_public: 555`, `headers_detail: 53`, `adrs: 81`,
  `archived_changes: 365`) with exact `amendment.md` references where missing;
  re-verify. Confirm `docs/adr/README.md` lists all 82 ADRs, run final
  `openspec validate --specs --strict`, `openspec validate --archived
  --strict`, `scripts/run-quality-gates.sh`, and verify `openspec list` empty
  and `git status` clean after commit (or report uncommitted if no commit was
  requested).
