# Tasks

Apply this change only after `public-installable-closeout` and
`scenario-traceability-wave5` archive. Specs, one compiler-free Python test,
ADR and docs only: no production `include/`/`src/`/`tools/`/CMake target,
threshold, ratchet, coverage, compile-budget or scenario-map change, no new
requirements/scenarios and no production behavior change.

## 0. Baseline and predecessor rebase

- [x] 0.1 Confirm both predecessors are archived and the clean tree facts are:
  19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 82 ADRs,
  366 archived changes; `quality/scenario-map.tsv` 1 280 / 4 374 = 29.26 %
  (floor 29.26, residual 3 094); `quality/ratchet.tsv` 67 gates;
  `openspec validate --specs --strict` 198/0. Update this change's
  `expected-facts.tsv` `before` `adrs` 81 → **82** and `archived_changes`
  364 → **366** (after stays ADRs 83 / archived 367). Stop if either
  predecessor is still active.
- [x] 0.2 Record the spec drift before editing:
  - `openspec/specs/quality/definition-of-done/spec.md`: Purpose and
    requirement title/body/scenario say ten gates / 9.5 quality bar;
    `cmake/release_bar.py::gates()` has 12 gates (coverage, measurement,
    flake, static-depth, fuzzing, mutation, latency, traceability, safety,
    maintainability, header-cost, supply-chain);
  - same spec says header ratio at/below 1.4 and fails above 1.4;
    `quality/header-cost` requires a reference ceiling with no dated target
    and `quality/build-budget.tsv` records ceiling 1.391;
  - `openspec/specs/app/compile-surface/spec.md`: public header count 556,
    `25-header` facade closure (twice), closure limits 55/180/110,
    `json_direct_carriers` at most 16, `header_closure_over_50` at most 6;
    recorded authorities are 555, ≤50 (measured 38), 53/99/76, 8 and 2.
  - `quality/public-surface` scenario already fixed by
    `public-installable-closeout` (at most 555, no dated target); confirm.

## 1. Spec truth edits (early-sync main specs + delta files)

Apply the same edits to the main specs and to the change delta files so both
`openspec validate --specs --strict` and `check_architecture_docs.py` stay
green before archive; preserve all scenario headings and counts.

- [x] 1.1 In `openspec/specs/quality/definition-of-done/spec.md`:
  - edit `## Purpose` directly: `ten named gates` → `twelve named gates`
    (OpenSpec delta Purpose is ignored for existing capabilities);
  - rename requirement `The release bar is ten named gates` →
    `The release bar is twelve named gates` (delta `## RENAMED Requirements`);
  - replace requirement body with the twelve-gate list matching
    `cmake/release_bar.py::gates()` in order and remove `9.5 quality bar`;
    update `All gates green` THEN to `lists twelve green gates`; keep
    `One gate red` unchanged;
  - update `Maintainability and vocabulary budgets are enforced` body to
    reference the recorded shrink-only `header_ratio` ceiling with no dated
    target; update `Header-ratio ceiling` WHEN/THEN to the recorded ceiling;
    keep the other three scenarios unchanged.
- [x] 1.2 In `openspec/specs/app/compile-surface/spec.md`:
  - `Policy headers are declaration surfaces with definitions support`:
    `Policy headers stay lightweight` THEN uses recorded ceilings
    `json_direct_carriers` 8 and `header_closure_over_50` 2; keep other
    scenarios;
  - `The application runtime body separates supervision from lifecycle`:
    body replaces `25-header closure and ≤ 50 budget` with recorded closure
    budget (≤ 50 headers; measured 38); scenarios unchanged;
  - `The application runtime body separates declaration and optional
    definitions`: body uses recorded closure budgets 53/99/76 and recorded
    facade budget ≤ 50 (measured 38) and stays ≤500 characters;
    `The runtime declaration surface stays lightweight` THEN uses 53, 99, 76;
    `Built-in policies and library units stay linked` THEN uses public header
    ceiling 555 instead of 556; keep other scenarios.
- [x] 1.3 Update the change deltas
  `openspec/changes/specs-and-requirements-closeout/specs/quality/definition-of-done/spec.md`
  (RENAMED + MODIFIED release-bar and maintainability requirements) and
  `.../specs/app/compile-surface/spec.md` (three MODIFIED requirements) to
  match the main-spec text exactly. Verify requirement bodies are ≤500
  characters and every scenario heading is preserved.
- [x] 1.4 Verify `openspec validate specs-and-requirements-closeout --strict`,
  `openspec validate --specs --strict` (198/0), requirement/scenario counts
  unchanged (1 532 / 4 374), and `quality/public-surface` scenario already
  has at most 555 / no dated target.

## 2. Spec consistency test

- [x] 2.1 Add `tests/quality/spec_consistency_test.py` (stdlib only,
  compiler-free, `--root` optional default repository root):
  - load `cmake/release_bar.py::gates()` (via importlib) and assert
    `quality/definition-of-done` Purpose says `twelve named gates`, the
    requirement heading is `The release bar is twelve named gates`, the body
    names all twelve gates in order, `All gates green` says twelve green
    gates, and no stale `ten named gates` / `all ten gates` /
    `lists ten green gates` / `9.5 quality bar` remains;
  - read `cmake/header-closure-budget.tsv` and `quality/build-budget.tsv` and
    assert `app/compile-surface` mentions recorded budgets 53/99/76, public
    header ceiling 555, `json_direct_carriers` 8 and
    `header_closure_over_50` 2, and contains no stale `25-header`,
    `lowered to 556`, `at most 16` or `at most 6` claims;
  - read `quality/build-budget.tsv` and assert `quality/public-surface`
    `The reviewed ratio target is met` scenario says `at most 555` and has no
    `1.4 target` / `2027-03-31` dated target.
  Failures name the spec path and the authority mismatch. Add a synthetic
  fixture self-test (or `--self-test`) if needed for deterministic parsing.
- [x] 2.2 Register CTest `nexigen_spec_consistency_test` in
  `tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` running the
  new script, with the Python-absent exit-77 `Skipped` fallback. Add the test
  to `quality/traceability.tsv` rows `quality/definition-of-done` and
  `quality/public-surface` (keep existing tests); verify
  `check_traceability.py --root .` reports 198 capabilities bound.
- [x] 2.3 Run `python3 tests/quality/spec_consistency_test.py` and
  `ctest --test-dir <configured-build> -R '^nexigen_spec_consistency_test$'`
  (or reconfigure a build tree); verify failure diagnostics are actionable.

## 3. ADR, docs and records

- [x] 3.1 Add `docs/adr/0084-specifications-and-requirements-closeout.md`
  (Accepted, 2026-12-22, Change `specs-and-requirements-closeout`) recording
  D1–D3: twelve-gate release-bar correction, recorded header-ratio ceiling,
  app/compile-surface authority-bound values, the spec consistency test,
  rejected alternatives (leaving specs stale, hardcoding values without a
  test, changing release-bar/ratio policy, adding a new requirement for
  editorial truth) and verification gates. Add its row to
  `docs/adr/README.md` (area map and ADR index). If added before closeout,
  update `expected-facts.tsv` `before` `adrs` 82 → 83 (after stays 83).
- [x] 3.2 Update `docs/agents/quality-gates.md` (spec consistency test mention;
  twelve-gate release bar if referenced), `docs/agents/architecture-rules.md`
  Refinement log (append-only entry), `quality/traceability.tsv` notes and
  `CHANGELOG.md`. No other active-doc number changes are expected; keep
  scenario map/ratchet untouched.
- [x] 3.3 No production C++/header/CMake target changes: confirm no Doxygen or
  Mermaid diagram change is needed. Only generated facts regions and the
  paired `.doc` may change after archive.

## 4. Verification and archive

- [x] 4.1 Run static checks sequentially: `openspec validate
  specs-and-requirements-closeout --strict`; `openspec validate --specs
  --strict` (198/0); `openspec validate --archived --strict`; `python3
  tests/quality/spec_consistency_test.py`; `python3
  cmake/check_architecture_docs.py --root .` and `--self-test`; `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check` (unchanged
  1 280 / 29.26 %, 67 gates); `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`; `python3 cmake/check_docs_links.py
  --root .`; `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`.
- [x] 4.2 No production C++ changes: run the affected quality CTest
  (`nexigen_spec_consistency_test`) and confirm the existing configured tree
  still configures/tests the new CTest; if any production/test C++ or CMake
  target change unexpectedly appears, stop and run the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and coverage tiers with
  `-j 64` (never parallel).
- [x] 4.3 Archive closeout: add ADR 0084 and its README/docs links if not
  already added (after pre-archive gates; otherwise rebase `before` `adrs` to
  83); `graphify update .`; archive the change (merging the RENAMED/MODIFIED
  specs); refresh generated facts regions with `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean);
  verify facts: modules 19, headers 608 (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 83, archived changes 367; scenario map remains
  1 280 / 4 374 = 29.26 %, 67 gates; regenerate
  `docs/project-overview-rus.doc` if the Russian overview facts region
  changed.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`adrs: 83`, `archived_changes: 367`; plus
  ensure `public-installable-closeout` and `scenario-traceability-wave5`
  predecessor corrections `headers_public: 555`, `headers_detail: 53`,
  `adrs: 81/82`, `archived_changes: 365/366` are present) with exact
  `amendment.md` references where missing; re-verify. Confirm
  `docs/adr/README.md` lists all 83 ADRs, run final `openspec validate --specs
  --strict`, `openspec validate --archived --strict`,
  `scripts/run-quality-gates.sh`, and verify `openspec list` empty and
  `git status` clean after commit (or report uncommitted if no commit was
  requested).
