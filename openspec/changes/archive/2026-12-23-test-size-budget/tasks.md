# Tasks

Tooling, test organization, quality tests, spec/docs and generated artifacts
only: no production `include/`/`src/`/`tools/` (non-test) code, examples or
benchmarks edits, no new compiled CMake target, no test removal/renaming,
assertion weakening, threshold/floor lowering or coverage exclusion. Heavy
builds/tests/coverage/matrix must run sequentially with `-j 64`; never run
heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 6db3cd34` (after
  `ratchet-traceability-floors` + `coverage-debt-wave4`, ADR 0093/0094):
  19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 565 requirements, 4 507 scenarios, 93 ADRs,
  378 archived changes; `quality/scenario-map.tsv` 1 626 / 4 507 = 36.08 %
  (floor 36.07, residual 2 881), 70 ratchet gates + 198 risk floors accepted;
  no other active changes; report dirty files if any and stop if they overlap.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/test-size-budget` passes. Re-measure
  all `.cpp`/`.hpp` under `tests/` and `tools/*/tests/`: exactly 15 files
  over 1 500 lines (40 543 lines combined); record the list for ADR 0095 and
  the initial registry.

## 1. Test-size registry and gate

- [x] 1.1 Create `cmake/test-size-budget.tsv` with header
  `# file<TAB>budget<TAB>deadline<TAB>reason` and the initial 15 rows for the
  measured over-threshold files, ceilings equal to measured line counts,
  deadline `2027-03-31`, concise split reasons; add `# ceiling 15`. Keep no
  rows for files at or below 1 500 lines.
- [x] 1.2 Implement `cmake/check_test_size.py` per design D1: scan `.cpp`/
  `.hpp` under `tests/` and `tools/*/tests/` (relative POSIX paths), parse the
  registry (`# ceiling` row, strict 4 fields, relative path scope, positive
  integer ceiling, ISO deadline, non-empty reason, duplicates), and fail
  closed on missing row > 1 500, growth above ceiling, count below ceiling
  while > 1 500, stale row at/below 1 500, expired deadline, row count above
  `# ceiling`, malformed/out-of-scope rows. Deterministic diagnostics name
  file, measured count and ceiling/deadline. Support `--root`, `--budget`,
  `--report`, `--today YYYY-MM-DD`; exit 0/1/2 semantics like
  `check_header_size.py`. No compiler, build tree or PyYAML.
- [x] 1.3 Add `check_test_size` to `cmake/quality_gate_runner.py` (GATE_NAMES,
  near `check_header_size`) so `scripts/run-quality-gates.sh` runs it; do not
  change the release bar's twelve gates.

## 2. Split the two largest test files

- [x] 2.1 Split `tests/recorder/recorder_test.cpp` (5 195 lines) along its
  suite seams into files under `tests/recorder/`, each <= 1 500 lines (for
  example storage/session, export/video, schema/codec, telemetry/lifecycle);
  keep one `main` and one allocation-trap (`operator new`/`delete`) definition,
  share declarations through a local test header under `tests/recorder/`, and
  update the existing `nexigen_recorder_tests` source list in
  `tests/CMakeLists.txt` (no new CTest name or compiled target). Preserve all
  registered test cases and every `@scenario` annotation.
- [x] 2.2 Split `tests/exec/app_suite_test.cpp` (5 125 lines) along its suite
  seams into files under `tests/exec/`, each <= 1 500 lines (for example
  manifest/policy, launch/artifacts, state-control, supervision/readiness);
  keep one `main`, share declarations locally, and add the new sources to the
  existing `nexigen_app_suite_tests` target in `tests/CMakeLists.txt` (no new
  CTest name/target). Preserve registered test cases and all `@scenario`
  annotations.
- [x] 2.3 Remove the two split files' rows from `cmake/test-size-budget.tsv`
  and lower `# ceiling` from 15 to **13**; verify the 13 remaining rows match
  their measured ceilings exactly and no split file exceeds 1 500 lines.
  Regenerate `quality/scenario-map.tsv` in write mode to update line numbers
  only; verify row and bound counts stay 1 626 / 4 507 = 36.08 % before
  archive. Run targeted `nexigen_recorder_tests` and `nexigen_app_suite_tests`
  in Debug/Release and confirm identical test names/results; run
  `clang-format -i` on changed C++ files.

## 3. Rule, tests and spec delta

- [x] 3.1 Add rule **7.7** to section 7 of
  `docs/agents/architecture-rules.md` per design D3 (`[now]`
  `cmake/check_test_size.py`), add a dated refinement-log entry for
  `test-size-budget` / ADR 0095, and add the pointer bullet under
  `## Architecture` in `AGENTS.md`.
- [x] 3.2 Add `tests/quality/test_size_gate_test.py` (fixture trees only,
  never mutating the repository) with one exact
  `# @scenario quality/code-structure#<heading>` annotation beside each of the
  6 new spec scenarios: test file over threshold needs a budget row, growth
  above budget fails, shrinking below budget lowers the ceiling, stale or
  expired row fails, new row above ceiling fails, split preserves registered
  tests and scenario bindings. Include positive fixtures (1 500-line file,
  valid listed file at ceiling, exact `# ceiling`) and deterministic
  diagnostics assertions; cover `tools/*/tests/` scope and out-of-scope files.
- [x] 3.3 Register `nexigen_test_size_gate` (runs
  `cmake/check_test_size.py --root .`) and
  `nexigen_test_size_gate_selftest` (runs
  `tests/quality/test_size_gate_test.py`) in both Python-present and
  Python-absent branches of `tests/CMakeLists.txt` (absent branch uses the
  existing skip-return-77 pattern); no compiled target. Confirm new
  annotations remain provisional before archive (map stays 1 626 / 4 507 =
  36.08 %).
- [x] 3.4 Verify `openspec validate test-size-budget --strict` (requirement
  body <=500 characters, 6 scenarios) and `openspec validate --specs --strict`
  (198/0; counts still 1 565 / 4 507 before archive).

## 4. ADR, documentation and archive closeout

- [x] 4.1 Add `docs/adr/0095-test-size-budget.md` (Accepted, 2026-12-23,
  after ADR 0094) recording the measured inventory, threshold/ceiling 1 500 /
  15 -> 13 -> 0 target, gate semantics, split plan, rule 7.7, traceability
  floor raises, rejected alternatives (review-only rule, split without gate,
  changing CCN, excluding tool-local tests, lowering an existing floor) and
  verification. Add its row to `docs/adr/README.md`. If added before archive,
  rebase `expected-facts.tsv` `before` `adrs` 93 -> 94 (after stays 94).
- [x] 4.2 Update `docs/agents/quality-gates.md` with the test-size gate row,
  `nexigen_test_size_gate`/`_selftest`, threshold 1 500, initial 15 rows and
  final 13 rows / `# ceiling 13`; update `docs/architecture.md` current-state
  coverage/traceability figures as needed, sync active counts in
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` + regenerate `docs/project-overview-rus.doc`,
  and add an Unreleased `CHANGELOG.md` entry.
- [x] 4.3 Archive closeout: run `graphify update .`; archive the change merging
  the ADDED `quality/code-structure` requirement; regenerate
  `quality/scenario-map.tsv` in write mode to **1 632 rows / 4 513 scenarios =
  36.16 %** (measured 36.1622 %, floor 36.16, residual 2 881); per ADR 0093
  raise `quality/ratchet.tsv` global floor 36.07 -> **36.16** and `tier:low`
  floor 16.74 -> **16.89** (floor-only targets = floors, dates `-`, keep ADR
  refs valid/consistent), and raise `quality/traceability-risk.tsv` floor for
  `quality/code-structure` 0.0 -> **26.08** (6 / 23 scenarios). Keep all other
  floors byte-identical and 70 gates. Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 608 headers (553 public + 55 detail),
  `source_cpp` 253, CLI tools 20, capabilities 198, requirements 1 565 ->
  1 566, scenarios 4 507 -> 4 513, ADRs 93 -> 94, archived changes 378 ->
  379; verify `docs/adr/README.md` lists all 94 ADRs and `openspec list` is
  empty.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`requirements: 1566`, `scenarios: 4513`,
  `adrs: 94`, `archived_changes: 379`, plus any earlier corrections still
  required) with exact `amendment.md` references where missing; re-verify.

## 5. Verification and full matrix

- [x] 5.1 Run pre-archive static checks sequentially:
  `openspec validate test-size-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_test_size.py --root .` and `--report`;
  `python3 tests/quality/test_size_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (1 626 / 4 507 = 36.08 %, 70 gates, read-only);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a missing row,
  growth, stale row, expired row and row above ceiling fail; leave repository
  clean of scratch files.
- [x] 5.2 Because `tests/CMakeLists.txt` adds Python CTests and test sources
  move, run `scripts/validate.sh --tier ci --j 64` (or documented canonical
  tiers with `-j 64`), targeted `nexigen_recorder_tests`,
  `nexigen_app_suite_tests`, `nexigen_test_size_gate`,
  `nexigen_test_size_gate_selftest` and quality tests, both coverage tiers
  with `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.3 After archive closeout re-run
  `python3 cmake/check_ratchet.py --root .` (70 gates and 198 risk floors),
  `python3 cmake/gen_scenario_map.py --root . --check` (1 632 / 4 513 =
  36.16 %, floor 36.16, 70 gates, read-only pass),
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  (198/0) and `openspec validate --archived --strict`; confirm clean
  `git status` after commit (or report uncommitted if no commit was requested).
