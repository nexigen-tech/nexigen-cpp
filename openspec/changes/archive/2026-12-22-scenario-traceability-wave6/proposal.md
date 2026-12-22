# Proposal

## Why

After `scenario-traceability-wave5`, scenario traceability is **1 280 / 4 374 =
29.26 %** (floor 29.26, residual 3 094) with **67 ratchet gates**. The next
wave should continue binding the largest remaining capabilities that already
have deterministic, scanned test suites, without production edits, new
compiled targets or CMake changes.

Selected wave-6 capabilities:

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `recorder/telemetry-capture` | `recorder` | 47 | 0 | 47 | 47 |
| `logging/logging-settings` | `logging` | 47 | 0 | 47 | 47 |
| `canopen/core` | `canopen` | 47 | 0 | 47 | 47 |
| `hw/can/canopen-viewer` | `hw` | 44 | 0 | 44 | 44 |
| **Total** | | **185** | **0** | **185** | **185** |

Expected result after this wave: **1 465 / 4 374 = 33.49 %** globally
(1 465/4 374 = 33.4934 %, floor truncated to **33.49**), residual **2 909**
unbound scenarios. Updated module floors (share truncated to two decimals;
target 100.0 dated 2027-03-31, ADR 0085):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 465 / 4 374 | 33.49 % (33.4934 %) | **33.49** (was 29.26) |
| `recorder` | 101 / 182 | 55.49 % (55.4945 %) | **55.49** (was 29.67) |
| `logging` | 167 / 397 | 42.07 % (42.0655 %) | **42.06** (was 30.22) |
| `canopen` | 56 / 111 | 50.45 % (50.4505 %) | **50.45** (was 8.10) |
| `hw` | 167 / 370 | 45.14 % (45.1351 %) | **45.13** (was 33.24) |

Existing rows stay byte-identical: `app` 59.17, `com` 68.02, `core` 8.63,
`exec` 61.43, `metrics` 23.68, `chrono` 24.46, `tracing` 19.55, `synchro`
100.0. No new module rows are needed, so the ratchet stays **67 gates** (four
existing module rows and the global row are raised).

`quality/definition-of-done` (55) and `logview/presentation` (50) are deferred
to dedicated quality-gate and UI/viewer waves: the former spans gate
self-tests/CI contracts and the latter needs viewer/Xvfb presentation checks.
`recorder/export` (47) is deferred because its CLI assertions live in
`tools/nexigen-export/export_cli_test.cpp`, outside the current scanner roots
(`tests/` and `tools/*/tests/`); a later tooling/scanner step can bring it in.

Baseline after `specs-and-requirements-closeout` (2026-12-22): 19 modules, 608
headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 83 ADRs, 367 archived
changes; scenario map 1 280 / 4 374 = 29.26 % (floor 29.26, residual 3 094);
67 ratchet gates.

## What Changes

- **Bind all 185 scenarios of the four wave-6 capabilities** with exact,
  truthful `@scenario <capability>#<Scenario: heading>` annotations in
  existing scanned test sources only, beside deterministic assertions:
  - `recorder/telemetry-capture` (47) in `tests/recorder/recorder_test.cpp`
    (existing recorder test suite; keep wave-5 `recorder/raw-storage`
    annotations intact);
  - `logging/logging-settings` (47) in `tests/logging/settings_test.cpp`
    (and existing logging test support/related suites where appropriate);
  - `canopen/core` (47) in `tests/canopen/canopen_core_test.cpp` (and
    existing canopen test support where appropriate);
  - `hw/can/canopen-viewer` (44) in the existing tool-local canview suite
    `tools/nexigen-canview/tests/` (`canopen_test.cpp`,
    `canopen_presentation_test.cpp`, and related existing tests as needed).
  Add focused deterministic assertions in the same existing suites when a
  scenario has no verifier; preserve existing test names/order/assertions;
  test CCN ≤12 target (≤15 hard); no fixed sleeps, retries, quarantine,
  timeout inflation, production hooks or production/header/src/tool
  implementation edits. Bind metascenarios only beside real deterministic
  checks, never as comment-only annotations.
- **Raise the global and four existing module ratchet rows** in
  `quality/ratchet.tsv` (67 gates unchanged; ADR 0085):
  global `-` 29.26 → **33.49**, `recorder` 29.67 → **55.49**, `logging`
  30.22 → **42.06**, `canopen` 8.10 → **50.45**, `hw` 33.24 → **45.13**;
  keep all other rows byte-identical. Regenerate `quality/scenario-map.tsv`
  to **1 465 data rows / 1 465 unique annotations**, global **33.49 %**,
  residual **2 909**.
- **ADR 0085 and documentation sync.** Add
  `docs/adr/0085-scenario-traceability-wave6.md` (Accepted, 2026-12-22) with
  baseline, capability table, truthful annotation-to-test mapping/evidence,
  updated floors, residual 2 909, deferred next-wave candidates
  (`quality/definition-of-done` 55, `logview/presentation` 50,
  `recorder/export` 47 + scanner root note, `canopen/observability` 43,
  `hw/can/viewer-session` 41, `core/thread-management` 39, etc.), rejected
  alternatives and verification. Update `docs/agents/quality-gates.md`
  scenario-binding section (1 465 / 4 374 = 33.49 %, floors, 67 gates,
  residual 2 909), `docs/architecture.md` traceability row,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` via `scripts/regenerate-rus-docs.py`),
  `quality/traceability.tsv` notes if needed, `docs/adr/README.md` index row
  and `CHANGELOG.md`. No spec delta; `.openspec.yaml` keeps
  `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. The change adds truthful test annotations and raises scenario-ratchet
floors under the existing `quality/definition-of-done` requirement; no
OpenSpec requirement or scenario text changes (`skip_specs: true`).

## Impact

- **Tests only in product tree:** existing `tests/recorder/`,
  `tests/logging/`, `tests/canopen/` and `tools/nexigen-canview/tests/`
  suites (annotations and focused gap assertions only; no new compiled
  targets/CMake changes).
- **Tooling/records:** `quality/scenario-map.tsv` (1 465 rows),
  `quality/ratchet.tsv` (only `traceability.scenario` rows; 67 gates
  unchanged), `quality/traceability.tsv` notes.
- **Docs/records:** `docs/adr/0085-scenario-traceability-wave6.md` +
  `docs/adr/README.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ paired
  `.doc`), `CHANGELOG.md`, generated facts regions after archive.
- **No production/API/behavior changes:** no `include/`, `src/`, `tools/`
  production implementation, CMake targets, coverage exclusions,
  compile/test-cycle budgets or analyzer pins.
- **Gates:** `openspec validate scenario-traceability-wave6 --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 465 bindings, 33.49 %, 0 duplicate headings, 67 ratchet gates);
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected suites in COM and COM-free builds
  plus `nexigen_canview_tests` in a canview/viewers build; canonical coverage
  tiers sequentially with `-j 64`; full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; archive-fact check/amendments for all
  affected predecessor archives.
- **Expected facts after archive:** modules 19, headers 608 (555 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 532, scenarios 4 374 unchanged; ADRs **83 → 84**, archived changes
  **367 → 368**.
