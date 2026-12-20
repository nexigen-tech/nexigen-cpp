# Proposal

## Why

`scenario-traceability-wave2` and its follow-up `disambiguate-scenario-headings`
(ADR 0067) fixed the two duplicate `Scenario:` headings that blocked wave-2
bindings, but a repository-wide scan still finds **12 duplicate scenario
headings across 7 capabilities**:

| Capability | Requirement (second occurrence) | Duplicate heading | Occurrences |
|---|---|---|---:|
| `sm/manifest` | `LSM manifest validation` | `Existing manifest remains valid` | 2 |
| `tracing/examples` | `Perfetto Chrome trace example` | `The example is self-contained` | 2 |
| `app/compile-surface` | `The TelemetryCore header is a budgeted declaration surface` | `The header carries no runtime body` | 2 |
| `app/compile-surface` | `Built-in TelemetryCore policies are instantiated by the library` | `Built-in policies link without consumer instantiation` | 2 |
| `app/compile-surface` | `Built-in TelemetryCore policies are instantiated by the library` | `All four built-in policies are covered` | 2 |
| `logging/config-json` | `Log daemon configuration JSON is strict` | `Malformed scalar rejects the document` | 2 |
| `hw/can/viewer-session` | `Export is asynchronous and atomic` | `Cancel` | 2 |
| `hw/can/viewer-session` | `Session vocabulary is diagnosable and serializable` | `Frame record` | 2 |
| `hw/can/viewer-session` | `Session vocabulary is diagnosable and serializable` | `Gap record` | 2 |
| `canopen/core` | `A passive monitor advances protocol state in frame order` | `Interleaved nodes` | 2 |
| `diagnostics/examples` | `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test` | `Example runs to exit zero` | 2 |
| `diagnostics/examples` | `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test` | `Example seeds its own data and needs no harness` | 2 |

The authoritative denominator counts every heading occurrence (4 350), while
`cmake/gen_scenario_map.py` keys bindings by `(capability, scenario)` and the
truthful-binding rule allows one canonical annotation per pair. Duplicate
headings make the two scenarios unaddressable as distinct ids and will block
future waves for those capabilities exactly as they blocked wave 2. The
first occurrence of each pair is retained; the second occurrence is renamed to
a unique, context-specific heading.

Baseline on clean `HEAD be5b3b7` (2026-12-21, after `test-cycle-performance`
landed with ADR 0068): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525 requirements, 4 350
scenarios, 67 ADRs, 347 archived changes; this is the only active change.
`quality/scenario-map.tsv` has **433 data rows / 433 unique annotations**,
global share **9.95 %** (433 / 4 350 = 9.9540 %, floor 9.95), residual
**3 917**; `quality/ratchet.tsv` has 61 accepted gates.

## What Changes

- **Rename one occurrence of each duplicate heading directly in the seven
  capability specs.** Requirement prose, behavior, requirement names, first
  occurrences, all other scenarios and the total heading count (4 350) stay
  unchanged:

| Capability | Old duplicate heading (second occurrence) | New unique heading |
|---|---|---|
| `sm/manifest` | `Existing manifest remains valid` | `Manifest without state machines passes LSM validation` |
| `tracing/examples` | `The example is self-contained` | `Perfetto example is self-contained` |
| `app/compile-surface` | `The header carries no runtime body` | `The TelemetryCore header carries no runtime body` |
| `app/compile-surface` | `Built-in policies link without consumer instantiation` | `Built-in TelemetryCore policies link without consumer instantiation` |
| `app/compile-surface` | `All four built-in policies are covered` | `All four TelemetryCore built-in policies are covered` |
| `logging/config-json` | `Malformed scalar rejects the document` | `Malformed daemon scalar rejects the document` |
| `hw/can/viewer-session` | `Cancel` (export) | `Export cancellation removes the partial file` |
| `hw/can/viewer-session` | `Frame record` (vocabulary) | `Frame record round-trips` |
| `hw/can/viewer-session` | `Gap record` (vocabulary) | `Gap record round-trips` |
| `canopen/core` | `Interleaved nodes` (monitor) | `Monitor advances interleaved nodes independently` |
| `diagnostics/examples` | `Example runs to exit zero` | `Histogram example runs to exit zero` |
| `diagnostics/examples` | `Example seeds its own data and needs no harness` | `Histogram example seeds its own data and needs no harness` |

  `.openspec.yaml` sets `skip_specs: true` because OpenSpec 1.14.3's MODIFIED
  requirement guard treats a renamed scenario heading as a dropped scenario
  (`MODIFIED ... omits scenario(s) the current spec still has`) and offers no
  scenario-level rename delta. The change is a heading-id cleanup only (no
  requirement or behavior delta), so it edits the spec headings directly and
  proves the result with the duplicate-heading scan, the scenario-map check
  and the unchanged counts.
- **No annotation, test or ratchet changes.** The affected capabilities are not
  yet bound in scenario waves, so `quality/scenario-map.tsv` remains **433
  data rows** and **9.95 %**; `quality/ratchet.tsv` rows remain unchanged
  (global 9.95, `app` 40.82, `com` 37.05, `exec` 20.26, `core` 8.63,
  `canopen` 8.10, `hw` 7.29, `synchro` 100.0). After the rename every
  `(capability, scenario)` key is unique and future waves can bind these
  capabilities truthfully without another spec cleanup.
- **Documentation and changelog.** Add a note in
  `docs/agents/quality-gates.md` that all 4 350 scenario headings now have
  unique `(capability, scenario)` keys (map still 433 rows / 9.95 %, residual
  3 917); add a `CHANGELOG.md` entry. No new ADR: no threshold, budget or
  decision-policy change; the change is the direct continuation of the
  duplicate-heading cleanup recorded in ADR 0067.

## Capabilities

### Modified Capabilities

None at the OpenSpec requirement/behavior level. Seven capability spec files
receive scenario-heading-only renames (same requirements, prose, WHEN/THEN
steps and counts) under the existing duplicate-heading policy of ADR 0067;
`.openspec.yaml` sets `skip_specs: true` for the tooling limitation described
above.

## Impact

- **Files:** the seven `openspec/specs/<capability>/spec.md` files
  (`sm/manifest`, `tracing/examples`, `app/compile-surface`,
  `logging/config-json`, `hw/can/viewer-session`, `canopen/core`,
  `diagnostics/examples`), `docs/agents/quality-gates.md`, `CHANGELOG.md`.
- **No production/test/build edits:** no `include/`, `src/`, `tools/`,
  `tests/`, CMake, targets, coverage exclusions, compile budgets, scenario map
  rows or ratchet floors change. No annotation/test behavior changes.
- **Gates:** `openspec validate disambiguate-remaining-scenario-headings
  --strict` (skip_specs); duplicate-heading scan = 0; `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check` (433 bindings,
  9.95 %, all scopes within floors); `python3
  cmake/check_ratchet.py --root .` (61 gates); `python3
  cmake/check_traceability.py --root .` (198 capabilities); `python3
  cmake/check_architecture_docs.py --root .`; `python3
  cmake/check_docs_links.py --root .`; `python3
  cmake/check_vocabulary.py --root .`; `scripts/run-quality-gates.sh`;
  `openspec validate --archived --strict` (347 passed / 0 failed before this
  change is archived).
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 525, scenarios 4 350, ADRs 67 unchanged; archived changes
  347 → 348.

**Post-archive amendment:** later tree totals after `quick-hygiene-closeout-wave2` are `scenarios` 4 351 and `archived_changes` 349; see [amendment.md](amendment.md).
