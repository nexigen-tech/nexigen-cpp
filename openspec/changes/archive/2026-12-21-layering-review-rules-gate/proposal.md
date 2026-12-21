# Proposal

## Why

`docs/agents/architecture-rules.md` marks several module-boundary rules as
`[review]`: they hold by convention and code review, with no mechanical check.
After `shrink-module-namespace-exceptions` the mechanical layering gates are
stronger (zero baseline rows in `check_layering`/`check_link_graph`/
`check_detail_privacy`, 11 shrink-only module-namespace exception rows), but
the remaining review-only rules still let a future change introduce a library
entry point, name a sibling daemon from a library module, or open a bare
top-level `detail` namespace without any gate failing.

Some reviewed rules are already partly or fully covered by existing gates and
should state that honestly in their status cell:

- **5.3:** the dependency-direction part ("no dependency from a lower module to
  a higher one for logging or metrics") is enforced by the rank gate
  `cmake/check_layering.py`; taking a sink or meter by reference at
  construction stays `[review]`.
- **7.4:** the global `public_headers` ceiling (567) is enforced by
  `cmake/check_build_budget.py` with ADR-backed relaxation governance (ADR
  0049); per-change justification in the proposal's Impact section stays
  `[review]`.
- **2.12:** the rank-1 include closure is enforced by `cmake/check_layering.py`
  (rank 1 can include only `core` rank 0 and itself); membership/classification
  of a header as `wire` stays `[review]`.
- **5.2** stays `[review]`: the rank gate isolates telemetry modules (rank 3)
  from lower ranks, but which modules own hot paths and the runtime telemetry
  boundary remain review judgments.

Three objective subsets have zero false positives on the current tree and
become a new static gate:

- **2.5 (library entry-point subset):** no `int main` entry point and no
  `main.cpp` under library `include/`/`src/`; daemon entry points live under
  `tools/nexigen-*/`;
- **2.8:** library code does not name a sibling daemon (`tools/nexigen-*`
  mapped to another module); a module may name only its own wrapping daemon
  (current tree has 12 such own-daemon string uses in `exec`, `hub` and
  `recorder`, and zero foreign names);
- **3.4:** no top-level bare `namespace detail` outside `nexigen::<module>` in
  `include/`/`src/` (shared utilities use named namespaces; nested
  `nexigen::<module>::detail` remains allowed).

Baseline on the tree after `shrink-module-namespace-exceptions` (facts after
its archive: 74 ADRs / 358 archived changes): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 526 requirements, 4 356 scenarios; `check_module_namespace` reports 11
exception rows, `check_layering`/`check_link_graph`/`check_detail_privacy`
have zero baseline rows, 64 ratchet gates, scenario map 1 042 / 4 356 =
23.92 %.

## What Changes

- **Add `cmake/check_layering_review_rules.py`** with `--root`, `--layering`
  and `--self-test`, fail-closed diagnostics and no exception baseline:
  - rule **2.5** — scan `include/nexigen/**/*.{hpp,h}` and
    `src/**/*.{cpp,hpp,h,cc}` (comments and string/char literals masked) for
    `int main(` and for any `main.cpp`/`main.cc` entry file under `include/` or
    `src/`; report `file:line: rule 2.5: library code defines an entry point`;
  - rule **2.8** — use a complete reviewed daemon→module table covering all
    20 `tools/nexigen-*` tools (extending the 11 entries of
    `check_layering.TOOL_MODULES`; shared entries must match, and an unmapped
    or stale tool directory fails closed); scan module files under
    `include/nexigen/<module>/` and `src/<module>/` with comments masked and
    string literals kept; own wrapping daemon names pass, foreign sibling
    daemon names fail naming file, line, module and daemon;
  - rule **3.4** — parse namespace nesting in `include/nexigen/**` and `src/**`
    headers/sources; fail a top-level `namespace detail` whose enclosing
    namespace chain is not `nexigen::<module>` (module name from
    `cmake/layering.tsv`); nested `nexigen::<module>::detail` remains allowed.
  Exit 0 clean, 1 on violations, 2 on missing/invalid inputs; deterministic
  summary `layering-review-rules: ok (<n> file(s), 3 rule(s) checked)` when
  clean; no baseline/exception file is created.
- **Add self-test and scenario tests:** `check_layering_review_rules.py
  --self-test` covers clean fixtures and each violation; new
  `tests/quality/layering_review_rules_gate_test.py` exercises the same cases
  on synthetic trees (entry point in include/src, `main.cpp`, foreign daemon
  name, own daemon allowed, comment/string masking, bare top-level detail vs
  module-nested detail, unknown/stale daemon map entries, missing layering file
  exit 2) with the four new scenarios bound by truthful
  `# @scenario quality/module-layering#...` annotations beside the real
  assertions. After the spec delta is merged on archive, `quality/scenario-map.tsv`
  grows 1 042 → 1 046 rows and the global share 23.92 % → 23.99 %
  (1 046 / 4 360; floor 23.92 unchanged, residual 3 314).
- **Wire the gate into all static entrypoints:** add
  `check_layering_review_rules` to `scripts/run-quality-gates.sh` (so hooks
  and the shared runner inherit it), add it to `scripts/validate.sh` (both
  tiers) and update `tests/quality/validate_script_test.py`'s `GATE_SCRIPTS`
  fixture, add a CI static-check step in `.github/workflows/ci.yml` next to
  `check_layering.py`, and register CTest entries
  `nexigen_layering_review_rules_gate` (whole-tree run) and
  `nexigen_layering_review_rules_gate_selftest` (script `--self-test` plus
  `tests/quality/layering_review_rules_gate_test.py`) in
  `tests/CMakeLists.txt`, with the Python-absent `Skipped` (exit 77) fallback
  pair matching the other quality gates. Update `quality/traceability.tsv`
  (`quality/module-layering` and `quality/definition-of-done` rows).
- **Update architecture rules and docs:** mark rules 2.8 and 3.4 `[now]` with
  the new gate; mark 2.5 `[now]` for library entry points and `[review]` for
  daemon-main thinness; mark 5.3 `[now]` for dependency direction and
  `[review]` for sink/meter construction; mark 7.4 `[now]` for the 567-header
  ceiling and `[review]` for proposal justification; mark 2.12 `[now]` for
  rank-1 closure and `[review]` for membership; leave 5.2 `[review]` with the
  rank-gate note; list remaining `[review]` rules (2.1, 2.2, 2.3, 2.4, 2.10,
  2.11, 3.3, 4.1, 5.1, 5.2, 6.x, 8.3–8.5, plus the partial review parts) in
  ADR 0076. Add `docs/adr/0076-layering-review-rules-gate.md` and update
  `docs/agents/quality-gates.md` (gate table, `Layering review rules` section,
  scenario-binding numbers), `docs/agents/architecture-rules.md` Refinement log
  and `CHANGELOG.md`.
- **Spec delta for `quality/module-layering`:** add requirement
  `Reviewed layering rules have mechanical gates` with four scenarios
  (library entry point fails, sibling daemon name fails, bare top-level detail
  fails, clean tree passes) — requirements 1 526 → 1 527, scenarios 4 356 →
  4 360 on archive. No existing requirement/scenario changes and no ratchet
  threshold change.

## Capabilities

### Modified Capabilities

- **`quality/module-layering`** — adds one requirement and four scenarios for
  the reviewed-rules gate; existing requirements/scenarios stay unchanged.

## Impact

- **Tooling:** new `cmake/check_layering_review_rules.py`, new
  `tests/quality/layering_review_rules_gate_test.py`,
  `tests/quality/validate_script_test.py` (fixture gate list),
  `scripts/run-quality-gates.sh` (one gate loop entry and header comment),
  `scripts/validate.sh` (one static-gate step), `.github/workflows/ci.yml`
  (one static-check step), `tests/CMakeLists.txt` (two CTest entries plus
  Python-absent fallback).
- **Specs/quality records:** `openspec/specs/quality/module-layering/spec.md`
  via the change delta (+1 requirement, +4 scenarios), `quality/scenario-map.tsv`
  (+4 truthful bindings after archive), `quality/traceability.tsv` (new test
  names and scenario counts), `docs/adr/0076-layering-review-rules-gate.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `CHANGELOG.md`, generated facts regions after archive.
- **No production/header/src/tools/CMake-target changes:** no `include/`,
  `src/`, `tools/`, library target, coverage exclusion, compile budget or
  ratchet threshold change; no new baseline/exception file.
- **Gates:** `openspec validate layering-review-rules-gate --strict`;
  `python3 cmake/check_layering_review_rules.py --root .` and `--self-test`;
  `python3 tests/quality/layering_review_rules_gate_test.py`;
  `python3 tests/quality/validate_script_test.py`;
  `scripts/run-quality-gates.sh`; `scripts/validate.sh --tier ci --j 64`;
  `check_layering`, `check_link_graph`, `check_architecture_docs`,
  `check_docs_links`, `check_vocabulary`, `check_complexity`, `check_ratchet`,
  `gen_scenario_map.py --check`; canonical coverage tiers sequentially with
  `-j 64`; full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline after shrink archive: 74 ADRs /
  358 archived changes):** modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198; requirements **1 526 →
  1 527**, scenarios **4 356 → 4 360**, ADRs **74 → 75**, archived changes
  **358 → 359**.
