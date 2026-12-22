# Tasks

Tests, ratchet/map records, ADR and docs only: no production `include/`/
`src/`/`tools/` implementation, no CMake targets or new compiled test
targets, no threshold/ratchet/coverage/compile-budget/test-cycle-budget
changes, no test removal/relaxation and no spec delta (`skip_specs: true`).

## 0. Baseline

- [x] 0.1 Confirm clean baseline after `specs-and-requirements-closeout`:
  19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 83 ADRs,
  367 archived changes; scenario map 1 280 / 4 374 = 29.26 % (floor 29.26,
  residual 3 094); 67 ratchet gates; `openspec list` empty; `git status`
  clean; `openspec validate --specs --strict` 198/0. Stop if another active
  change exists.
- [x] 0.2 Record selected capability inventory: `recorder/telemetry-capture`
  47, `logging/logging-settings` 47, `canopen/core` 47,
  `hw/can/canopen-viewer` 44; total **185** additions, all currently 0 bound,
  all headings unique. Confirm target suites exist:
  `tests/recorder/recorder_test.cpp`,
  `tests/logging/settings_test.cpp`,
  `tests/canopen/canopen_core_test.cpp`,
  `tools/nexigen-canview/tests/canopen_test.cpp` and
  `canopen_presentation_test.cpp`.

## 1. Bind `recorder/telemetry-capture` (47 scenarios)

- [x] 1.1 Read `openspec/specs/recorder/telemetry-capture/spec.md` and map
  all 47 headings to assertions in `tests/recorder/recorder_test.cpp` (and
  existing recorder support): suite-wide single-writer capture,
  per-application channel identity, byte-verbatim frame storage, loss/gap
  records, no fabricated loss coverage, session time binding/calibration,
  lifecycle/clean shutdown, opt-in configuration, export compatibility,
  collector configuration serialization, event channel capture,
  instrumentation counters, blocking collection without polling,
  suite-scoped capture and schema-carrying event capture. Keep wave-5
  `recorder/raw-storage` annotations intact.
- [x] 1.2 Add exact `// @scenario recorder/telemetry-capture#<heading>`
  annotations beside real assertions/tests; add focused deterministic
  assertions in the same existing file where missing. Preserve test
  names/order/assertions; no fixed sleeps/retries/production hooks and no
  production recorder edits.
- [x] 1.3 Run `python3 cmake/gen_scenario_map.py --root .` and verify 47 new
  recorder rows; run `nexigen_recorder_tests` in COM and COM-free builds.

## 2. Bind `logging/logging-settings` (47 scenarios)

- [x] 2.1 Read `openspec/specs/logging/logging-settings/spec.md` and map all
  47 headings to assertions in `tests/logging/settings_test.cpp` (and existing
  logging support/related suites): environment overrides, best-effort invalid
  input, serializable diagnostics, status/presence semantics, merged settings
  application to logger configs, uniform logger initialization, explicit
  compile-time capacity checks, default capacities, message-capacity
  presence, cold-path loading, explicit settings source, file→environment
  precedence and runnable single-file example.
- [x] 2.2 Add exact `// @scenario logging/logging-settings#<heading>`
  annotations beside real assertions/tests; add focused deterministic
  assertions in existing suites where missing. Preserve test
  names/order/assertions and production logging code.
- [x] 2.3 Run the scenario-map generator and verify 47 new logging rows; run
  `nexigen_logging_tests` in COM and COM-free builds.

## 3. Bind `canopen/core` (47 scenarios)

- [x] 3.1 Read `openspec/specs/canopen/core/spec.md` and map all 47 headings
  to assertions in `tests/canopen/canopen_core_test.cpp` (and existing
  canopen fixtures/support): EDS/DCF immutable dictionaries, bit-exact PDO
  unpacking, SDO expedited/segmented/abort/timeout/oversized, COB-ID
  routes/defaults/overrides/conflicts, canonical vocabulary/JSON,
  transport/UI independence, PDO configuration after OD writes, NMT/
  heartbeat/EMCY/SYNC decoding, EMCY/SDO abort names, passive monitor state
  and canonical serialization of new protocol values.
- [x] 3.2 Add exact `// @scenario canopen/core#<heading>` annotations beside
  real assertions/tests; add focused deterministic assertions in the same
  suite where missing. Preserve test names/order/assertions and production
  canopen code.
- [x] 3.3 Run the scenario-map generator and verify 47 new canopen rows; run
  `nexigen_canopen_tests` (and affected `nexigen_canopen_decode_tests`) in a
  configured build.

## 4. Bind `hw/can/canopen-viewer` (44 scenarios)

- [x] 4.1 Read `openspec/specs/hw/can/canopen-viewer/spec.md` and map all 44
  headings to assertions in the existing tool-local canview suite
  `tools/nexigen-canview/tests/canopen_test.cpp`,
  `canopen_presentation_test.cpp` (and related existing tests as needed):
  shared EDS dictionaries/bindings, per-channel COB-ID routing, NMT state,
  EMCY/SDO/PDO decoding, dynamic PDO remapping, binding reindex, explicit
  presentation, bounded CANopen state, reproducible offline decoding and
  diagnosable/serializable vocabulary. Keep wave-4 `hw/can/viewer`
  annotations intact.
- [x] 4.2 Add exact `// @scenario hw/can/canopen-viewer#<heading>`
  annotations beside real assertions/tests; add focused deterministic
  assertions in existing tool-local tests where missing. No production
  canview edits, no GUI-only assumptions in headless tests and no false
  annotations for unobservable UI behavior.
- [x] 4.3 Run the scenario-map generator and verify 44 new hw rows; run
  `nexigen_canview_tests` in a canview/viewers build (`scripts/validate.sh
  --tier viewers --j 64` or configured `-DNEXIGEN_BUILD_CANVIEW=ON` tree).

## 5. Ratchet, ADR and documentation

- [x] 5.1 Update only `traceability.scenario` rows in
  `quality/ratchet.tsv` (67 gates unchanged), keeping all other rows and
  unchanged module rows byte-identical:
  - global `-` floor 29.26 → **33.49**, ADR `0085-scenario-traceability-wave6.md`;
  - `recorder` 29.67 → **55.49**, ADR 0085;
  - `logging` 30.22 → **42.06**, ADR 0085;
  - `canopen` 8.10 → **50.45**, ADR 0085;
  - `hw` 33.24 → **45.13**, ADR 0085;
  - keep `app` 59.17, `com` 68.02, `core` 8.63, `exec` 61.43, `metrics`
    23.68, `chrono` 24.46, `tracing` 19.55, `synchro` 100.0 unchanged. If
    final counts differ, use actual truncated measured floors and record in
    ADR 0085; never lower/remove a row.
- [x] 5.2 Regenerate `quality/scenario-map.tsv` with
  `python3 cmake/gen_scenario_map.py --root .` and verify `--check`:
  **1 465 data rows / 1 465 unique annotations**, global **1 465 / 4 374 =
  33.49 %**, residual **2 909**, 67 gates, all headings recognized, no
  duplicate annotation pairs/headings, existing 1 280 rows preserved.
- [x] 5.3 Add `docs/adr/0085-scenario-traceability-wave6.md` (Accepted,
  2026-12-22) with baseline, capability table (185 additions), truthful
  annotation-to-test mapping/evidence, updated floors/67 gates, residual
  2 909, deferred next candidates/reasons (`quality/definition-of-done` 55,
  `logview/presentation` 50, `recorder/export` 47 + scanner root note,
  `canopen/observability` 43, `hw/can/viewer-session` 41,
  `core/thread-management` 39, etc.), rejected alternatives and verification.
  Add its row to `docs/adr/README.md` (area map and ADR index). Add ADR 0085
  in closeout after pre-archive static gates; if added earlier, update
  `expected-facts.tsv` `before` `adrs` 83 → 84 (after stays 84).
- [x] 5.4 Update `docs/agents/quality-gates.md` scenario-binding section
  (1 465 / 4 374 = 33.49 %, floors above, 67 gates, residual 2 909, deferred
  candidates); `docs/architecture.md` traceability row;
  `docs/project-brief.md`; `docs/project-overview.md`;
  `docs/project-overview-rus.md` (+ regenerate `docs/project-overview-rus.doc`
  with `python3 scripts/regenerate-rus-docs.py`); `quality/traceability.tsv`
  notes if needed; `CHANGELOG.md`. Sync stale active-prose scenario counts to
  final wave-6 values. No spec delta; keep `.openspec.yaml` `skip_specs: true`.

## 6. Verification, full matrix and archive

- [x] 6.1 Run targeted/static checks sequentially: `openspec validate
  scenario-traceability-wave6 --strict`; `python3 cmake/gen_scenario_map.py
  --self-test` and `--root . --check`; `python3 cmake/check_ratchet.py --root
  .` (67 gates); `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`.
- [x] 6.2 Run affected suites in COM and COM-free builds
  (`nexigen_recorder_tests`, `nexigen_logging_tests`,
  `nexigen_canopen_tests` and affected decode tests, plus
  `nexigen_canview_tests` in a canview/viewers build). Run canonical coverage
  tiers sequentially with `-j 64` and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all eight PASS, zero failures, existing
  named skips only; record timings in ADR 0085/CHANGELOG; do not commit
  generated logs.
- [x] 6.3 Archive closeout: `graphify update .`; archive the change (skip
  specs); regenerate `quality/scenario-map.tsv` (1 465 / 4 374 = 33.49 %);
  refresh generated facts regions with `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean);
  verify facts: modules 19, headers 608 (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 84, archived changes 368. Regenerate
  `docs/project-overview-rus.doc`.
- [x] 6.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`adrs: 84`, `archived_changes: 368`; plus
  ensure `public-installable-closeout` and earlier corrections
  `headers_public: 555`, `headers_detail: 53`, `adrs: 81/82/83`,
  `archived_changes: 365/366/367` are present) with exact `amendment.md`
  references where missing; re-verify. Confirm `docs/adr/README.md` lists all
  84 ADRs, run final `openspec validate --specs --strict`, `openspec validate
  --archived --strict`, `scripts/run-quality-gates.sh`, and verify
  `openspec list` empty and `git status` clean after commit (or report
  uncommitted if no commit was requested).
