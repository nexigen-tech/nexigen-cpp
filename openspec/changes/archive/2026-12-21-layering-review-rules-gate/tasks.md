# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tooling, spec, tests, ADR and docs only:
no production/header/`src/`/`tools`/library target changes, no new baseline or
exception file, no closure-budget/ratchet/coverage-exclusion/test-cycle-budget
changes. Baseline assumes `shrink-module-namespace-exceptions` is closed out
and archived first (facts: 74 ADRs / 358 archived changes).

## 0. Baseline

- [x] 0.1 Confirm `shrink-module-namespace-exceptions` is archived and the
  tree facts are: 19 modules, 620 headers (567 public + 53 detail), 249
  `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526 requirements, 4 356
  scenarios, 74 ADRs, 358 archived changes; no other active changes.
  `cmake/module-namespace-exceptions.tsv` has 11 rows; `check_layering`,
  `check_link_graph`, `check_detail_privacy` baseline rows are 0;
  `check_module_namespace` reports 11 exceptions; 64 ratchet gates;
  scenario map 1 042 / 4 356 = 23.92 %.
- [x] 0.2 Record current tree facts relevant to the new rules: no `int main`
  or `main.cpp`/`main.cc` under `include/`/`src/`; no foreign sibling-daemon
  names in library code with comments masked (12 own-daemon string uses in
  `exec`, `hub`, `recorder`); no top-level bare `namespace detail` outside
  module namespaces in `include/`/`src/` (0 violations); rough scan finds 70
  public headers with ≥2 primary top-level type definitions (2.4 non-goal).
  Confirm the existing gate list in `scripts/run-quality-gates.sh`,
  `scripts/validate.sh`, `tests/quality/validate_script_test.py`'s
  `GATE_SCRIPTS`, `.github/workflows/ci.yml` and the CTest registration
  pattern for Python gates with `Skipped` (exit 77) fallback.

## 1. Implement the reviewed-rules gate

- [x] 1.1 Add `cmake/check_layering_review_rules.py` per design D1:
  standard-library Python, `--root`, `--layering`, `--self-test`;
  comment/literal maskers preserving line numbers (raw strings and digit
  separators handled); rule 2.5 (`int main(` / `main.cpp`/`main.cc` under
  `include/`/`src/`), rule 2.8 (complete 20-entry `DAEMON_MODULES` map,
  cross-checked against `check_layering.TOOL_MODULES` for the 11 shared
  entries; unknown/stale tool dirs fail closed; own daemon allowed, foreign
  sibling daemon fails), rule 3.4 (bare top-level `namespace detail` outside
  `nexigen::<module>` with module rows from `cmake/layering.tsv` fails);
  deterministic diagnostics, exit 0 clean / 1 violation / 2 input error; no
  baseline/exception file.
- [x] 1.2 Add `--self-test` fixtures in the script covering clean tree, each
  violation, own-daemon allowed, comment/string masking, nested module
  `namespace detail` allowed, top-level bare `detail` and `nexigen::detail`
  rejected, unknown/stale daemon map entries fail closed, missing layering
  file exit 2 (fixtures create all 20 `tools/nexigen-*` directories required
  by the complete map). Add `tests/quality/layering_review_rules_gate_test.py` with
  the same scenario coverage on synthetic trees and exact diagnostics; bind
  the four new scenarios with `# @scenario quality/module-layering#...`
  annotations beside the real assertions (`Library entry point fails`,
  `Sibling daemon name fails`, `Bare top-level detail namespace fails`,
  `Clean tree passes the reviewed-rules gate`). Run `python3
  cmake/check_layering_review_rules.py --self-test`, `--root .`, and the new
  test file.
- [x] 1.3 Wire the gate into all static entrypoints:
  `scripts/run-quality-gates.sh` (add `check_layering_review_rules` to the
  gate loop after `check_layering`; update the header comment);
  `scripts/validate.sh` (add `timed layering_review_rules` static-gate step);
  `tests/quality/validate_script_test.py` (add
  `check_layering_review_rules.py` to `GATE_SCRIPTS`);
  `.github/workflows/ci.yml` (add `Check layering review rules` step after
  `Check module layering`); `tests/CMakeLists.txt` (inside
  `if(NEXIGEN_COMPLEXITY_PYTHON)` register
  `nexigen_layering_review_rules_gate` for `--root` and
  `nexigen_layering_review_rules_gate_selftest` for script `--self-test`
  plus `tests/quality/layering_review_rules_gate_test.py`; add matching
  exit-77 `Skipped` entries in the `else()` branch). Run `python3
  tests/quality/validate_script_test.py`.

## 2. Spec delta, ADR and docs

- [x] 2.1 Add `openspec/changes/layering-review-rules-gate/specs/quality/module-layering/spec.md`
  with `# Spec Delta`, `## ADDED Requirements`, requirement
  `Reviewed layering rules have mechanical gates` and four scenarios
  (library entry point, sibling daemon name, bare top-level detail, clean tree
  passes); keep text ≤500 chars and existing requirements/scenarios untouched;
  verify `openspec validate layering-review-rules-gate --strict`.
- [x] 2.2 Add `docs/adr/0076-layering-review-rules-gate.md` (Accepted,
  2026-12-21) recording the three mechanized rules, complete daemon
  ownership table, masking choices, own-daemon allowance, no-baseline
  decision, rules promoted/annotated to `[now]` via existing gates (5.3
  direction, 7.4 global 567-header ceiling, 2.12 rank-1 closure), 5.2 staying
  `[review]`, remaining `[review]` rules and why (2.4's 70 multi-type public
  headers, 2.5 thin-main heuristic, placement judgments), rejected
  alternatives (new baseline, line-count threshold on tool mains, mechanizing
  one-type-per-header now, widening `TOOL_MODULES` detail permission),
  consequences and verification.
- [x] 2.3 Update `docs/agents/architecture-rules.md` statuses/refinement log
  (2.5 partial `[now]` for library entry points / `[review]` for thin mains;
  2.8 and 3.4 `[now]` via new gate; 5.2 stays `[review]` with rank-gate note;
  5.3 `[now]` for dependency direction / `[review]` for sink/meter
  construction; 7.4 `[now]` for 567-header ceiling / `[review]` for proposal
  justification; 2.12 `[now]` for rank-1 closure / `[review]` for
  membership). Update `docs/agents/quality-gates.md`: gate-table row,
  `Layering review rules` section (commands, rules, masking, daemon map,
  CTest names, CI/validate wiring, ADR 0076), scenario-binding numbers
  1 046 / 4 360 = 23.99 % (floor 23.92 unchanged, residual 3 314; wave 4
  history retained). Update `quality/traceability.tsv`
  (`quality/module-layering` and `quality/definition-of-done` rows: new test
  names, notes, scenario counts). Add an Unreleased
  `layering-review-rules-gate` section to `CHANGELOG.md`.

## 3. Verification and archive

- [x] 3.1 Run pre-archive static gates sequentially: `openspec validate
  layering-review-rules-gate --strict`; `python3
  cmake/check_layering_review_rules.py --self-test`; `python3
  cmake/check_layering_review_rules.py --root .`; `python3
  tests/quality/layering_review_rules_gate_test.py`; `python3
  tests/quality/validate_script_test.py`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and
  `--check-change-facts` on every archive carrying `expected-facts.tsv`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/report_test_cycle.py --self-test`; `openspec validate
  --archived --strict` (358 passed / 0 failed after shrink closeout). Do not
  run `scripts/run-quality-gates.sh` or `gen_scenario_map.py --check` as a
  pre-archive pass criterion: the new `@scenario` annotations reference
  headings that enter `openspec/specs/**` only on archive (task 3.3).
- [x] 3.2 Run `scripts/validate.sh --tier ci --j 64` (or canonical tiers) to
  confirm the new static gate runs in the full local validation path; run
  affected quality CTests (`nexigen_layering_review_rules_gate`,
  `nexigen_layering_review_rules_gate_selftest`) and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures,
  existing named skips only; no floors/exclusions/budgets changed. Do not
  commit generated logs.
- [x] 3.3 Inspect `git diff --name-status` for planned files only (new
  `cmake/check_layering_review_rules.py`, new quality test,
  `tests/quality/validate_script_test.py`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh`, `.github/workflows/ci.yml`, `tests/CMakeLists.txt`,
  spec delta/archived change, ADR 0076, `architecture-rules.md`,
  `quality-gates.md`, `quality/traceability.tsv`, `quality/scenario-map.tsv`,
  `CHANGELOG.md`, generated facts regions; no production/header/src/tools/
  library target/ratchet/budget edits). Run `graphify update .`, archive the
  change (merging the spec delta into
  `openspec/specs/quality/module-layering/spec.md`), run `python3
  cmake/gen_scenario_map.py --check` to regenerate
  `quality/scenario-map.tsv` (1 042 → 1 046 rows; 1 046 / 4 360 = 23.99 % ≥
  23.92 floor; residual 3 314; no threshold change), run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean),
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198; requirements 1 526 → 1 527, scenarios 4 356 → 4 360,
  ADRs 74 → 75, archived changes 358 → 359. Run `--check-change-facts` on the
  new archive and all predecessor archives with `expected-facts.tsv`; append
  `requirements: 1527`, `scenarios: 4360`, `adrs: 75`, `archived_changes: 359`
  corrections to their `amendment.md` files (exact references where missing)
  in the same commit.
- [x] 3.4 Run `scripts/run-quality-gates.sh` (now including scenario_map and
  the new gate) and `openspec validate --archived --strict`; verify green with
  1 046 / 4 360 = 23.99 % scenario share, `openspec list` empty and
  `git status` clean after commit.
