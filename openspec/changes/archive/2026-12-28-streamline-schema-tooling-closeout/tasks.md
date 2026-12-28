# Tasks

Trim JSON-schema tooling and closeout churn without changing production
outputs/behavior: split the generator into bounded private modules, split the
compiled-data scenario tests, add an append-only archive-fact corrections
ledger plus deterministic closeout helper, preserve all existing amendment/
archive verification and update tests/docs/facts. Python-only static tooling;
no C++/schema/contract/public-surface change. Heavy builds/tests sequential
`-j 64`; only final wave runs full eight-cell matrix.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 8debd2d9`: 19 modules, 553 headers
  (500 public + 53 detail), 283 `source_cpp`, 23 CLI, 244 capabilities,
  1 911 requirements, 5 836 scenarios, 125 ADRs, 417 archived changes; 70
  ratchet rows / 244 risk floors; scenario map 3 016 / 5 836 = 51.68 %
  (critical 65.14, standard 52.18, low 18.43); 14 contracts; 28 schemas
  (24 config), 62/114, migration 0; 24/26/1/9 validators/profiles/normalizers/
  owners; generated headers 390 / units 5 426 / total 5 816, manifest v3;
  matrix 182/332 tests all 8 PASS, wall sum 1 335 s; confirm
  `expected-facts.tsv` `before` matches via
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/streamline-schema-tooling-closeout`.
- [x] 0.2 Record inventory: `generate_json_schema_contracts.py` 1 576 lines and
  its function/constant ranges; `json_schema_compiled_data_test.py` 789 lines
  (196 helper + 593 tests; 20 @scenario methods 12 surface/8 ownership);
  `openspec/changes/archive` 417 dirs / 86 expected-facts / 86 amendment.md
  (85 older amended last closeout); `check_architecture_docs.py` amendment
  validation sites/tests and `--check-change-facts` outputs; baseline
  `check_json_contract_generated --report`, enforcement/compatibility/field
  coverage, configured gate outputs, docs links/facts and git status clean;
  confirm no unrelated dirty files.

## 1. Split JSON contract generator into bounded modules

- [x] 1.1 Add private modules under `cmake/`: `json_contract_model.py`
  (constants/`, NO_INDEX`, TYPE/FLAG/LITERAL constants, schema-section regex,
  production path/namespace/symbol/owner/map/line-count helpers),
  `json_contract_compiler.py` (schema traversal, `LiteralEncoder`,
  `compile_schema`, profile digest, `compile_contracts`; imports model and
  `json_schema_engine`), `json_contract_render.py` (C++ escaping/ident/view,
  test-support header/manifest, production header/unit/manifest,
  `render_outputs`; imports model), and `json_contract_guard.py` (engine/table
  token guards, ceiling checks, `production_runtime_guard`, manifest/header
  drift/section helpers, `check_outputs`; imports model). Keep dependency graph
  acyclic and stdlib/offline.
- [x] 1.2 Reduce `generate_json_schema_contracts.py` to a <=200-line CLI
  facade (`--root`, `--write`, `--check`, `--report`, `run_generate`, report/
  summary/main) importing helpers; verify no behavior/CLI/output changes and
  each helper <=600 lines (record measured line counts and import DAG in ADR
  0127).
- [x] 1.3 Change `check_json_contract_generated.py` and
  `check_json_schema_enforcement.py` to import specific modules (model/
  compiler/render/guard) instead of monolithic `generator`; update all direct
  symbol references; ensure gate reports/diagnostics and exit codes unchanged.
- [x] 1.4 Update tests referencing generator source text/constants
  (`json_contract_generated_gate_test.py`, `json_schema_runtime_test.py`,
  `json_schema_compiled_data_*.py`) to inspect the owning module(s) or CLI;
  regenerate/check outputs byte-identical; run generator/enforcement/
  compatibility/field-coverage reports and existing tests before moving on.

## 2. Split compiled-data scenario tests

- [x] 2.1 Add `tests/quality/json_schema_compiled_data_support.py` with shared
  `ROOT`/paths/limits, `PAIRS`, `ENGINE_TOKENS`, `HEADER_FORBIDDEN`,
  `BASELINE_PROFILE_SHA`, `read`/`run_script`/`run_gate`/
  `assert_gate_fragment`, `manifest_rows`, `profile_map`, `pair_paths`,
  `assert_selftest`; no test methods.
- [x] 2.2 Keep `tests/quality/json_schema_compiled_data_test.py` as surface/
  guard suite covering scenarios 1–12 and add
  `tests/quality/json_schema_compiled_data_ownership_test.py` covering
  scenarios 13–20; preserve every assertion and move each of the 20
  `@scenario quality/json-schema-compiled-data#...` annotations exactly once;
  all three files <=500 lines (record measured counts in ADR 0127).
- [x] 2.3 Register `nexigen_json_schema_compiled_data_ownership_test` in both
  Python branches of `tests/CMakeLists.txt` (`LABELS "quality"`, timeout 120,
  `SKIP_RETURN_CODE 77`) while keeping existing surface test name; update
  `quality/traceability.tsv` compiled-data row test owners; run both suites
  and `gen_scenario_map.py --check` provisionally.

## 3. Archive-fact corrections ledger and closeout helper

- [x] 3.1 Add `quality/archive-fact-corrections.tsv` with exact
  `# archive_fact_corrections 1` and 16-column header
  `archive/date/status/successor/reason` + 11 canonical fact columns; add
  `cmake/archive_fact_corrections.py` (<=400 lines) with strict parse/row
  validation (existing archive with expected-facts, ISO date, `accepted`
  status, non-empty successor/reason, non-negative integer facts) and
  latest-matching-correction lookup for all mismatched facts; add focused unit
  scenarios in new `archive_fact_corrections_test.py`.
- [x] 3.2 Integrate ledger into `cmake/check_architecture_docs.py`:
  parse/validate ledger globally when present (malformed fails closed),
  accept valid legacy `amendment.md` or matching latest ledger row for archived
  mismatches, report both alternatives' diagnostics when neither resolves, and
  retain `--write` refusal while any archived drift remains; preserve legacy
  amendment behavior/tests and all current 86 archives passing unchanged.
- [x] 3.3 Add `cmake/record_archive_fact_corrections.py` (<=250 lines):
  default read-only check reports unresolved archived drift (0 resolved,
  1 unresolved, 2 usage/malformed); `--write --successor SLUG --date
  YYYY-MM-DD` validates ledger/date/successor, appends one full-snapshot row
  per unresolved archive sorted by archive with atomic write, is idempotent on
  second run and never touches files under `openspec/changes/archive/`.
- [x] 3.4 Add ledger/helper temp-tree tests: valid matching row resolves drift
  in `--check-change-facts` and static gate; legacy amendment still accepted;
  malformed header/row/unknown archive/invalid date/status/successor/reason
  fails closed; stale/wrong/missing latest row fails; older row cannot bypass
  stale latest; helper check/write/idempotence/empty-run/no-archive-edit
  cases; verify `check_architecture_docs.py --self-test`,
  `architecture_docs_gate_test.py`, `architecture_facts_integration_test.py`
  and new tests green.

## 4. Capability tests, scripts, docs and records

- [x] 4.1 Add `tests/quality/tooling_closeout_efficiency_test.py` (<=500
  lines, scenarios for generator module size/DAG/import boundaries/output
  identity/tooling checks) and `tests/quality/archive_fact_corrections_test.py`
  (<=500 lines, scenarios for ledger schema/lookup/legacy/fail-closed/helper
  check/write/idempotence); jointly carry exactly 20
  `# @scenario quality/tooling-closeout-efficiency#...` annotations; register
  both CTests in both Python branches (`quality`, timeout 120, skip77).
- [x] 4.2 In those tests assert helper modules <=600/facade <=200/split
  compiled-data files <=500, acyclic import graph, byte-identical generated
  outputs/manifest v3/report, and that closeout fixtures append to one ledger
  without changing archived amendment/expected-facts/proposal/design/tasks
  bytes; extend the split compiled-data/ownership assertions accordingly.
- [x] 4.3 Update `quality/traceability.tsv` rows (`quality/architecture-facts`
  test names include new ledger tests; new `quality/tooling-closeout-efficiency`
  row names capability/helper tests and gate owners) and
  `quality/traceability-risk.tsv` new standard floor 100.0 reason measured
  20/20; update `quality/ratchet.tsv`/`quality/scenario-map.tsv` via
  `gen_scenario_map.py --update-floors` after archive (never lower); update
  quality-gates numeric summary via `check_quality_gates_docs.py --write`.
- [x] 4.4 Add ADR 0127 `docs/adr/0127-tooling-closeout-efficiency.md`
  (Accepted, 2026-12-28) recording measured module/test line counts/DAG,
  ledger schema/lookup/precedence, closeout helper CLI, architecture-facts
  spec change, rejected alternatives, migration/verification and expected
  closeout file-count reduction (85 amendments/177 files -> one ledger file
  plus normal change files); add `docs/adr/README.md` row and CHANGELOG entry.
- [x] 4.5 Update active docs: `docs/agents/quality-gates.md` (archive-facts
  ledger grammar/rows/precedence/helper commands, generator modules, tooling
  size ceilings, current counts), `docs/agents/architecture-rules.md` (rule
  8.7/1.9 and history), `AGENTS.md`, `openspec/config.yaml`,
  `docs/agents/json-schema-*.md`, `docs/architecture.md`/project overview/
  brief/Russian docs as needed, `GLOSSARY.md`/`GLOSSARY_RUS.md` (corrections
  ledger/closeout row/helper terms), JSON-schema/quality module docs; sweep
  stale "monolithic generator" or "per-archive amendment only" claims; run
  `check_docs_links.py`, `spec_consistency_test.py`,
  `architecture_docs_gate_test.py`, `check_architecture_docs.py --self-test`.

## 5. Verification and closeout

- [x] 5.1 Verify generator and tests: `python3 cmake/generate_json_schema_contracts.py
  --root . --check`, `check_json_contract_generated.py --report`,
  `check_json_schema_enforcement.py --report`, compatibility/field-coverage
  reports, all new/updated Python suites, `json_contract_generated_gate_test.py`,
  `json_schema_runtime_test.py`, split compiled-data tests, architecture
  docs/ledger tests; confirm outputs/manifests/profile hashes/report counts
  unchanged and no production file changes.
- [x] 5.2 Run static quality gates sequentially: clang-format check/no C++
  edits expected, `scripts/run-quality-gates.sh`, `check_architecture_docs.py
  --root .`, `check_quality_gates_docs.py`, `check_docs_links.py`,
  `check_build_budget.py`, configure/install/packaging, layering/detail
  privacy/public-surface/header/JSON-free/contracts gates; temporary-copy
  negative fixtures for malformed ledger, stale row, missing row, malformed
  helper args and ledger bypass; ensure no archive amendment file modified.
- [x] 5.3 Before archive validate active change:
  `openspec validate streamline-schema-tooling-closeout --strict`,
  `openspec validate --specs --strict`, `openspec status --change
  streamline-schema-tooling-closeout --json`,
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/streamline-schema-tooling-closeout` (before matches; after
  facts expected). Confirm new capability 5 req/20 scenarios, modified
  architecture-facts requirements preserve scenario counts, bodies <=500.
- [x] 5.4 Archive closeout: archive change, run
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor streamline-schema-tooling-closeout --date 2026-12-28` to append
  full snapshot rows for all drifted older archives to single ledger; verify
  `git diff --name-only openspec/changes/archive` shows only new archive dir
  and no existing `amendment.md`/`expected-facts.tsv` changes; run
  `gen_scenario_map.py --update-floors --root .` and
  `check_architecture_docs.py --root . --write` and
  `check_quality_gates_docs.py --root . --write`; verify facts modules 19,
  headers 553 (500+53), `source_cpp` 283, CLI 23, capabilities 245,
  requirements 1 916, scenarios 5 856, ADRs 126, archived changes 418; verify
  no predecessor archive files were touched; run strict active/specs/archived
  validations and clean tree check.
- [x] 5.5 Final sequential verification (only final wave runs full matrix):
  targeted schema/ledger/quality suites; `scripts/validate.sh --tier ci --j 64`;
  both coverage tiers (`--tier coverage --j 64`, `--tier coverage-com --j 64`);
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`; all cells PASS with
  zero failures and only existing named skips, test count increases from split/
  new CTests without lost assertions, no coverage/ratchet/tooling ceiling
  lowered, no build logs/generated artifacts committed; note final closeout
  file count in ADR 0127.

## Workflow follow-up

- Keep future closeout ledgers append-only; never rewrite historical
  `expected-facts.tsv`/`amendment.md` files or remove ledger rows. Optional
  separate follow-ups (not this change): split `json_schema_engine.py` (1 662
  lines) and `json_contract_generated_gate_test.py` (1 105 lines), and refresh
  `graphify` after implementation.
