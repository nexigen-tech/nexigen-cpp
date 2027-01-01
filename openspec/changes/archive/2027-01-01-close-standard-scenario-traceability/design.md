# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD d18aa5d3`:

- 18 modules, 534 headers (480 public + 54 `detail/`), 276 `source_cpp`,
  22 CLI tools, **250 capabilities, 1 922 requirements, 5 909 scenarios**,
  140 ADRs, 435 archived changes;
- `quality/scenario-map.tsv`: **4 123 / 5 909 = 69.77 %** globally (residual
  1 786); 250 risk rows (`critical` 103, `standard` 97, `low` 50);
- `tier:critical` is closed at **2 699 / 2 699 = 100.00 %** (ADR 0128);
- `tier:standard`: **1 206 / 2 114 = 57.05 %** (floor 57.04, target 57.04,
  floor-only); **39 zero-floor standard capabilities carry 658 unbound
  scenarios**; another 250 unbound scenarios sit in partially bound standard
  capabilities;
- `tier:low`: 218 / 1 096 = 19.89 % (floor 19.89); 699 unbound scenarios in
  40 zero-floor low capabilities plus 179 partial;
- all 79 zero-bound capabilities already name registered test owners in
  `quality/traceability.tsv`, so the gap is primarily missing semantic
  `@scenario` annotations and focused tests for real gaps;
- policy constraints in `cmake/gen_scenario_map.py`: `tier:critical` must be
  floor/target 100.0 dated `2027-12-31`, while `tier:standard` and `tier:low`
  targets must remain below 100.00 %; floors are truncated measured shares
  `(bound * 10000 // total) / 100.0`; `--update-floors` raises stale floors and
  refuses validation errors; `check_ratchet.py` compares floors/risk rows with
  `HEAD` and allows only raises unless an ADR-backed exception is recorded;
- `cmake/gen_scenario_map.py` currently scans annotations only under `tests/`
  and `tools/*/tests/`, while `recorder/export` CLI assertions live in
  `tools/nexigen-export/export_cli_test.cpp`, `cli_errors_test.sh` and
  `mcap_output_test.cpp`; its `quality/traceability.tsv` row currently names
  only recorder tests.

### Standard zero-floor inventory (39 capabilities, 658 scenarios)

| Module | Caps | Scenarios | Capabilities (scenarios) |
|---|---:|---:|---|
| app | 1 | 21 | `app/telemetry-layout` (21) |
| chrono | 5 | 86 | `chrono/chrono-settings` (38), `chrono/chrono-sink` (23), `chrono/time-domain` (9), `chrono/chrono-snapshot` (8), `chrono/time-format` (8) |
| core | 9 | 107 | `core/meter-concepts` (20), `core/serialization` (18), `core/app-id` (13), `core/json-declarations` (11), `core/sink-concepts` (11), `core/log-level` (10), `core/settings-vocabulary` (9), `core/concepts` (8), `core/diagnostics` (7) |
| diagnostics | 3 | 47 | `diagnostics/stopwatch` (26), `diagnostics/scoped-stopwatch` (12), `diagnostics/stopwatch-state` (9) |
| exec | 4 | 48 | `exec/process-types` (14), `exec/machine-manifest` (12), `exec/subareas` (12), `exec/manifest-accessor` (10) |
| hw | 1 | 28 | `hw/can/virtual-bus` (28) |
| logging | 5 | 73 | `logging/log-daemon` (29), `logging/logger-concept` (27), `logging/null-logger` (7), `logging/log-level` (6), `logging/format-api` (4) |
| metrics | 2 | 47 | `metrics/metric-sinks` (36), `metrics/metric-concepts` (11) |
| recorder | 3 | 81 | `recorder/export` (47), `recorder/video-storage` (31), `recorder/schema-codegen` (3) |
| tools | 1 | 14 | `tools/can-support` (14) |
| tracing | 5 | 106 | `tracing/trace-daemon` (31), `tracing/trace-sinks` (28), `tracing/record-format` (20), `tracing/span-enums` (16), `tracing/tracer-concepts` (11) |
| **Total** | **39** | **658** | No low-tier or partially bound standard capability is in scope |

## Goals / Non-Goals

**Goals:**

- Bind all **658** unbound scenarios of the **39** baseline standard
  zero-floor capabilities with assertion-level annotations on existing tests
  first and focused tests only for genuinely uncovered scenarios.
- Soundly extend annotation scanning to registered tool-local test sources so
  `recorder/export` can bind its CLI test owner(s) without test relocation or
  duplicate wrappers.
- Raise and lock the resulting floors: 39 capability rows to `100.0` with
  current `N/N` reasons; global/module/tier floors raised to truncated measured
  shares; no floor lowered; standard/low targets remain below 100 and critical
  100 % policy unchanged.
- Add capability `quality/standard-scenario-traceability` (5 requirements /
  20 scenarios), add the standard zero-bound closure requirement to
  `quality/definition-of-done` (1 requirement / 2 scenarios), add closure
  fixture test/ADR 0142/docs/facts/archive closeout.

**Non-Goals:**

- No closure of the 250 unbound partial standard scenarios, the 878 unbound
  low-tier scenarios or `logview/presentation`/UI viewer capabilities; no
  re-tiering of capabilities or changing tier assignments.
- No policy change allowing standard/low 100 % targets, no change to critical
  floors/targets, no floor lowering or budget/coverage relaxation.
- No mutation, fuzzing, branch-coverage, release-bar or CI-artifact work.
- No production API/header/schema/contract/runtime behavior change; focused
  production fixes are only allowed for a real defect found by the audit and
  must be minimal, tested and recorded in ADR 0142 with a reviewed spec delta.
- No deletion or renaming of standard requirements/scenarios to inflate the
  bound share; no marking scenarios bound without a real assertion.

## Decisions

### D1 — One closure change with module-grouped annotation audit

Close all 39 baseline standard zero-floor capabilities in place (no transient
re-tiering or partial accept):

1. Snapshot baseline before edits: all 39 capability headings (658 scenario
   titles), registered test owners from `quality/traceability.tsv`, per-suite
   check counts/suite order, and affected CTest names/commands/timeouts/labels/
   resource locks (store under `/tmp/nexigen-standard-baseline/`, never
   commit). Confirm baseline `gen_scenario_map.py --root . --check`,
   `check_traceability.py --root .`, `check_ratchet.py --root .` and quality
   tests are green.
2. For each capability, map every Scenario heading to the existing test
   function/assertion that exercises its WHEN/THEN; place
   `// @scenario <capability>#<Scenario: heading>` (or `#` in Python/shell)
   immediately beside that assertion/test block. Add focused tests only where
   no existing assertion covers the scenario; prefer existing test executables
   and sources, keep every test file ≤1 500 lines, preserve all existing
   assertions/skips/order/CMake metadata.
3. Group work by module in `tasks.md`: `app` (21), `chrono` (86), `core` (107),
   `diagnostics` (47), `exec` (48), `hw` (28), `logging` (73), `metrics` (47),
   `recorder` (81, including the export tooling prerequisite), `tools` (14),
   `tracing` (106). After each module regenerate
   `quality/scenario-map.tsv` and run targeted suites.
4. Integrity rule: existing-test-first; no bulk header-level scenario lists;
   audit every new binding against its WHEN/THEN and record which scenarios
   needed new tests in ADR 0142's closure audit. If a real product defect is
   found, apply a minimal fix with a focused test and explicit reviewed spec
   delta; do not fake a binding for future/unimplemented behavior.
5. Target accounting:
   - Existing corpus after 658 bindings: global **4 781 / 5 909 = 80.91 %**
     (floor 80.91); `tier:standard` **1 864 / 2 114 = 88.17 %** (floor 88.17);
     `tier:low` unchanged 218 / 1 096 = 19.89 %; critical 2 699 / 2 699 =
     100.00 %.
   - With the 22 new guardrail scenarios (20 standard + 2 low): post-archive
     global **4 803 / 5 931 = 80.98 %** (floor 80.98); `tier:standard`
     **1 884 / 2 134 = 88.28 %** (floor 88.28); `tier:low`
     **220 / 1 098 = 20.03 %** (floor 20.03); `quality/definition-of-done`
     floor 35.29 (30/85); critical unchanged 2 699 / 2 699 = 100.00 %.

### D2 — Scan CMake-indexed tool-local test sources instead of moving export tests

Extend `cmake/gen_scenario_map.py` conservatively rather than relocating tests
or adding wrapper sources:

- **Decision:** keep existing roots (`tests/`, `tools/*/tests/`) and add
  tool-local test sources outside those roots that the build-free `CMakeIndex`
  already resolves to a unique registered CTest owner via `add_executable`
  sources or `add_test` command paths. Concretely, `tools/nexigen-export/`
  `export_cli_test.cpp`, `cli_errors_test.sh` and `mcap_output_test.cpp` are
  test-owned sources and become scannable through the `nexigen_export_cli`,
  `nexigen_export_cli_errors` and optional `nexigen_export_mcap` owners; the
  owner mapping and annotations stay subject to the existing single-owner,
  duplicate, unknown-scenario/capability and traceability-row checks.
  Annotations in non-test or unregistered tool sources are not scanned or
  counted (they cannot raise the share); scanned sources with zero or multiple
  owners fail closed as today. Update the `quality/traceability.tsv`
  `recorder/export` row to include the export CLI test owner(s) actually used
  by annotations, and add `gen_scenario_map.py` self-test/fixture coverage for
  a unique tool-local source, an ambiguous owner, and an annotation in a
  non-test tool source that must not count.
- **Why:** `recorder/export` has 47 scenarios whose strongest assertions are
  the real CLI regression suite in `tools/nexigen-export/`; the `CMakeIndex`
  already resolves those source paths to CTest owners, so scanning indexed test
  sources is a small, sound extension with low CMake churn. It also unlocks
  future tool-local suites without duplicating tests.
- **Alternatives considered:**
  - *Move export tests under `tools/nexigen-export/tests/`:* larger diff to
    CMake command paths/relative includes and test geography; unnecessary when
    the CMake index already knows the test sources.
  - *Add wrapper/alias test files under `tests/` or copy annotations:* creates
    duplicate sources/owners, risks duplicate `(capability, scenario)`
    annotations and separates annotations from real assertions.
  - *Blanket-scan all files under `tools/*/`:* would scan production sources and
    expose annotations in non-test code to ambiguous handling; least-privilege
    test-owned path selection is safer and easier to prove sound.
- Document the scanner rule in `cmake/gen_scenario_map.py`'s module docstring
  and `docs/agents/quality-gates.md`; update docs-gates tests if wording
  assertions exist.

### D3 — Floors, risk rows and sequencing around archive

- After annotations are complete for the 39 capabilities, regenerate
  `quality/scenario-map.tsv` (write mode) and update the 39
  `quality/traceability-risk.tsv` rows from floor `0.0` to `100.0`, refreshing
  each reason to the current bound/total form (for example:
  `behavior-bearing operational/user-visible contract; measured N/N scenarios
  bound; standard zero-floor closure (ADR 0142)`), keeping tier `standard` and
  any optional ADR column valid. Do not change any existing tier assignment or
  lower any existing floor. The new `quality/standard-scenario-traceability`
  risk row (`standard` / `100.0`, 20/20) and its owner row in
  `quality/traceability.tsv` (closure fixture + relevant gate tests) are added
  at archive closeout, because the capability's spec and scenarios only merge
  into `openspec/specs/` after archive and the active-change provisional
  annotations are not counted before then.
- Run `gen_scenario_map.py --root . --update-floors` before archive to raise
  stale existing-corpus floors (global 80.91; `tier:standard` 88.17; module rows
  app 80.86, recorder 100.0, tracing 81.49, core 94.60, exec 100.0, metrics
  80.20, logging 79.71, chrono 100.0, hw 68.91; com/canopen/synchro stay 100.0;
  `tier:low` remains 19.89; `tier:critical` stays 100.0/100.0/2027-12-31).
  Existing module ratchet rows are updated; no new module scope rows are added
  because every affected capability has a 100.0 per-capability floor and the
  change keeps the gate registry stable.
- Active-change guardrail scenarios are provisional until archive; after
  archive merges the 22 new scenarios, run `--update-floors` again in workflow
  follow-up to raise final post-archive floors (global 80.98, standard 88.28,
  low 20.03, DoD 35.29) without lowering anything; verify `--update-floors` is
  idempotent (second run zero changes) and `--check` reports
  `capabilities_below_floor 0`, critical 100.00 %, and no stale floors.
- New scenario/risk rows sort/append consistently with existing registries;
  no manual floor math replaces `--update-floors`.

### D4 — Guardrail capability, closure fixture, ADR and documentation

- New capability `quality/standard-scenario-traceability` (5 requirements /
  20 scenarios) defined in the change specs; new closure requirement in
  `quality/definition-of-done` (1 requirement / 2 scenarios).
- Add `tests/quality/standard_scenario_traceability_test.py` (≤1 500 lines)
  carrying `@scenario` annotations for all 20 new capability scenarios plus
  the 2 new `quality/definition-of-done` scenarios:
  - repository closure check derives specs/map/risk and asserts 39/39
    baseline standard zero-floor capabilities at 100 % (658/658 scenarios), all
    39 risk rows floor `100.0` with current `N/N` reasons, standard/global/tier
    floors match truncated measured shares, critical policy unchanged, 22 new
    guardrail scenarios bound, and `recorder/export` 47/47 bound through its
    listed tool-local owner(s);
  - temporary fixture trees invoke real gates for ambiguous tool-local test
    owner, non-test tool-source annotation not counting, duplicate/unresolved
    standard annotation, stale floor, and lowered-floor rejection; also assert
    valid bound/raised-floor fixtures pass and read-only check behavior;
  - test registered in both Python CTest branches as
    `nexigen_standard_scenario_traceability_test` (`LABELS "quality"`,
    timeout 300, `SKIP_RETURN_CODE 77` fallback), mirroring
    `nexigen_critical_scenario_traceability_test`.
- Update `cmake/gen_scenario_map.py --self-test` and existing quality fixture
  tests (`tests/quality/scenario_map_soundness_test.py`,
  `tests/quality/traceability_floor_ratchet_test.py`,
  `tests/quality/quality_gates_docs_gate_test.py`, and `traceability_risk_test.py`
  if affected) for tool-local source scanning, the new closure expectations
  and docs wording; verify all pass.
- Add ADR 0142 `docs/adr/0142-standard-traceability-closure.md` (Accepted
  2026-12-31: baseline inventory, 39 capability/658 scenario closure, existing-
  test-first annotation and added-test disposition audit, tool-local scanner
  decision and rejected alternatives, floor/risk policy updates, verification
  commands and final facts) and index it in `docs/adr/README.md`. Update
  `CHANGELOG.md`, `docs/agents/quality-gates.md` scanner/closure prose, the
  generated quality-gates summary, active architecture/overview/brief/README
  facts if they hardcode counts, and archive closeout records per ADR 0127
  (`record_archive_fact_corrections.py --write --successor
  close-standard-scenario-traceability --date 2026-12-31` if archive fact drift
  requires it). No public headers, schemas, contracts or build budgets change.

## Risks / Trade-offs

- **[Annotation theater — binding without real assertions]** -> Baseline
  snapshot + assertion-level placement rule + per-capability closure audit in
  ADR 0142; focused tests for every real gap; spot-check newly bound scenarios;
  never weaken/rename specs to inflate the share.
- **[Test file growth beyond 1 500 lines]** -> Annotations are comments and add
  negligible size; monitor `cmake/check_test_size.py` (registry remains
  `# ceiling 0`); place focused tests in existing sources where room remains or
  add bounded ≤1 500-line test files with CTest registration.
- **[Test-cycle budget overrun]** -> Annotation-only binding adds zero runtime;
  focused tests extend existing executables/suites and are measured against
  `quality/test-cycle-budget.tsv`; no budget relaxation; heavy builds/tests
  run sequentially with `-j 64`.
- **[Tool-local scanner widens soundness surface]** -> Scan only CMake-indexed
  tool test sources outside existing roots; preserve fail-closed checks for
  unique owner, duplicates, unresolved/unknown names and traceability row
  owner; fixture proves non-test tool source annotations do not count and
  ambiguous owners fail.
- **[Standard target cannot be 100 %]** -> Closure yields 88.17 % (pre) /
  88.28 % (post) standard with below-100 target preserved; no policy change
  attempted; no capability re-tiering.
- **[Floor ordering / stale-floor errors across archive]** -> Regenerate map
  and update floors pre-archive for the existing corpus; after archive update
  guardrail scenarios/facts and run `--update-floors` again; assert no floor is
  lowered and idempotence on the second run.
- **[COM-specific test owners]** -> Existing test owners already cover COM
  daemon suites; validate affected COM-only suites in COM matrix cells,
  COM-free cells keep building, and no new target/dependency is introduced.
- **[Scope creep into low tier or partial standard]** -> Tasks enumerate only
  the 39 baseline zero-floor standard capabilities; `logview/presentation`,
  `hw/can/viewer-session`, quality low-tier capabilities and partial standard
  tails are explicitly out of scope.

## Migration Plan

1. Snapshot baseline evidence and confirm clean static/quality gates.
2. Extend `cmake/gen_scenario_map.py` tool-local scanning and fixtures; update
   `recorder/export` owners; implement annotated/focused tests module by module.
3. Regenerate map, update risk rows/reasons and pre-archive floors; add
   guardrail specs/tests/ADR/docs/summary; verify static gates, quality tests,
   and the sequential `scripts/validate.sh --tier ci --j 64` plus eight-cell
   matrix and coverage tiers.
4. Archive the change; closeout updates post-archive facts/floors, README/
   architecture facts, ADR/ledger records as required, and re-runs strict
   validation and quality gates. Rollback is a normal revert (test/annotation
   and Python-gate changes only; no production runtime state or schema
   migration).
