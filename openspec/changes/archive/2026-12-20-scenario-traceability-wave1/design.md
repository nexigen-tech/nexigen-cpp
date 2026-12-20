# Design

## Context

`cmake/gen_scenario_map.py` currently:
- scans `openspec/specs/**/spec.md` for `Scenario:` headings, grouped by
  capability (198 capabilities, 4 348 scenarios; the five-scenario
  `quality/definition-of-done` requirement is already in the main spec from the
  premature archive);
- scans `tests/**/*.{cpp,hpp,sh}` for `@scenario <capability>#<scenario>`
  comments, validates exact names, deduplicates `(capability, scenario)` and
  writes `quality/scenario-map.tsv` with columns
  `capability, scenario, test, source, line`;
- reads `traceability.scenario` rows from `quality/ratchet.tsv` (currently
  first/global row scope `-`, floor 0.15, target 100.0 dated 2027-03-31) and
  with `--check` fails when global share < floor or target != 100;
- maps capability to CTest `nexigen_<module>_tests` by first segment; the
  annotation source must live under `tests/` and the gate validates only
  capability/scenario names, not that the annotation is placed beside a true
  assertion (review responsibility).

Wave 1 selects seven capabilities (table in `proposal.md`) with 173 final
bindings / 4 348 scenarios = 3.98 % global; per-module shares are computed
from the same authoritative spec headings:
- `core`: 24 / 278 = 8.633 % → floor 8.63;
- `canopen`: 9 / 111 = 8.108 % → floor 8.10;
- `exec`: 15 / 459 = 3.268 % → floor 3.26;
- `hw`: 27 / 370 = 7.297 % → floor 7.29;
- `synchro`: 98 / 98 = 100.0 % → floor/target 100.0, date `-`.
No other module gets a row in this wave; later waves add their module rows.

## Goals / Non-Goals

**Goals:**

- Bind all scenarios of the seven wave-1 capabilities with exact, truthful
  `@scenario` annotations next to existing/new deterministic assertions.
- Add module-scoped enforcement to `gen_scenario_map.py --check`, reading
  multiple `traceability.scenario` rows from `quality/ratchet.tsv` without
  breaking the global row or output path/schema.
- Raise the global scenario ratchet floor to the measured wave-1 share, add
  five module rows, and keep target at 100 % (dated 2027-03-31 where target >
  floor).
- Add spec delta for global+module reporting/floor failure; ADR 0064 and docs
  with exact inventory and evidence. No production behavior/API changes.

**Non-Goals:**

- No bulk annotation of all 4 348 scenarios; wave 1 is exactly the seven
  capabilities above (remaining 4 175 unbound scenarios stay for later waves).
- No weakening/renaming capability binding, no automatic code parsing to guess
  annotations without assertions, no CI retry or annotation allowlist.
- No production edits; tests/annotations/scripts/docs only. No coverage
  ratchet, compile-surface, module, header, target or package changes.

## Decisions

### D1. Truthful annotation protocol and test placement

- For each wave-1 capability, read `openspec/specs/<capability>/spec.md` and
  list exact scenario headings. For each heading, locate the existing test in
  `tests/<module>/` that actually exercises its behavior and put
  `// @scenario <capability>#<exact heading>` (or `# @scenario ...` in a shell
  test) immediately above the test/assertion block. One annotation may cover a
  test function/block with multiple assertions; duplicate annotation rows for
  same pair are deduped by generator but keep only one canonical annotation.
- If no assertion verifies a scenario, add a deterministic assertion or a
  focused test in the existing test source/binary (no new compiled target),
  preserving existing test names/order/assertions and CCN ≤15 (target ≤12).
  Prefer injected clocks/fake drivers/temp dirs; no fixed sleeps/timeout
  inflation. Never annotate a comment alone or claim behavior a test does not
  assert.
- Target source map (existing files; add files only if a module's tests need a
  new helper under `tests/`, not a new CTest target):
  - `core/result` (24, +18): `tests/core/core_test.cpp`,
    `tests/core/diagnostic_test.cpp`, `json_free_light_test.cpp`,
    `json_free_vocabulary_test.cpp`, `mandate_standalone_test.cpp` as applicable.
  - `canopen/decoders` (9, +6): `tests/canopen/decode_golden_test.cpp`,
    `decode_test.cpp`, `decode_edges_test.cpp`, `decode_fixtures.hpp`,
    `decode_main.cpp` (shell annotation possible).
  - `exec/instance-lifecycle` (15): `tests/exec/instance_io_test.cpp`,
    `instance_stop_test.cpp`, `app_suite_test.cpp`, `manifest_accessor_test.cpp`
    and existing suite tests covering layout/resource/exit/settings JSON/
    hostile input/start metadata.
  - `synchro/generator` (34), `synchro/consumer` (38), `synchro/protocol` (26):
    `tests/synchro/generator_test.cpp`, `consumer_test.cpp`, `protocol_test.cpp`,
    `schedule_tracker_test.cpp`, `runner_test.cpp`, `integration_test.cpp`,
    compile-surface probes/scripts where the exact scenario is tested.
  - `hw/can/transport` (27): `tests/hw/can/can_transport_test.cpp`,
    `can_bridge_test.cpp`, `can_vocabulary_test.cpp`, `can_virtual_e2e.sh`,
    `can_decode_smoke.sh`/fixture tests as matching scenarios.
- No production file changes; tests under `tests/` are not product coverage
  denominator. Re-run affected suites after each batch to prove 100% pass.

### D2. Per-module ratchet support in `cmake/gen_scenario_map.py`

- Replace single-row `ratchet()` with a parser returning all
  `traceability.scenario` rows as `scope -> (floor, target)`. Require global row
  scope `-`; module rows have scope equal to a module present in spec
  capabilities; unknown non-`-` scope is an error. Keep existing target=100
  check for every row. Existing malformed/missing ratchet/row errors remain.
- Compute `module_of(capability) = capability.split('/', 1)[0]`; build totals
  and bound counts globally and per module. Global share remains
  `100*bound/total`; module share `100*bound_module/total_module`. Module rows
  not present in ratchet are not required in wave 1 (staged adoption); a row
  for a module with zero scenarios errors. With `--check`, failure messages:
  `scenario: bound share X% is below the floor Y% for module Z` (global keeps
  current wording or includes scope), and target mismatch names scope/target.
  Print global and module shares/floors summary.
- Keep `quality/scenario-map.tsv` schema unchanged (ability to inspect
  capability/scenario/test/source/line). `gen_scenario_map.py --root .`
  regenerates it; `--check` does same plus enforcement (existing behavior).
- Extend `--self-test` fixtures: two capabilities in two modules with
  annotations; global floor pass/fail; module floor pass/fail; unknown module
  scope error; target !=100 error on module row; dangling/unknown scenario
  annotation errors retained. Add/refresh CTest entry
  `nexigen_scenario_map_selftest` (if not already registered) invoking
  `cmake/gen_scenario_map.py --self-test`; update traceability notes/tests for
  `quality/definition-of-done`.

### D3. Ratchet rows and spec delta

- Expected final rows after annotations (4 348 total scenarios already in the
  main spec):
  - `traceability.scenario\t-\t3.97\t100.0\t2027-03-31\t0064-scenario-traceability-wave1.md`
    (3.97 is floor rounded down from 173/4348 = 3.9788 %; if final measured
    differs by one scenario, set floor = floor down to two decimals of actual
    share and record actual in ADR).
  - `traceability.scenario\tcore\t8.63\t100.0\t2027-03-31\t0064...`
  - `traceability.scenario\tcanopen\t8.10\t100.0\t2027-03-31\t0064...`
  - `traceability.scenario\texec\t3.26\t100.0\t2027-03-31\t0064...`
  - `traceability.scenario\thw\t7.29\t100.0\t2027-03-31\t0064...`
  - `traceability.scenario\tsynchro\t100.0\t100.0\t-\t0064...`
  All rows valid per `check_ratchet.py` (gate `traceability.scenario` appears
  in ADR 0064; target >= floor; target>floor has date; floor raises above old
  0.15; no row lowered). `gen_scenario_map.py --check` passes.
- Spec delta `openspec/changes/scenario-traceability-wave1/specs/quality/definition-of-done/spec.md`
  modifies requirement `Capabilities are bound to tests and scenario binding
  ratchets`: capability binding unchanged; scenario binding global and per
  staged module; floors/targets in quality ratchet; module-floor failure names
  module/share/floor. Keep the four existing scenario names and add
  `Per-module staged floor falls` (net +1 scenario).
- ADR 0064 (`docs/adr/0064-scenario-traceability-wave1.md`, Accepted,
  2026-12-20): baseline 9/4348=0.21 %, capability table, 173/4348=3.98 %
  outcome, module floors, annotation/assertion policy, generator extension,
  residual 4 175 unbound scenarios and next-wave candidates (`com/publish-subscribe`
  73, `app/runtime`37, `app/application`72, `exec/process-supervision`78,
  `hw/can` remaining), verification evidence. No production edits.

### D4. Docs, verification, archive

- Update `docs/agents/quality-gates.md` scenario-binding section (module rows,
  current global/module shares, staged wave semantics), `docs/architecture.md`
  quality-gates traceability row, project brief/overviews current stats
  (`173 / 4348 = 3.98 %` and target/floors) and regenerate paired
  `docs/project-overview-rus.doc` when Russian article changes,
  `quality/traceability.tsv` note/tests for `quality/definition-of-done`,
  `CHANGELOG.md`.
- Verification: `openspec validate scenario-traceability-wave1 --strict`;
  `gen_scenario_map.py --self-test` and `--root . --check`; `check_ratchet.py`
  (all ratchet gates accepted); `check_traceability.py`; affected core/
  canopen/exec/synchro/hw test suites in COM/COM-free where applicable;
  `check_complexity.py --threshold 15`; `scripts/run-quality-gates.sh`;
  canonical coverage tiers sequentially `-j 64` (no product changes expected,
  but verify floors unchanged); full sequential
  `scripts/run-test-matrix.sh -j 64` (8 PASS, zero failures, only existing
  named skips); docs gates. Record evidence in ADR 0064/CHANGELOG; no logs
  committed. After archive facts: requirements 1 524 unchanged, scenarios
  4 348 unchanged (main spec already carries the delta scenario), ADRs
  62 → 63, archived changes 341 → 342; headers/source/modules/CLI/capabilities
  unchanged.
