# Tasks

Tooling, quality tests, spec/docs and records only: no production
`include/`/`src/`/`tools/`/`examples/`/`benchmarks/` edits, no new compiled CMake
target, no test removal/relaxation, no threshold/floor lowering, no coverage
exclusion or timing gate. Heavy builds/tests/coverage/matrix must run
sequentially with `-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 2e8da5e1` (after
  `split-logging-producer-header`, ADR 0088): 19 modules, 603 headers (549
  public + 54 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 533 requirements, 4 381 scenarios, 87 ADRs, 371 archived changes; no other
  active changes; `public_headers` 549, `header_ratio` 1.376, JSON-free 241,
  closure > 50 = 2, closure budget 42 headers; scenario map 1 472 / 4 381 =
  33.60 % and 67 ratchet gates; `scripts/run-quality-gates.sh` green.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/header-size-cost-budget` passes.
  Measure all headers under `include/nexigen/`: exactly two exceed 1 000 lines
  (`tracing/tracer_provider.hpp` 1 157, `metrics/exponential_histogram.hpp`
  1 146), their closures are 34 and 23; record the full line/closure inventory
  for ADR 0089.

## 1. Header-size registry, gate and closure rows

- [x] 1.1 Create `cmake/header-size-budget.tsv` with header/budget/deadline/
  reason columns and `# ceiling 2`, recording the two measured headers with
  their exact line ceilings, `2027-03-31` deadlines and concise reasons per
  design D1. Keep the header relative to `include/nexigen/` and no other rows.
- [x] 1.2 Implement `cmake/check_header_size.py` per design D1: parse the
  registry and `# ceiling`, validate headers/paths/deadlines/duplicates and
  closure-budget membership, scan every `*.hpp` under `include/nexigen/` for
  `> 1 000` lines, enforce missing-row, growth, shrink-below-budget,
  stale-row, expired-row, row-count and closure-row failures with deterministic
  diagnostics; support `--root`, `--budget`/`--closure-budget` and `--report`.
  No compiler, build tree or PyYAML dependency.
- [x] 1.3 Add closure budget rows for `tracing/tracer_provider.hpp` (budget 34)
  and `metrics/exponential_histogram.hpp` (budget 23) to
  `cmake/header-closure-budget.tsv` with notes referencing ADR 0089; verify
  `python3 cmake/check_header_closure.py --root .` reports 44 budgeted headers
  and no violations; keep `header_closure_over_50` at 2.
- [x] 1.4 Add `check_header_size` to the manifest in
  `cmake/quality_gate_runner.py` (near `check_header_closure`) so
  `scripts/run-quality-gates.sh` and hooks run it; keep the release bar's
  twelve gates unchanged. Update the runner script header comment if it lists
  the gates.

## 2. Tests, spec scenarios and wiring

- [x] 2.1 Add `tests/quality/header_size_gate_test.py` (fixture trees only,
  never mutating the repository) with one exact
  `# @scenario quality/header-cost#<heading>` annotation beside each of the 6
  spec scenarios: missing row, growth above budget, shrink-below-budget
  lowering, stale/expired row, row count above ceiling, and missing closure
  budget row. Add positive pass fixtures (header at exactly 1 000 lines,
  listed header within budget, valid closure row, exact ceiling) and keep
  diagnostics assertions deterministic.
- [x] 2.2 Register `nexigen_header_size_gate` (runs
  `cmake/check_header_size.py --root .`) and
  `nexigen_header_size_gate_selftest` (runs
  `tests/quality/header_size_gate_test.py`) in both the Python-present and
  Python-absent branches of `tests/CMakeLists.txt` (absent branch uses the
  existing skip-return-77 pattern); no compiled target. Confirm the new
  annotations remain provisional before archive (map stays 1 472 / 4 381 =
  33.60 %).
- [x] 2.3 Verify the spec delta:
  `openspec validate header-size-cost-budget --strict` (requirement body
  ≤500 characters, 6 scenarios) and `openspec validate --specs --strict`
  (198/0; counts still 1 533 / 4 381 before archive).

## 3. ADR, docs and ratchet

- [x] 3.1 Add `docs/adr/0089-header-size-cost-budget.md` (Accepted,
  2026-12-22) with baseline line/closure measurements, threshold and
  shrink-only semantics, rejected alternatives (review-only rule, splitting
  the two headers in this change, timing gate, raising public-surface/closure
  ceilings), wiring and verification. Add its row to `docs/adr/README.md`
  (area map and ADR index). If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 87 → 88 (after stays 88).
- [x] 3.2 Update `docs/agents/quality-gates.md` (new gate row, header-size
  budget section and current counts: 44 closure budget headers, two size
  budget rows), append a dated refinement-log entry to
  `docs/agents/architecture-rules.md` for rule 7.2 becoming mechanically
  enforced, add an Unreleased `CHANGELOG.md` entry, and update active current
  facts/notes as needed. No production/docs fact change beyond the new
  requirement/scenario counts.
- [x] 3.3 In archive closeout update only the global `traceability.scenario`
  row in `quality/ratchet.tsv` from floor **33.59** to **33.69** with ADR
  reference `0089-header-size-cost-budget.md`; keep the other 66 gate rows and
  all 12 module floors byte-identical.

## 4. Verification, full matrix and archive

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate header-size-cost-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_header_size.py --root . --report` (0 violations, 2
  rows) and `python3 tests/quality/header_size_gate_test.py`;
  `python3 cmake/check_header_closure.py --root .` (44 headers);
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_json_free.py --root .` (241);
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --root . --check` (1 472 / 4 381 = 33.60 %,
  67 gates);
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a >1 000-line
  unlisted header, a growth, a stale row, an expired row and a missing closure
  row each fail with the expected diagnostic; leave the repository clean of
  scratch files.
- [x] 4.2 Because `tests/CMakeLists.txt` adds two Python CTests, run
  `scripts/validate.sh --tier ci --j 64` (or documented canonical tiers with
  `-j 64`), targeted quality CTests including
  `nexigen_header_size_gate`, `nexigen_header_size_gate_selftest`,
  `nexigen_header_closure_gate`, then both coverage tiers with `-j 64` and the
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
- [x] 4.3 Archive closeout: run `graphify update .`; archive the change merging
  the `quality/header-cost` delta; regenerate `quality/scenario-map.tsv` in
  write mode to **1 478 rows / 4 387 scenarios = 33.69 %** (floor 33.69,
  residual 2 909, 67 gates); refresh generated facts regions with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 603 headers (549 public + 54 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 533 →
  1 534, scenarios 4 381 → 4 387, ADRs 87 → 88, archived changes 371 → 372;
  regenerate `docs/project-overview-rus.doc`; verify
  `docs/adr/README.md` lists all 88 ADRs and `openspec list` is empty.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`requirements: 1534`, `scenarios: 4387`,
  `adrs: 88`, `archived_changes: 372`, plus any earlier corrections still
  required) with exact `amendment.md` references where missing; re-verify.
  Run final `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `scripts/run-quality-gates.sh`, and
  confirm clean `git status` after commit (or report uncommitted if no commit
  was requested).
