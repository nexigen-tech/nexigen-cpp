# Design

## Context

This change is prepared as the third queued change while
`public-installable-closeout` is being applied and
`scenario-traceability-wave5` artifacts are ready. Apply it only after both
predecessors archive, because its `before` facts and ADR number assume their
results (81 → 82 ADRs, 365 → 366 archived changes, 555 public / 53 detail
headers, scenario map 1 280 / 4 374 = 29.26 %, 67 ratchet gates). The
committed `expected-facts.tsv` records current-tree `before` 81 / 364; task
0.1 rebases `before` to 82 / 366 after both predecessors archive (`after`
stays 83 / 367).

The Specifications and requirements axis is already structurally sound:
`openspec validate --specs --strict` is 198/0, 1 532 requirements and 4 374
scenarios have unique headings, no placeholder Purpose or overlong body, and
the docs/ADR axis is 10/10. What remains is **truth drift between specs and
their authorities**:

- `quality/definition-of-done` says ten named gates / 9.5 quality bar, while
  `cmake/release_bar.py::gates()` returns 12 gates: `coverage`,
  `measurement`, `flake`, `static-depth`, `fuzzing`, `mutation`, `latency`,
  `traceability`, `safety`, `maintainability`, `header-cost`,
  `supply-chain` (docs already say 12).
- `quality/definition-of-done` says the header-to-`.cpp` ratio is at or
  below `1.4` and fails above `1.4`, while `quality/header-cost` defines it
  as a reference metric with a shrink-only ceiling and no dated target, and
  `quality/build-budget.tsv` records the ceiling 1.391 after
  `public-installable-closeout`.
- `app/compile-surface` says public header count `556`, `25-header` facade
  closure, closure budgets `55/180/110`, and `json_direct_carriers ≤16` /
  `header_closure_over_50 ≤6`, while the recorded authorities are 555,
  ≤50 (measured 38), 53/99/76, and 8/2 respectively.

## Goals / Non-Goals

**Goals:**

- Make the above spec statements match their authorities without changing
  any requirement/scenario count or behavior.
- Add a compiler-free spec consistency test so these authorities cannot drift
  again silently.
- Record the decision in ADR 0084 and sync ADR index/docs/traceability/facts.

**Non-Goals:**

- No production code/header/CMake/target changes; no new requirement or
  scenario; no scenario annotation or scenario-map change.
- No threshold, ratchet, coverage, compile-budget or test-cycle-budget
  change; no rewriting of historical ADRs or archived changes.
- No attempt to change the release bar itself or the header-ratio policy;
  only the specs are corrected to match them.

## Decisions

### D1. `quality/definition-of-done` truth fixes

- Rename the requirement heading
  `The release bar is ten named gates` → `The release bar is twelve named
  gates` via `## RENAMED Requirements`, and provide the MODIFIED block with
  all existing scenario headings (`All gates green`, `One gate red`).
- Update the requirement body to:
  "A release SHALL claim the quality bar only when all twelve gates are green
  on `HEAD`: coverage, measurement, flake, static-depth, fuzzing, mutation,
  latency, traceability, safety, maintainability, header-cost, and
  supply-chain. The gates SHALL be runnable as one command and each SHALL
  name its owner."
  Update `All gates green` THEN to "the release may claim the bar and the
  gate report lists twelve green gates". Keep `One gate red` unchanged.
- Update the main spec `## Purpose` directly from "ten named gates" to
  "twelve named gates" because OpenSpec 1.14.3 ignores a delta Purpose for an
  existing capability; do not add a Purpose section to the delta.
- Modify `Maintainability and vocabulary budgets are enforced`:
  body replaces the fixed `1.4` with "the header-to-`.cpp` ratio SHALL stay
  within the recorded shrink-only ceiling in `quality/build-budget.tsv` with
  no dated target"; `Header-ratio ceiling` scenario WHEN/THEN use the recorded
  `header_ratio` ceiling and report both counts and the ceiling. Keep
  `Fan-in ceiling`, `Foundational set is capped` and `Overloaded term without
  a glossary entry` unchanged.
- Apply identical changes to the main spec and delta (early-sync) so
  `openspec validate --specs --strict`, `check_architecture_docs.py` and the
  new consistency test stay green before archive; OpenSpec accepts identical
  MODIFIED/RENAMED early-sync blocks on archive.

### D2. `app/compile-surface` truth fixes

Apply these MODIFIED blocks (main spec + delta identical), preserving every
scenario heading:

- `Policy headers are declaration surfaces with definitions support`:
  requirement body unchanged; `Policy headers stay lightweight` THEN becomes
  "each is within its recorded 30-header budget, `json_direct_carriers` is
  at most 8 and `header_closure_over_50` is at most 2 (the recorded
  `quality/build-budget.tsv` ceilings)".
- `The application runtime body separates supervision from lifecycle`:
  requirement body changes "25-header closure and ≤ 50 budget" to "recorded
  closure budget (≤ 50 headers; measured 38)"; scenarios unchanged.
- `The application runtime body separates declaration and optional
  definitions`: requirement body uses the recorded closure budgets (53, 99,
  76) and recorded facade budget (≤ 50; measured 38), remaining ≤500
  characters; `The runtime declaration surface stays lightweight` THEN uses
  the recorded budgets (53, 99 and 76); `Built-in policies and library units
  stay linked` THEN uses "the recorded shrink-only ceiling (555)" instead of
  `556`; other scenarios unchanged.

### D3. Compiler-free spec consistency test

Add `tests/quality/spec_consistency_test.py` (stdlib only) and register CTest
`nexigen_spec_consistency_test` in `tests/CMakeLists.txt` inside
`if(NEXIGEN_COMPLEXITY_PYTHON)` with the Python-absent exit-77 `Skipped`
fallback. The test reads repository authorities and asserts:

- `openspec/specs/quality/definition-of-done/spec.md`:
  - Purpose contains `twelve named gates`;
  - requirement heading is `### Requirement: The release bar is twelve named
    gates`;
  - requirement body contains every gate name from
    `cmake/release_bar.py::gates()` in order and the count is twelve;
  - `All gates green` THEN contains `twelve green gates`;
  - no stale `ten named gates`, `all ten gates`, `lists ten green gates` or
    `9.5 quality bar` wording remains.
- `openspec/specs/app/compile-surface/spec.md`:
  - reads `cmake/header-closure-budget.tsv`; asserts the three app/detail
    budgets (53, 99, 76) appear in the declaration/optional-definitions
    requirement and scenario;
  - reads `quality/build-budget.tsv`; asserts `public_headers` (555) appears
    in `Built-in policies and library units stay linked`, and
    `json_direct_carriers` (8) / `header_closure_over_50` (2) appear in
    `Policy headers stay lightweight`;
  - asserts no `25-header`, `lowered to 556`, `at most 16` or `at most 6`
    stale claims remain.
- `openspec/specs/quality/public-surface/spec.md`:
  - reads `public_headers` from `quality/build-budget.tsv`; asserts the
    `The reviewed ratio target is met` scenario says `at most <ceiling>` and
    contains no `1.4 target` / `2027-03-31` dated target (this guards the fix
    from `public-installable-closeout`).
- Add `nexigen_spec_consistency_test` to `quality/traceability.tsv` rows
  `quality/definition-of-done` and `quality/public-surface`; verify
  `check_traceability.py` reports 198 capabilities bound.

No scenario annotations are added; `quality/scenario-map.tsv` and
`quality/ratchet.tsv` stay unchanged (1 280 / 4 374 = 29.26 %, 67 gates
after wave 5).

### D4. ADR 0084, docs and closeout

- Add `docs/adr/0084-specifications-and-requirements-closeout.md` (Accepted,
  2026-12-22, Change `specs-and-requirements-closeout`) recording D1–D3, the
  authority-bound spec corrections, rejected alternatives (leaving specs
  stale, hardcoding gate count in prose without a test, changing the release
  bar/ratio policy instead of correcting specs, adding a new requirement for
  editorial truth) and verification gates. Add its row to
  `docs/adr/README.md` (area map and ADR index).
- Update `docs/agents/quality-gates.md` to mention the spec consistency test
  and the twelve-gate release bar if not already covered;
  `docs/agents/architecture-rules.md` Refinement log append-only entry;
  `CHANGELOG.md`; refresh generated facts regions after archive
  (`check_architecture_docs.py --root . --write` twice) and regenerate
  `docs/project-overview-rus.doc` if the Russian overview facts region
  changes. No active-doc number changes besides facts/ADR index.
- Closeout ordering: add ADR 0084 and its README/docs links in the archive
  closeout after pre-archive static gates. After both predecessors archive the
  wave baseline is `before` 82 ADRs / 366 archived changes; if ADR 0084 is
  added earlier, update `expected-facts.tsv` `before` `adrs` from 82 to 83
  (after stays 83) and rerun the active check. Keep `after` ADRs 83 /
  archived 367.

## Risks / Trade-offs

- **Predecessor ordering**: this change assumes `public-installable-closeout`
  and `scenario-traceability-wave5` archive first. Do not apply it while they
  are active; task 0.1 rebases `before` facts and ADR number if order differs.
- **Early-sync specs**: applying the same RENAMED/MODIFIED edits to main specs
  keeps strict validation and the new test green before archive; verify
  `openspec validate specs-and-requirements-closeout --strict` and
  `openspec validate --specs --strict` both pass and archive merges without
  duplicate/missing scenarios.
- **Authority coupling in test**: the test reads `cmake/release_bar.py`,
  `cmake/header-closure-budget.tsv` and `quality/build-budget.tsv`; it must
  remain compiler-free and deterministic, fail with clear diagnostics naming
  the spec and authority mismatch, and not require a build tree. When a
  future change legitimately changes a ceiling/budget/gate list, it updates
  the spec in the same change and the test stays green.
- **ADR timing**: adding ADR 0084 changes computed `adrs` immediately; use
  closeout ordering or rebase `expected-facts.tsv` `before` as noted.
- **No scenario-map impact**: requirement rename/body edits do not change
  scenario headings; do not regenerate scenario map or ratchet rows in this
  change.

## No production concurrency/atomic component

No production C++, runtime behavior, concurrency, atomic layout, telemetry or
OBS change. Only specs, a compiler-free spec consistency test, ADR and docs.
