# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tests/annotations and ratchet/docs only:
no production behavior/API changes, no lowering/removing existing bindings,
no comment-only false annotations, no new compiled targets unless strictly
unavoidable (prefer existing suites). Keep test functions CCN ≤12 target
(≤15 hard).

## 0. Baseline and annotation rules

- [x] 0.1 Confirm current baseline facts (change restored active after
  `coverage-debt-wave3`): 19 modules, 620 headers (567 + 53), 249 `src/`
  `.cpp`, 20 CLI tools, 198 capabilities, 1 524 requirements, 4 348
  scenarios, 62 ADRs, 341 archived changes; `quality/scenario-map.tsv` has 9
  bound rows: `core/result` 6/24 and `canopen/decoders` 3/9;
  `quality/ratchet.tsv` `traceability.scenario - 0.15 100.0 2027-03-31 -`;
  main spec already has the five-scenario requirement from the premature
  archive. Record baseline in ADR 0064 draft/final; stop if active changes
  overlap tests/specs/ratchet.
- [x] 0.2 Capture exact scenario headings for the wave-1 capabilities from
  `openspec/specs/<capability>/spec.md`: `core/result` (24; +18 needed),
  `canopen/decoders` (9; +6), `exec/instance-lifecycle` (15),
  `synchro/{generator,consumer,protocol}` (34/38/26), `hw/can/transport` (27).
  Prepare a mapping table `capability#scenario -> test file/test function or
  assertion` and save it in ADR 0064/evidence (not generated logs). For every
  heading decide either (a) an existing assertion verifies it, or (b) a
  deterministic assertion/test must be added in an existing suite before
  annotating. Do not annotate headings that are not actually checked.

## 1. Add truthful wave-1 scenario bindings

- [x] 1.1 Complete `core/result` (6 → 24/24) and `canopen/decoders` (3 → 9/9):
  - extend `tests/core/` tests (`core_test.cpp`, `diagnostic_test.cpp`,
    `json_free_light_test.cpp`, `json_free_vocabulary_test.cpp`,
    `mandate_standalone_test.cpp` as appropriate) with assertions for every
    remaining scenario heading and place `// @scenario core/result#<exact
    heading>` adjacent to the checking assertion/test;
  - extend `tests/canopen/` tests (`decode_golden_test.cpp`, `decode_test.cpp`,
    `decode_edges_test.cpp`, fixtures/main or shell scripts) for the six
    remaining decoder scenarios and annotate the exact headings (shell script
    uses `# @scenario canopen/decoders#<exact heading>`).
- [x] 1.2 Bind all 15 `exec/instance-lifecycle` scenarios in existing
  `tests/exec/` tests (`instance_io_test.cpp`, `instance_stop_test.cpp`,
  `app_suite_test.cpp`, `manifest_accessor_test.cpp`, etc.): directory layout,
  resource.json/exit.json metadata and JSON round-trip, settings paths,
  artifact-root relocation, hostile JSON, start metadata. Add deterministic
  assertions where existing coverage is missing (temp directories/JSON
  fixtures; no sleeps) and place exact `// @scenario exec/instance-lifecycle#...`
  comments beside checking assertions.
- [x] 1.3 Bind all 98 `synchro/{generator,consumer,protocol}` scenarios in
  existing `tests/synchro/` tests (`generator_test.cpp`, `consumer_test.cpp`,
  `protocol_test.cpp`, `schedule_tracker_test.cpp`, `runner_test.cpp`,
  `integration_test.cpp`, compile-surface/scripts where exact behavior is
  tested): generation schedule/clock/fault/stop/metrics, consumer phases/
  handlers/loss/watchdog/waitset, protocol encoding/config/context/rules.
  Add deterministic assertions where a scenario has no explicit check yet
  (inject clocks/faults, event-driven waits); annotate exact headings only
  beside real checks. Keep all existing tests/assertions intact.
- [x] 1.4 Bind all 27 `hw/can/transport` scenarios in existing `tests/hw/can/`
  tests/scripts (`can_transport_test.cpp`, `can_bridge_test.cpp`,
  `can_vocabulary_test.cpp`, `can_virtual_e2e.sh`, `can_decode_smoke.sh`, etc.)
  for frame metadata/time/flags/error/status/bridge/channel/edge scenarios;
  add deterministic assertions in existing suites if a heading is unchecked.
  Use COM/COM-free appropriate test binaries and scripts; no production edits.
- [x] 1.5 Run `python3 cmake/gen_scenario_map.py --root .` and verify
  `quality/scenario-map.tsv` has exactly 173 data rows: the 7 capabilities
  complete (`core/result`24, `canopen/decoders`9, `exec/instance-lifecycle`15,
  `synchro/generator`34, `synchro/consumer`38, `synchro/protocol`26,
  `hw/can/transport`27), exact scenario names all recognized (zero unknown
  errors), source paths all under `tests/`, duplicates absent. Verify annotated
  tests actually pass in appropriate builds.

## 2. Extend scenario map gate for staged module floors

- [x] 2.1 In `cmake/gen_scenario_map.py` replace single-ratchet-row parsing
  with all `traceability.scenario` rows (`scope -> (floor,target)`); require
  global scope `-`; accept staged module scopes equal to capability first
  segment (`core`, `canopen`, `exec`, `hw`, `synchro`, future stages), error on
  unknown non-`-` scope or module with zero scenarios; keep target == 100
  validation for every row. Compute per-module total scenario counts and bound
  counts from the same parsed specs; check each declared module floor and
  report measured share/floor; keep existing invalid annotation errors and
  `quality/scenario-map.tsv` schema/header unchanged.
- [x] 2.2 Extend `gen_scenario_map.py --self-test` with fixtures verifying:
  global floor pass/fail; module floor pass/fail naming scope/share/floor;
  unknown module scope error; module target !=100 rejection; valid staged
  rows with target dateless when target==floor and dated when >floor; existing
  unknown/dangling annotation checks. Register/refresh CTest
  `nexigen_scenario_map_selftest` invoking `python3 cmake/gen_scenario_map.py
  --self-test` if not already registered; keep no new compiled target. Update
  `quality/traceability.tsv` `quality/definition-of-done` note/tests and
  `docs/agents/quality-gates.md` scenario section.

## 3. Ratchet, spec, ADR and docs

- [x] 3.1 Confirm final measured total scenarios (expect 4 348; the five-scenario
  requirement is already in the main spec) and shares: global
  173/4348 = 3.98 % → floor rounded down to **3.97** (update to actual
  rounded-down two-decimal value if final count differs);
  modules `core 24/278 = 8.63`, `canopen 9/111 = 8.10`, `exec 15/459 = 3.26`,
  `hw 27/370 = 7.29`, `synchro 98/98 = 100.0`. Update `quality/ratchet.tsv`:
  - raise existing global row to
    `traceability.scenario\t-\t<floor>\t100.0\t2027-03-31\t0064-scenario-traceability-wave1.md`;
  - add module rows `traceability.scenario\t<module>\t<floor>\t100.0\t2027-03-31\t0064-scenario-traceability-wave1.md`
    for core/canopen/exec/hw; `synchro` `100.0\t100.0\t-\t0064...`;
  - never lower any row/target; run
    `python3 cmake/check_ratchet.py --root .` and
    `python3 cmake/gen_scenario_map.py --root . --check` (must pass all rows).
- [x] 3.2 Keep spec delta at
  `openspec/changes/scenario-traceability-wave1/specs/quality/definition-of-done/spec.md`
  (exact original requirement name modified; 5 scenarios incl. per-module
  floor failure). Run `openspec validate scenario-traceability-wave1 --strict`;
  final fact totals confirm requirements 1 524 unchanged, scenarios +1,
  capabilities unchanged.
- [x] 3.3 Write/finalize `docs/adr/0064-scenario-traceability-wave1.md`
  (Accepted, 2026-12-20) with baseline 9/4348, capability/wave table, exact
  annotation-to-test mapping/evidence, no-false-binding rule, generator/ratchet
  changes, measured 173/4348=3.98 % and module floors, residual 4 175 unbound
  scenarios/next wave candidates, rejected alternatives (bulk annotation/
  metric gaming), and verification matrix/coverage evidence.
- [x] 3.4 Update `docs/agents/quality-gates.md` scenario binding section and
  tables (current bound/module rows); `docs/architecture.md` traceability row;
  `docs/project-brief.md`, both project-overview articles (`173 / 4348 = 3.98 %`
  / staged floors) and regenerate `docs/project-overview-rus.doc` via
  `python3 scripts/regenerate-rus-docs.py` if Russian changed;
  `quality/traceability.tsv` note/tests; `CHANGELOG.md`. Run
  `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_vocabulary.py`.

## 4. Verification and archive

- [x] 4.1 Run `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`, affected core/canopen/
  exec/synchro/hw test suites (COM and COM-free where applicable) and
  `scripts/run-quality-gates.sh` sequentially; confirm no production/header/
  source/coverage-ratchet/exclusion edits and all annotations correspond to
  actual assertions.
- [x] 4.2 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM) to confirm all product/existing floors
  remain green after test annotations/additions (coverage floors not edited in
  this change). Then run full sequential `scripts/run-test-matrix.sh -j 64`:
  all eight cells PASS, zero failures, only existing named skips; record actual
  counts/times in ADR 0064/CHANGELOG. Do not commit generated logs/reports.
- [x] 4.3 Inspect `git diff --name-status` for planned files only (tests/
  annotations, `cmake/gen_scenario_map.py`, tests/CMake self-test if added,
  `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`, ADR/spec/docs/
  changelog; no `include/`, `src/`, `tools/`, coverage exclusions or compile
  budgets). Run `graphify update .`, `openspec validate
  scenario-traceability-wave1 --strict`, archive the change, then
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean). Confirm after-archive facts relative current active baseline:
  scenarios 4 348 unchanged, ADRs 62 → 63, archived changes 341 → 342;
  requirements 1 524, capabilities 198, headers 620 (567+53), `source_cpp`
  249, CLI tools 20, modules 19 unchanged. Run `--check-change-facts` on the
  archived change.

## Workflow follow-up

- Next waves (separate changes): `com/publish-subscribe` 73, `app/runtime` 37,
  `app/application` 72, `exec/process-supervision` 78 and remaining hw/can
  capabilities; reuse the module-floor mechanism and truthfulness rule. Do not
  bulk-annotate in a single wave.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
