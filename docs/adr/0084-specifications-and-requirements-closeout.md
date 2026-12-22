# ADR 0084: Specifications and requirements closeout — authority-bound spec truth and compiler-free consistency test

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `specs-and-requirements-closeout`
- **Decision:** Correct the drifted `quality/definition-of-done` and
  `app/compile-surface` authoritative spec statements to match their recorded
  authorities (`cmake/release_bar.py::gates()`,
  `cmake/header-closure-budget.tsv`, `quality/build-budget.tsv`), and add a
  compiler-free `tests/quality/spec_consistency_test.py` gate
  (`nexigen_spec_consistency_test`) that fails with spec-path and authority
  diagnostics when those statements drift again. No requirement/scenario
  count, production code, header, CMake target, threshold, ratchet, coverage or
  scenario-map change.
- **Gates:** `openspec validate specs-and-requirements-closeout --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 tests/quality/spec_consistency_test.py` (and `--self-test`),
  CTest `nexigen_spec_consistency_test`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (unchanged 1 280 / 4 374 = 29.26 %, 67 gates),
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, and `--check-change-facts` over the new
  archive and every predecessor archive carrying `expected-facts.tsv`.

## Context

After `docs-truth-and-adr-index`, strict OpenSpec validation was green
(198 capabilities, 1 532 requirements, 4 374 scenarios, 0 warnings) and the
documentation/ADR axis was clean, but several authoritative spec statements
had drifted from the implemented authorities and no compiler-free check tied
the prose to them:

- `quality/definition-of-done` claimed ten named gates and a `9.5` quality
  bar in its Purpose, requirement title, requirement body and `All gates
  green` scenario, while `cmake/release_bar.py::gates()` runs twelve gates:
  `coverage`, `measurement`, `flake`, `static-depth`, `fuzzing`, `mutation`,
  `latency`, `traceability`, `safety`, `maintainability`, `header-cost` and
  `supply-chain`.
- The same spec stated a fixed header-to-`.cpp` ratio at or below `1.4` and a
  scenario failing above `1.4`, contradicting `quality/header-cost` (a
  reference metric with a shrink-only ceiling and no dated target) and
  `quality/build-budget.tsv` (ceiling 1.391 after
  `public-installable-closeout`).
- `app/compile-surface` carried a stale public header count `556`, a
  `25-header` facade closure in two requirements, closure limits
  `55/180/110`, and `json_direct_carriers` at most `16` /
  `header_closure_over_50` at most `6`; the recorded authorities are 555,
  ≤ 50 (measured 38), 53/99/76, 8 and 2.

Baseline assumes `public-installable-closeout` (ADR 0082) and
`scenario-traceability-wave5` (ADR 0083) archived first: 19 modules, 608
headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 82 ADRs, 366 archived
changes; scenario map 1 280 / 4 374 = 29.26 % (floor 29.26, residual 3 094);
ratchet 67 gates.

## Decision

### D1. `quality/definition-of-done` truth fixes

- Renamed `The release bar is ten named gates` to `The release bar is twelve
  named gates` in the main spec and via the change delta's
  `## RENAMED Requirements`, and replaced the requirement body with the
  twelve gate names in `cmake/release_bar.py::gates()` order, removing the
  stale `9.5 quality bar` wording. `All gates green` now expects twelve green
  gates; `One gate red` is unchanged.
- Updated the main spec `## Purpose` directly from ten to twelve named gates
  (OpenSpec ignores a delta Purpose for an existing capability), without
  adding a Purpose section to the delta.
- Updated `Maintainability and vocabulary budgets are enforced` so the
  header-to-`.cpp` ratio is bounded by the recorded shrink-only ceiling in
  `quality/build-budget.tsv` with no dated target, and updated the
  `Header-ratio ceiling` scenario to fail when the recorded `header_ratio`
  ceiling is exceeded and report both counts and the ceiling. The other three
  scenarios are unchanged.

### D2. `app/compile-surface` truth fixes

Applied identical MODIFIED blocks to the main spec and delta while preserving
every requirement and scenario heading:

- `Policy headers are declaration surfaces with definitions support`:
  `Policy headers stay lightweight` now uses the recorded
  `quality/build-budget.tsv` ceilings `json_direct_carriers` 8 and
  `header_closure_over_50` 2.
- `The application runtime body separates supervision from lifecycle`: the
  requirement body replaces the stale `25-header closure and ≤ 50 budget`
  with the recorded closure budget (≤ 50 headers; measured 38).
- `The application runtime body separates declaration and optional
  definitions`: the requirement body uses the recorded closure budgets
  53/99/76 and recorded facade budget ≤ 50; `The runtime declaration surface
  stays lightweight` uses 53, 99 and 76; `Built-in policies and library units
  stay linked` uses the recorded shrink-only public-header ceiling 555
  instead of 556.

### D3. Compiler-free spec consistency test

Added `tests/quality/spec_consistency_test.py` (stdlib only, no build tree,
`--root` optional default repository root, `--self-test` synthetic fixture
covering failure diagnostics) and registered CTest
`nexigen_spec_consistency_test` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` with
the Python-absent exit-77 `Skipped` fallback. It loads
`cmake/release_bar.py::gates()` via importlib and asserts:

- `quality/definition-of-done` Purpose says `twelve named gates`, the
  requirement heading is `The release bar is twelve named gates`, the body
  names all twelve gates in `gates()` order, `All gates green` says twelve
  green gates, and no stale `ten named gates`, `all ten gates`,
  `lists ten green gates` or `9.5 quality bar` remains.
- `app/compile-surface` states the recorded closure budgets 53/99/76 from
  `cmake/header-closure-budget.tsv` in the declaration/optional-definitions
  requirement and scenario, states `public_headers` (555) in `Built-in
  policies and library units stay linked`, states `json_direct_carriers` (8)
  and `header_closure_over_50` (2) in `Policy headers stay lightweight`, and
  contains no stale `25-header`, `lowered to 556`, `at most 16` or
  `at most 6` claims.
- `quality/public-surface` `The reviewed ratio target is met` says
  `at most 555` per `public_headers` and contains no `1.4 target` or
  `2027-03-31` dated target.

`nexigen_spec_consistency_test` was added to `quality/traceability.tsv` rows
`quality/definition-of-done` and `quality/public-surface`; no scenario
annotations, `quality/scenario-map.tsv` or `quality/ratchet.tsv` rows
changed.

### D4. ADR, docs and closeout

Added this ADR and its `docs/adr/README.md` area/index rows; updated
`docs/agents/quality-gates.md` (spec consistency test and twelve-gate release
bar), `docs/agents/architecture-rules.md` refinement log, `quality/traceability.tsv`
notes and `CHANGELOG.md`. Generated facts regions and the paired
`docs/project-overview-rus.doc` were refreshed after archive; no production
C++/header/CMake target and no Doxygen/Mermaid change.

Rejected alternatives:

- **Leaving specs stale** — rejected; strict validation cannot see semantic
  drift from the release bar, closure registry or build budget, and the
  specifications are authoritative.
- **Hardcoding gate count/ceilings in prose without a test** — rejected; the
  previous drift was invisible precisely because nothing compared the spec
  to its authorities.
- **Changing the release bar or header-ratio policy instead of correcting
  the specs** — rejected; the authorities are intentional decisions (ADR
  0030, ADR 0049) and the specs were the stale side.
- **Adding a new requirement for editorial truth** — rejected; the fix
  corrects existing requirements without changing requirement/scenario counts
  (1 532 / 4 374) and avoids a new capability/requirement for wording.

## Verification

- Strict spec validation: change valid, `openspec validate --specs --strict`
  198 passed / 0 failed, `openspec validate --archived --strict` passed,
  requirement/scenario counts unchanged at 1 532 / 4 374, and
  `quality/public-surface` confirmed at `at most 555` with no dated target.
- New test: `python3 tests/quality/spec_consistency_test.py` passed,
  `--self-test` passed, and CTest `nexigen_spec_consistency_test` passed in a
  configured tree.
- Static gates: architecture docs, scenario map check (unchanged 1 280 /
  4 374 = 29.26 %, 67 gates), traceability (198 capabilities bound), ratchet
  (67 gates), docs links, vocabulary, complexity and
  `scripts/run-quality-gates.sh` passed; no production C++ changes so no
  full test matrix/coverage rerun was required.
- Facts after archive: 19 modules, 608 headers (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 83, archived changes 367; predecessor archives
  carried amendment entries for the changed facts and `--check-change-facts`
  passed over the new and predecessor archives.
