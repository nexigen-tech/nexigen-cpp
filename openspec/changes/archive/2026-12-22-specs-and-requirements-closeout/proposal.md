# Proposal

## Why

After `docs-truth-and-adr-index`, strict OpenSpec validation is green
(198 capabilities, 1 532 requirements, 4 374 scenarios, 0 warnings), all
scenario headings are unique, and the documentation/ADR axis is 10/10. The
remaining gap on the **Specifications and requirements** axis is a small set
of authoritative spec statements that drifted from the implementation:

- `quality/definition-of-done` still claims **ten named gates** and a
  `9.5` quality bar in its Purpose, requirement title, requirement body and
  `All gates green` scenario. `cmake/release_bar.py::gates()` actually runs
  **twelve** gates: coverage, measurement, flake, static-depth, fuzzing,
  mutation, latency, traceability, safety, maintainability, header-cost and
  supply-chain. `docs/architecture.md` and `docs/project-overview-rus.md`
  already state twelve; the spec was missed by the docs sync.
- The same spec states a fixed `header-to-.cpp ratio at or below 1.4` and a
  scenario that fails above `1.4`, contradicting `quality/header-cost` (the
  ratio is a reference metric with a shrink-only ceiling and no dated target)
  and `quality/build-budget.tsv` (current ceiling 1.391 after
  `public-installable-closeout`).
- `app/compile-surface` still carries stale numbers:
  - public header count `556` in `Built-in policies and library units stay
    linked` (after `public-installable-closeout` the recorded ceiling is
    **555**);
  - `25-header` facade closure in two requirements (the recorded budget is
    **≤ 50**, measured 38);
  - `application_impl_state`/`application_impl_definitions`/
    `application_instruments_definitions` limits `55/180/110` in the
    requirement body (recorded budgets are **53/99/76**);
  - `json_direct_carriers at most 16` and `header_closure_over_50 at most 6`
    in `Policy headers stay lightweight` (recorded ceilings are **8** and
    **2**).
- There is no compiler-free check tying these spec statements to their
  authorities (`cmake/release_bar.py::gates()`,
  `cmake/header-closure-budget.tsv`, `quality/build-budget.tsv`), so the drift
  was invisible to strict validation.

Baseline assumes the two preceding changes archive first:
`public-installable-closeout` (headers 555 public + 53 detail, 81 ADRs,
365 archived changes, scenario map 1 070 / 24.46 %) and
`scenario-traceability-wave5` (82 ADRs, 366 archived changes, scenario map
1 280 / 4 374 = 29.26 %, 67 ratchet gates). Current facts: 19 modules, 608
headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 81 ADRs, 364 archived
changes. The committed `expected-facts.tsv` records `before` 81 / 364;
task 0.1 rebases `before` to 82 / 366 after the two predecessors archive
(`after` stays 83 / 367).

## What Changes

- **Fix `quality/definition-of-done`:**
  - Rename `The release bar is ten named gates` to
    `The release bar is twelve named gates`; update Purpose directly in the
    main spec (delta Purpose is ignored for existing capabilities) and update
    the requirement body to name all twelve gates from
    `cmake/release_bar.py::gates()` in order, removing the stale `9.5 quality
    bar` wording; update `All gates green` to expect twelve green gates.
    Scenario headings/counts stay unchanged.
  - Update `Maintainability and vocabulary budgets are enforced` so the
    header-to-`.cpp` ratio is bounded by the recorded shrink-only ceiling in
    `quality/build-budget.tsv` with no dated target; update `Header-ratio
    ceiling` scenario to fail when the recorded ceiling is exceeded. Keep all
    other requirements/scenarios unchanged.
- **Fix `app/compile-surface`:** update the three MODIFIED requirements /
  scenarios listed above to reference the recorded authorities and current
  values (facade budget ≤50 measured 38; closure budgets 53/99/76; public
  header ceiling 555; `json_direct_carriers` 8; `header_closure_over_50` 2),
  preserving requirement/scenario headings and counts.
- **Add a compiler-free spec consistency test**
  `tests/quality/spec_consistency_test.py` (CTest
  `nexigen_spec_consistency_test`, Python-absent skip fallback) that reads
  the authorities and asserts:
  - `quality/definition-of-done` Purpose/title/body/scenario match the gate
    names/count from `cmake/release_bar.py::gates()` and contain no stale
    ten-gate/`9.5` wording;
  - `app/compile-surface` requirement/scenario values match
    `cmake/header-closure-budget.tsv` and `quality/build-budget.tsv` and
    contain no `25-header`/stale `556`/`16`/`6`/`55/180/110` claims;
  - `quality/public-surface` scenario matches the recorded `public_headers`
    ceiling (555) and has no dated `1.4` target (guards the fix from
    `public-installable-closeout`).
  Update `quality/traceability.tsv` rows (`quality/definition-of-done` and
  `quality/public-surface`) with the new test name.
- **Spec deltas:** one RENAMED requirement + two MODIFIED requirements in
  `quality/definition-of-done`; three MODIFIED requirements in
  `app/compile-surface`. No new requirements/scenarios; counts stay
  1 532 requirements / 4 374 scenarios. `.openspec.yaml` is spec-driven
  (no `skip_specs`).
- **Records/docs:** add `docs/adr/0084-specifications-and-requirements-closeout.md`
  and its `docs/adr/README.md` row; update
  `docs/agents/quality-gates.md` (spec consistency test mention, release bar
  twelve gates if referenced), `docs/agents/architecture-rules.md` Refinement
  log, `quality/traceability.tsv`, `CHANGELOG.md`, generated facts regions
  after archive and `docs/project-overview-rus.doc` if the Russian overview
  changes. No production `include/`/`src/`/`tools/`/CMake target, threshold,
  ratchet, coverage or budget change; no scenario-map change.

## Capabilities

### Modified Capabilities

- **`quality/definition-of-done`** — RENAMED release-bar requirement
  (ten → twelve gates) and MODIFIED release-bar + maintainability
  requirements; Purpose direct edit. Scenario headings/counts unchanged.
- **`app/compile-surface`** — MODIFIED policy/declaration/supervision
  requirements and scenarios to match recorded closure/build-budget
  authorities; headings/counts unchanged.

## Impact

- **Specs:** `openspec/specs/quality/definition-of-done/spec.md` (Purpose
  direct edit + delta), `openspec/specs/app/compile-surface/spec.md` (delta);
  new change delta files under `openspec/changes/specs-and-requirements-closeout/specs/`.
- **Tests/tooling:** new `tests/quality/spec_consistency_test.py`, CTest
  `nexigen_spec_consistency_test` in `tests/CMakeLists.txt`,
  `quality/traceability.tsv` test rows. No compiled target, no production
  source/header, no scenario annotation/map change.
- **Docs/records:** ADR 0084 + ADR index, `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md` refinement log, `CHANGELOG.md`,
  generated facts regions and paired `.doc` after archive.
- **Gates:** `openspec validate specs-and-requirements-closeout --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 tests/quality/spec_consistency_test.py`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` (unchanged map);
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `scripts/run-quality-gates.sh`; affected quality CTest entry.
- **Expected facts after archive (post-active + wave-5 baseline):** modules
  19; headers 608 (555 public + 53 detail); `source_cpp` 249; CLI tools 20;
  capabilities 198; requirements 1 532 unchanged; scenarios 4 374 unchanged;
  ADRs **82 → 83**; archived changes **366 → 367**.
