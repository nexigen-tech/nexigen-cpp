# Proposal

> **State note (2026-12-20):** this change was archived before implementation
> (`0/16` tasks) and has been restored to the active changes tree. The main
> `quality/definition-of-done` spec already carries the five-scenario
> requirement merged by that premature archive; the implementation, module
> floors, ADR 0064 and documentation work below are still required. Baseline
> facts are refreshed to the current tree after `coverage-debt-wave3`.

## Why

Capability traceability is mechanically enforced (198/198 capabilities bound to
existing tests), but scenario-level binding is still only **9 / 4 348 =
0.21 %** against the 100 % target in `quality/ratchet.tsv`
(`traceability.scenario - 0.15 100.0 2027-03-31`). All nine current bindings
are partial capability starts:

| Capability | Bound / scenarios |
|---|---:|
| `core/result` | 6 / 24 |
| `canopen/decoders` | 3 / 9 |

`cmake/gen_scenario_map.py` scans `// @scenario <capability>#<exact Scenario:>`
annotations under `tests/` (`.cpp/.hpp/.sh`), validates capability and scenario
names against `openspec/specs`, writes `quality/scenario-map.tsv`, and enforces
one global floor and a 100 % target. It has no per-module floor, so a large
set of annotations in one subsystem can mask regressions or a stalled wave in
another.

Wave 1 should therefore be a bounded, auditable first slice of critical
runtime paths plus the mechanism to ratchet staged progress without pretending
all 4 348 scenarios are covered. Target capabilities (all scenario names exact):

| Capability | Total scenarios | Existing | Wave-1 additions |
|---|---:|---:|---:|
| `core/result` (complete) | 24 | 6 | 18 |
| `canopen/decoders` (complete) | 9 | 3 | 6 |
| `exec/instance-lifecycle` | 15 | 0 | 15 |
| `synchro/generator` | 34 | 0 | 34 |
| `synchro/consumer` | 38 | 0 | 38 |
| `synchro/protocol` | 26 | 0 | 26 |
| `hw/can/transport` | 27 | 0 | 27 |
| **Total** | **173** | **9** | **164** |

The main spec already contains the five-scenario requirement (4 348
scenarios); the wave-1 global bound share is 173 / 4 348 = **3.98 %** (floor
rounded down to 3.97 %), up from 0.21 %. Per-module bound shares are `core`
24/278 = 8.63 %, `canopen` 9/111 = 8.10 %, `exec` 15/459 = 3.26 %, `hw`
27/370 = 7.29 % and `synchro` 98/98 = 100.0 %.

Baseline facts on the current tree (2026-12-20, after `coverage-debt-wave3`
archived and this change restored active): 19 modules, 620 headers (567 public
+ 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524
requirements, 4 348 scenarios, 62 ADRs, 341 archived changes;
`quality/scenario-map.tsv` has 9 data rows.

## What Changes

- **Add a first critical wave of exact `@scenario` bindings** (164 new, total
  173) in existing `tests/` sources only, using existing CTest test binaries and
  shell tests; no production code/header/API/behavior changes:
  - complete the two already-started capabilities `core/result` (+18) and
    `canopen/decoders` (+6) by binding the remaining scenario headings in
    `tests/core/` and `tests/canopen/` tests to the assertions that verify them;
  - bind `exec/instance-lifecycle` (15) in `tests/exec/` lifecycle/instance-I/O
    tests;
  - bind all `synchro/{generator,consumer,protocol}` scenarios (34+38+26=98) in
    `tests/synchro/` generator/consumer/protocol/runner/integration tests;
  - bind `hw/can/transport` (27) in `tests/hw/can/` transport/bridge/virtual-bus
    tests/scripts.
  - An annotation is added only beside an existing assertion that genuinely
    verifies that exact scenario; when a scenario lacks an assertion, add a
    focused deterministic assertion/test in the same existing suite first
    (still no production edit), keeping test CCN within 15 and preserving all
    existing names/assertions. No comment-only/false annotations.
- **Extend `cmake/gen_scenario_map.py` with staged per-module ratchet rows.**
  - Parse all `traceability.scenario` rows in `quality/ratchet.tsv`: global
    scope `-` and staged module scopes (`core`, `canopen`, `exec`, `hw`,
    `synchro` in this wave). Unknown module scopes error; per-module bound
    share = annotated scenarios whose capability first segment equals scope /
    all scenarios in that module; global share remains over all 4 348.
  - `--check` enforces each row's floor and keeps target 100 %; errors name
    scope, measured share and floor (or target violation). Add/refresh
    `--self-test` for global and module floor pass/fail, unknown scope,
    dangling/unknown annotations; register a CTest self-test entry if one is
    not already present.
- **Raise the traceability ratchet to measured wave-1 values.**
  - `traceability.scenario - 3.97 100.0 2027-03-31 0064-scenario-traceability-wave1.md`
    (floor rounded down from final measured share; target 100 stays dated
    2027-03-31);
  - add module rows for the five wave-1 modules with floor set to the measured
    module share rounded down to two decimals (expected `core 8.63`, `canopen
    8.10`, `exec 3.26`, `hw 7.29`, `synchro 100.0`), target 100.0 except where
    already complete (`synchro` target=floor=100.0 date `-`), target date
    2027-03-31 for rows with target > floor, adr
    `0064-scenario-traceability-wave1.md`. Never lower an existing row.
  - Regenerate `quality/scenario-map.tsv` (header +173 rows).
- **Spec and ADR 0064.** Add a `quality/definition-of-done` spec delta modifying
  the scenario-binding requirement to report global and staged module shares
  and add the per-module-floor-failure scenario. Write ADR 0064 with baseline,
  wave table, annotation/test mapping, no-false-binding rule, generator/ratchet
  changes, final measured shares/floors and verification. Update
  `docs/agents/quality-gates.md` (scenario section/rows), `docs/architecture.md`,
  project briefs/overviews current traceability stats, paired Russian `.doc`
  if edited, `quality/traceability.tsv` quality/definition-of-done note/tests,
  `CHANGELOG.md`.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: scenario-level binding is reported globally
  and per staged module with monotonic shares, floors and 100 % targets in the
  single quality ratchet; a module share below its declared floor fails naming
  the module, share and floor. Existing capability binding and anomaly
  rejection rules stay unchanged.

## Impact

- **Files:** existing `tests/core/`, `tests/canopen/`, `tests/exec/`,
  `tests/synchro/`, `tests/hw/can/` test sources/scripts (annotations and
  focused gap assertions only), `cmake/gen_scenario_map.py`,
  `tests/CMakeLists.txt`/`tests/quality` only if adding the generator
  self-test CTest entry, `quality/{scenario-map.tsv,ratchet.tsv,
  traceability.tsv}`, `docs/adr/0064-scenario-traceability-wave1.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md` and paired Russian
  `.doc` if changed, `CHANGELOG.md`, and
  `openspec/changes/scenario-traceability-wave1/specs/quality/definition-of-done/spec.md`.
  No files under `include/`, `src/`, `tools/`, public/support headers, module
  graph, coverage exclusions or target graph change.
- **Behavior / performance:** comments/assertions and quality tooling only; no
  production runtime/API/CLI behavior or compile-surface change.
- **Gates:** `gen_scenario_map.py --self-test` and `--check`,
  `check_ratchet.py`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_docs_links.py`, `check_vocabulary.py`,
  `scripts/run-quality-gates.sh`, affected test binaries/scripts, canonical
  coverage tiers sequentially and full sequential
  `scripts/run-test-matrix.sh -j 64` (all 8 cells PASS, zero failures).
- **Expected facts after archive (baseline current active tree):** modules 19,
  headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 524, scenarios 4 348 unchanged; ADRs
  62 → 63, archived changes 341 → 342. The main spec already has the
  five-scenario requirement; implementation still adds ADR 0064 and archives
  this change. Refresh baseline cells if another active change archives first.
