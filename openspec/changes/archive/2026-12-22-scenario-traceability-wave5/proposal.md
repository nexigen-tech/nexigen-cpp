# Proposal

## Why

Scenario traceability after `public-installable-closeout` is expected to be
**1 070 / 4 374 = 24.46 %** (floor 23.92, residual 3 304) with 64 ratchet
gates. The next wave should bind the largest remaining capabilities that have
existing deterministic test suites and clear verifiers, without adding
production code, new compiled targets or CMake changes.

Selected wave-5 capabilities:

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `recorder/raw-storage` | `recorder` | 54 | 0 | 54 | 54 |
| `hub/http-api` | `hub` | 54 | 0 | 54 | 54 |
| `tracing/tracer-provider` | `tracing` | 53 | 0 | 53 | 53 |
| `app/command-line` | `app` | 49 | 0 | 49 | 49 |
| **Total** | | **210** | **0** | **210** | **210** |

`quality/definition-of-done` (55 unbound scenarios) is deliberately deferred
to a dedicated quality-gate wave because its scenarios span many gate
self-tests/CI contracts; this wave keeps the work bounded to existing
module/tool suites and avoids new test targets or CMake edits.

Expected result after this wave: **1 280 / 4 374 = 29.26 %** globally
(1 280/4 374 = 29.2638 %, floor truncated to **29.26**), residual **3 094**
unbound scenarios. New/raised module floors (share truncated to two decimals;
target 100.0 dated 2027-03-31, ADR 0083):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 280 / 4 374 | 29.26 % (29.2638 %) | **29.26** (was 23.92) |
| `app` | 158 / 267 | 59.18 % (59.1760 %) | **59.17** (was 40.82) |
| `recorder` | 54 / 182 | 29.67 % (29.6703 %) | **29.67** (new) |
| `hub` | 54 / 135 | 40.00 % | **40.0** (new) |
| `tracing` | 53 / 271 | 19.55 % (19.5572 %) | **19.55** (new) |

Existing rows stay byte-identical: `com` 68.02, `core` 8.63, `canopen` 8.10,
`exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46, `hw` 33.24,
`synchro` 100.0. The ratchet grows from 64 to **67 gates** (three new module
rows).

Baseline assumes the active `public-installable-closeout` archives first:
19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 81 ADRs,
365 archived changes; scenario map 1 070 / 4 374 = 24.46 % (floor 23.92,
residual 3 304); 64 ratchet gates. The committed `expected-facts.tsv` records
`before` `archived_changes` 364 (the current tree before that archive); when
`public-installable-closeout` archives, task 0.1 updates `before`
`archived_changes` from 364 to **365** (after stays 366).

## What Changes

- **Bind all 210 scenarios of the four wave-5 capabilities** with exact,
  truthful `@scenario <capability>#<Scenario: heading>` annotations in
  existing test sources only, placed beside deterministic assertions that
  verify each heading:
  - `recorder/raw-storage` (54) in `tests/recorder/recorder_test.cpp` (and
    existing recorder test support files where needed);
  - `hub/http-api` (54) in existing `tests/hub/` suites:
    `http_server_test.cpp`, `http_routes_test.cpp`, `http_sse_hub_test.cpp`,
    `web_assets_test.cpp`, `streaming_test.cpp`, `discovery_test.cpp`,
    `model_test.cpp` and `hub_cli_test.sh` as appropriate;
  - `tracing/tracer-provider` (53) in existing `tests/tracing/` suites:
    `tracer_provider_test.cpp`, `provider_counters_test.cpp`,
    `tracer_concept_test.cpp`, `latency_test.cpp` and support headers;
  - `app/command-line` (49) in existing `tests/app/command_line_test.cpp`
    (and `telemetry_core_test.cpp`/support headers where appropriate).
  Add a focused deterministic assertion/test in the same existing suite when
  a scenario has no verifying check; preserve existing test names, order and
  assertions; test CCN ≤12 target (≤15 hard); no fixed sleeps, retries,
  quarantine, timeout inflation, production hooks or production/header/src/
  tool implementation edits. Bind metascenarios such as
  `Post-refactor lizard report` only beside a real deterministic complexity
  check (existing check or focused check in the owning suite), never as a
  comment-only binding.
- **Raise the global and module ratchet rows** in `quality/ratchet.tsv`
  (64 → 67 gates), using the measured truncated floors above and ADR 0083:
  global `-` 23.92 → **29.26**, `app` 40.82 → **59.17**, add `recorder`
  **29.67**, add `hub` **40.0**, add `tracing` **19.55**; keep all other rows
  and existing module rows byte-identical. Regenerate
  `quality/scenario-map.tsv` to **1 280 data rows / 1 280 unique
  annotations**, global **29.26 %**, residual **3 094**.
- **ADR 0083 and documentation sync.** Add
  `docs/adr/0083-scenario-traceability-wave5.md` (Accepted, 2026-12-22) with
  baseline, capability table, truthful annotation-to-test mapping/evidence,
  new floors, residual 3 094, deferred next-wave candidates
  (`quality/definition-of-done` 55, `recorder/telemetry-capture` 47,
  `recorder/export` 47, `logging/logging-settings` 47, `canopen/core` 47,
  `hw/can/canopen-viewer` 44, etc.), rejected alternatives and verification.
  Update `docs/agents/quality-gates.md` scenario-binding section (1 280 /
  4 374 = 29.26 %, floors, 67 gates, residual 3 094), `docs/architecture.md`
  traceability row, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerate `docs/project-overview-rus.doc`
  with `python3 scripts/regenerate-rus-docs.py`), `quality/traceability.tsv`
  `quality/definition-of-done` note if needed, `docs/adr/README.md` index row
  and `CHANGELOG.md`. No spec delta; `.openspec.yaml` keeps `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. The change adds truthful test annotations and raises scenario-ratchet
floors under the existing `quality/definition-of-done` requirement; no
OpenSpec requirement or scenario text changes (`skip_specs: true`).

## Impact

- **Tests only in product tree:** existing `tests/recorder/`, `tests/hub/`,
  `tests/tracing/` and `tests/app/` suites (annotations and focused gap
  assertions only; no new compiled targets/CMake changes).
- **Tooling/records:** `quality/scenario-map.tsv` (1 280 rows),
  `quality/ratchet.tsv` (only `traceability.scenario` rows; 67 gates),
  `quality/traceability.tsv` notes.
- **Docs/records:** `docs/adr/0083-scenario-traceability-wave5.md` +
  `docs/adr/README.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ paired
  `.doc`), `CHANGELOG.md`, generated facts regions after archive.
- **No production/API/behavior changes:** no `include/`, `src/`, `tools/`
  production implementation, CMake targets, coverage exclusions,
  compile/test-cycle budgets or analyzer pins.
- **Gates:** `openspec validate scenario-traceability-wave5 --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 280 bindings, 29.26 %, 0 duplicate headings, 67 ratchet gates);
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected suites in COM and COM-free builds;
  canonical coverage tiers sequentially with `-j 64`; full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; archive-fact check/amendments
  for all affected predecessor archives.
- **Expected facts after archive (post-`public-installable-closeout`
  baseline):** modules 19, headers 608 (555 public + 53 detail), `source_cpp`
  249, CLI tools 20, capabilities 198, requirements 1 532, scenarios 4 374
  unchanged; ADRs **81 → 82**, archived changes **365 → 366** (rebase `before`
  if sibling archive order differs).
