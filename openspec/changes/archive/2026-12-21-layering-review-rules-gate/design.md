# Design

## Context

Baseline after `shrink-module-namespace-exceptions` archives (its expected
after facts are 74 ADRs / 358 archived changes): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 526 requirements, 4 356 scenarios; `check_module_namespace` reports 11
exception rows, `check_layering`/`check_link_graph`/`check_detail_privacy`
have zero baseline rows; 64 ratchet gates; scenario map 1 042 / 4 356 =
23.92 %.

`docs/agents/architecture-rules.md` has these `[review]` rules that are
objectively checkable with zero violations on the current tree:

- **2.5:** daemon logic lives in `tools/<daemon>/`, tools main files stay thin.
  The library-entry-point subset is mechanical: no `int main` and no
  `main.cpp` under `include/` or `src/` (current scan: zero).
- **2.8:** a module must not know that a specific sibling daemon exists.
  Current library code has 12 string uses of its own wrapping daemon
  (`nexigen-exec` in `exec`, `nexigen-hub` in `hub`, `nexigen-recd` in
  `recorder`) and no foreign daemon name with comments masked; a comment
  mentioning `nexigen-chronod` in `exec` is ignored by comment masking.
- **3.4:** shared utilities use named namespaces, never a second bare
  `detail::`. Current `include/` and `src/` use `namespace detail` only nested
  inside `namespace nexigen::<module>` (or `nexigen::<module>::detail`); no
  top-level bare `detail` exists (current scan: zero violations in 875 files).

Other `[review]` rules are partly or fully covered by existing gates:

- **5.3:** rank direction for logging/metrics is enforced by the rank rule in
  `cmake/check_layering.py`; taking a sink or meter by reference at
  construction stays review.
- **7.4:** `check_build_budget.py` enforces the 567 `public_headers` ceiling
  with ADR-backed relaxation governance (ADR 0049); proposal Impact
  justification stays review.
- **2.12:** rank-1 include closure is enforced by `check_layering.py` (wire
  rank 1 can include only `core` rank 0 and itself); header classification
  stays review.
- **5.2:** the rank gate keeps telemetry modules (rank 3) out of lower ranks,
  but which modules own hot paths and the runtime/service telemetry boundary
  stay review.

The remaining rules (2.1, 2.2, 2.3, 2.4, 2.10, 2.11, 3.3, 4.1, 5.1, 5.2, 6.1,
6.2, 6.3, 8.3, 8.4, 8.5, plus the partial review parts of 2.5, 2.12, 5.3,
7.4, 7.5) require placement/design judgment and stay `[review]`.

## Goals / Non-Goals

**Goals:**

- Mechanize rules 2.5 (library entry point), 2.8 (sibling daemon knowledge)
  and 3.4 (bare top-level `detail`) in one new fail-closed gate with
  self-test and scenario tests, wired into the shared runner, hooks,
  `scripts/validate.sh`, CI and CTest.
- Update `architecture-rules.md` statuses accurately for newly mechanized
  rules and for parts already covered by rank/budget gates; record remaining
  `[review]` rules explicitly in ADR 0076.
- Add a spec delta for `quality/module-layering` with one requirement and four
  scenarios; keep all existing requirements/scenarios unchanged and bind the
  four scenarios truthfully so the scenario-binding floor does not regress.

**Non-Goals:**

- No attempt to mechanize 2.4 one-type-per-header now: a brace-aware rough
  scan of the 567 public headers finds 70 headers with two or more primary
  top-level class/struct/union/enum definitions (ignoring explicit
  specializations, forward declarations and nested types); mechanizing it
  would require a large cleanup or a baseline, neither belongs in this gate.
- No heuristic for "daemon main is thin" beyond the library-entry-point rule;
  no hard line-count threshold on tool mains (current mains range 23–1 087
  lines; a threshold would be arbitrary).
- No new baseline/exception file; no production/header/`src/`/`tools`/library
  target changes; no changes to `cmake/layering.tsv`, `module-namespace-
  exceptions.tsv`, closure budgets, ratchet, coverage exclusions or test-cycle
  budgets.

## Decisions

### D1. `cmake/check_layering_review_rules.py`

A standalone standard-library Python checker with `--root`, `--layering`
(default `cmake/layering.tsv`), `--self-test`; exit 0 clean, 1 violation, 2
input error.

- **Comment/string masking:** implement deterministic maskers preserving line
  numbers (strip `//` and `/* */`; handle raw strings and digit separators as
  in `check_module_namespace.py`). For rule 2.5 and 3.4 also mask string/char
  literals so a literal `"int main("` or `"namespace detail"` is not a false
  positive; for rule 2.8 keep string literals so library strings naming a
  sibling daemon are caught.
- **Rule 2.5:** scan `include/nexigen/**/*.{hpp,h}` and
  `src/**/*.{cpp,hpp,h,cc}`; fail `\bint\s+main\s*\(` in masked code or any
  `main.cpp`/`main.cc` file under `include/` or `src/`; message
  `<path>:<line>: rule 2.5: library code defines an entry point` (line 1 for
  a `main.cpp` file without a detected main line).
- **Rule 2.8:** define a complete reviewed `DAEMON_MODULES` table for all 20
  `tools/nexigen-*` directories: `hw` owns `nexigen-canmon`, `nexigen-canrx`,
  `nexigen-canrx-hw`, `nexigen-cantx`, `nexigen-cantx-hw`, `nexigen-canvbus`,
  `nexigen-canview`; `chrono` owns `nexigen-chronod`; `exec` owns
  `nexigen-em`, `nexigen-exec`; `hub` owns `nexigen-hub`; `logging` owns
  `nexigen-logd`, `nexigen-logview`; `metrics` owns `nexigen-metricsd`; `phm`
  owns `nexigen-phmd`; `recorder` owns `nexigen-recd`, `nexigen-export`,
  `nexigen-videoview`; `sm` owns `nexigen-sm`; `tracing` owns
  `nexigen-traced`. Import `TOOL_MODULES` from `cmake/check_layering.py` only
  to cross-check the 11 shared entries (detail-include permission remains
  owned by that table and is not widened). Fail closed on a `tools/nexigen-*`
  directory absent from the table or a stale table entry. For each module
  path under `include/nexigen/<module>/` and `src/<module>/`, scan
  comment-masked text for daemon tokens at identifier boundaries; allow names
  whose mapped module equals the current module, fail foreign names:
  `<path>:<line>: rule 2.8: module <module> names sibling daemon <daemon>`.
- **Rule 3.4:** parse namespace blocks with a brace-aware scanner (same style
  as `check_module_namespace.py`, ignoring comments/literals, aliases and
  forward declarations); fail any `namespace detail` block whose enclosing
  namespace chain is not `nexigen::<module>` or deeper, where `<module>` is a
  row in `cmake/layering.tsv`. Nested `nexigen::<module>::detail` (and
  `namespace nexigen::<module> { namespace detail {`) are allowed; global
  `namespace detail`, `nexigen::detail` and other foreign top-level `detail`
  blocks fail with `<path>:<line>: rule 3.4: bare top-level namespace detail`.
- **Summary:** `layering-review-rules: ok (<n> file(s), 3 rule(s) checked)` on
  success; violations printed one per line and `layering-review-rules: <n>
  violation(s)` on failure. No baseline file; current tree must be clean.

### D2. Tests and entrypoints

- `cmake/check_layering_review_rules.py --self-test` creates a temporary tree
  with synthetic module/daemon/header fixtures (including all 20
  `tools/nexigen-*` directories required by the complete map) and asserts: clean tree passes;
  `int main` in include and src fails; `main.cpp` in src fails; foreign
  daemon name in a header/source fails; own daemon name passes; comment
  mention allowed and `"int main("` literal allowed; top-level
  `namespace detail` and `nexigen::detail` fail while module-nested
  `namespace detail` passes; unknown/stale daemon map entries fail closed;
  missing layering file exits 2.
- `tests/quality/layering_review_rules_gate_test.py` runs the script via
  import or subprocess on synthetic trees with the same scenarios plus a
  clean fixture with all three rules passing, asserting exact diagnostics and
  exit codes. The four new scenarios are bound with truthful annotations
  beside the real assertions:
  `# @scenario quality/module-layering#Library entry point fails`,
  `# @scenario quality/module-layering#Sibling daemon name fails`,
  `# @scenario quality/module-layering#Bare top-level detail namespace fails`,
  `# @scenario quality/module-layering#Clean tree passes the reviewed-rules gate`.
  Because `gen_scenario_map.py` resolves scenario headings from
  `openspec/specs/**` only, the annotations become valid when the archive
  merges the spec delta; the scenario-map gate and `quality/scenario-map.tsv`
  (1 042 → 1 046 rows, 1 046 / 4 360 = 23.99 %, floor 23.92 unchanged,
  residual 3 314) are regenerated after archive.
- `scripts/run-quality-gates.sh`: add `check_layering_review_rules` to the
  gate loop after `check_layering`, and update the header comment.
- `scripts/validate.sh`: add a `timed layering_review_rules` static-gate step
  (not `gate_filtered`, because this gate has no baseline and must fail
  closed), and add `check_layering_review_rules.py` to the fixture gate list
  in `tests/quality/validate_script_test.py`.
- `.github/workflows/ci.yml`: add a `Check layering review rules` step after
  `Check module layering` running
  `python3 cmake/check_layering_review_rules.py --root .`.
- `tests/CMakeLists.txt`: inside `if(NEXIGEN_COMPLEXITY_PYTHON)` add
  `nexigen_layering_review_rules_gate` (runs
  `cmake/check_layering_review_rules.py --root ${PROJECT_SOURCE_DIR}`) and
  `nexigen_layering_review_rules_gate_selftest` (runs the script `--self-test`
  and `tests/quality/layering_review_rules_gate_test.py` via `bash -c`, like
  `nexigen_lint_guard_selftest`); in the `else()` Python-absent branch add
  matching exit-77 `Skipped` entries for both. No new compiled targets.
- `quality/traceability.tsv`: add both new CTest names to the
  `quality/module-layering` and `quality/definition-of-done` rows; update
  their notes and the scenario-binding numbers to 1 046 / 4 360 = 23.99 %
  (floor 23.92, residual 3 314).

### D3. Spec delta, ADR and docs

Add `openspec/changes/layering-review-rules-gate/specs/quality/module-layering/spec.md`
with `## ADDED Requirements`:

- `Requirement: Reviewed layering rules have mechanical gates` (text ≤ 500
  chars) and four scenarios:
  1. `Library entry point fails`
  2. `Sibling daemon name fails`
  3. `Bare top-level detail namespace fails`
  4. `Clean tree passes the reviewed-rules gate`
Existing requirements/scenarios are untouched; after archive requirements
1 526 → 1 527 and scenarios 4 356 → 4 360.

Add `docs/adr/0076-layering-review-rules-gate.md` (Accepted, 2026-12-21)
recording the three mechanized rules, complete daemon ownership table,
masking choices, own-daemon allowance, no-baseline decision, rules promoted
or annotated to `[now]` via existing gates (5.3 direction, 7.4 global ceiling,
2.12 rank closure), 5.2 staying `[review]`, remaining `[review]` rules and why
(including 2.4's 70 multi-type public headers and 2.5's arbitrary thinness
threshold), rejected alternatives (new baseline, line-count threshold on tool
mains, mechanizing one-type-per-header now, widening `TOOL_MODULES` detail
permission), consequences and verification.

Update `docs/agents/architecture-rules.md`:
- 2.5 status: `[now] for library entry points
  (cmake/check_layering_review_rules.py); [review] for daemon main thinness`;
- 2.8 `[now]` with `cmake/check_layering_review_rules.py` and ADR 0076;
- 3.4 `[now]` with `cmake/check_layering_review_rules.py` and ADR 0076;
- 5.2 keep `[review]` with the note that the rank gate isolates telemetry
  modules (rank 3) from lower ranks;
- 5.3 `[now] for dependency direction (cmake/check_layering.py); [review] for
  taking a sink or meter by reference at construction`;
- 7.4 `[now] for the 567-header ceiling (cmake/check_build_budget.py, ADR
  0049); [review] for per-change justification in the proposal's Impact
  section`;
- 2.12 `[now] for rank-1 include closure (cmake/check_layering.py); [review]
  for membership classification`;
- add Refinement log entry.

Update `docs/agents/quality-gates.md`: gate-table row
`Layering review rules | cmake/check_layering_review_rules.py | include/nexigen/, src/, tools/nexigen-*`,
a `Layering review rules` section with commands, rule summaries, masking,
daemon map, CTest names, CI/validate wiring and ADR 0076; update the scenario
binding section to current 1 046 / 4 360 = 23.99 % (wave 4 history retained;
floor 23.92 unchanged; residual 3 314). Add an Unreleased
`layering-review-rules-gate` section to `CHANGELOG.md`. No other active docs
needed.

### D4. Verification and archive

- Before archive: `openspec validate layering-review-rules-gate --strict`;
  `python3 cmake/check_layering_review_rules.py --self-test` and
  `--root .`; `python3 tests/quality/layering_review_rules_gate_test.py`;
  `python3 tests/quality/validate_script_test.py`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` (and
  `--check-change-facts` on all archives with `expected-facts.tsv`);
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/report_test_cycle.py --self-test`; and the non-scenario-map
  static steps. The scenario-map step and full `scripts/run-quality-gates.sh`
  are verified after archive merges the new spec headings (before archive the
  new `@scenario` annotations are not yet known to `gen_scenario_map.py`).
- Build/test verification: affected quality CTests, `scripts/validate.sh
  --tier ci --j 64` (or canonical tiers), canonical coverage tiers, and the
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all pass,
  existing named skips only; no budget/exclusion/ratchet changes.
- Archive: `graphify update .`, archive the change, run
  `python3 cmake/gen_scenario_map.py --check` to regenerate
  `quality/scenario-map.tsv` (1 042 → 1 046 rows, 23.99 % ≥ 23.92 floor,
  residual 3 314), run `python3 cmake/check_architecture_docs.py --root .
  --write` twice (second clean), verify facts: modules 19, headers 620
  (567+53), `source_cpp` 249, CLI tools 20, capabilities 198; requirements
  1 526 → 1 527, scenarios 4 356 → 4 360, ADRs 74 → 75, archived changes
  358 → 359. Run `--check-change-facts` on the new archive and all
  predecessor archives with `expected-facts.tsv`; append `requirements: 1527`,
  `scenarios: 4360`, `adrs: 75`, `archived_changes: 359` corrections to their
  `amendment.md` files (exact references where missing) in the same commit;
  verify `scripts/run-quality-gates.sh` green, `openspec list` empty and
  `git status` clean after commit.
