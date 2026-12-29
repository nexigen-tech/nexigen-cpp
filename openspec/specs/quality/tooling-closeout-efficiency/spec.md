# quality/tooling-closeout-efficiency Specification

## Purpose
Modularize JSON-schema generator and compiled-data acceptance tests, and
centralize archived-fact closeout corrections in one append-only ledger while
preserving generated outputs, legacy amendments and fail-closed verification
(ADR 0127).

## Requirements

### Requirement: JSON contract generator is decomposed into bounded private modules

`cmake/generate_json_schema_contracts.py` SHALL remain the single CLI
entrypoint but delegate to bounded private `json_contract_*` modules for
model, compilation, rendering and guards; helpers SHALL form an acyclic import
graph, each helper module SHALL stay at or below 600 lines, and the facade at
or below 200 lines without changing outputs, reports or guards.

#### Scenario: CLI facade preserves write check and report behavior

- **WHEN** `python3 cmake/generate_json_schema_contracts.py --root . --write`, `--check` and `--report` run
- **THEN** all generated headers, units and manifests remain byte-identical to baseline, `check_json_contract_generated.py --report` prints the same 24 validators/26 profiles/1 normalizer/9 owners, `engine_copies=0`, header/unit/total lines 390/5426/5816, and invalid schemas still leave every output untouched

#### Scenario: Generator helper modules are bounded and acyclic

- **WHEN** the generator source set and its Python import graph are inspected
- **THEN** `json_contract_model.py`, `json_contract_compiler.py`, `json_contract_render.py` and `json_contract_guard.py` own their separated model/compiler/render/guard responsibilities, imports form an acyclic DAG, each helper is at most 600 lines, the CLI facade is at most 200 lines, and exact measured counts are recorded in ADR 0127

#### Scenario: Gates and fixtures import clear module boundaries

- **WHEN** `check_json_contract_generated.py`, `check_json_schema_enforcement.py` and generator/runtime/compiled-data tests inspect generator symbols or source tokens
- **THEN** they import the owning model/compiler/render/guard modules directly (or invoke the documented CLI), no gate depends on a monolithic re-export module, and all existing drift, manifest, ceiling, engine-token and report assertions remain equivalent

#### Scenario: Generator split preserves all schema and guard behavior

- **WHEN** existing schema compatibility, generated-contract, enforcement, runtime, compiled-data and parser suites run after the split
- **THEN** 28 schemas / 24 config / 62 valid / 114 invalid / migration 0, 24/26/1/9 production counts, manifest v3 26x12 rows, profile `sha256` values, field coverage 1 141/2 365/76 and fail-closed negative fixtures remain unchanged

### Requirement: Compiled-data acceptance tests are split along scenario seams

The 789-line `tests/quality/json_schema_compiled_data_test.py` SHALL be
decomposed into shared support plus surface/guard and ownership/closeout test
modules, each at or below 500 lines, preserving all 20
`quality/json-schema-compiled-data` scenario annotations, assertions, CTest
coverage and traceability bindings.

#### Scenario: Shared support holds constants and helpers without tests

- **WHEN** the split test files are inspected and measured
- **THEN** `json_schema_compiled_data_support.py` provides `PAIRS`, forbidden/engine token lists, baseline profile hashes, manifest/profile readers and CLI/gate helpers, exposes no test cases, and each support/surface/ownership file is at most 500 lines with measured counts in ADR 0127

#### Scenario: All 20 scenario annotations and assertions are preserved

- **WHEN** `gen_scenario_map.py --check` and both split test suites run
- **THEN** each of the 20 `@scenario quality/json-schema-compiled-data#...` headings appears exactly once across the split files, every pre-existing assertion/negative fixture is retained or strengthened, and the capability remains bound at 20/20 floor 100.0

#### Scenario: Split CTest registration keeps both Python branches complete

- **WHEN** `tests/CMakeLists.txt` is inspected with and without Python
- **THEN** the existing `nexigen_json_schema_compiled_data_test` continues to run the surface/guard suite, `nexigen_json_schema_compiled_data_ownership_test` is registered for the ownership/closeout suite in both branches with `LABELS "quality"`, timeout and skip-return-77 fallback, and `quality/traceability.tsv` lists both test owners

#### Scenario: Split suites pass with one additional test entry per cell

- **WHEN** both split suites and the final sequential full matrix run
- **THEN** all split tests pass with zero failures, the matrix test total increases by one per configuration from the added ownership CTest, skip counts and existing named skips stay unchanged, and no test assertion or scenario binding is lost

### Requirement: Archived fact drift is recorded in one append-only closeout ledger

`quality/archive-fact-corrections.tsv` (`# archive_fact_corrections 1`, 16
columns: archive/date/status/successor/reason plus 11 facts) SHALL remain an
append-only closeout ledger; each `successor` SHALL resolve to an active change
directory or archived change name/suffix, and unknown/preflight successors
SHALL fail closed. `check_architecture_docs.py` SHALL accept a valid latest
matching row instead of legacy `amendment.md`, keeping malformed/stale
corrections fail-closed.

#### Scenario: Corrections ledger schema is strict

- **WHEN** `quality/archive-fact-corrections.tsv` is parsed
- **THEN** it has exact version/16-column header, every non-comment row has 16 tab-separated cells, archive names an existing archived change carrying `expected-facts.tsv`, date is ISO, status is `accepted`, successor is a non-empty slug resolving to an active change directory or archived change name/suffix, reason is non-empty without tabs/newlines, and all 11 fact cells are non-negative integers; malformed, unknown or preflight rows fail naming path/line/cell

#### Scenario: Matching ledger row resolves archived drift

- **WHEN** an archived change's `after` differs from computed facts and the latest ledger row for that archive matches every mismatched fact's actual value
- **THEN** both `check_architecture_docs.py --check-change-facts <archive>` and the normal architecture-docs gate exit 0 reporting the corrected facts, while a valid legacy `amendment.md` remains accepted through the existing rules

#### Scenario: Stale malformed or missing correction fails closed

- **WHEN** no ledger row exists, the latest row's value is stale/wrong for a mismatched fact, an older row tries to bypass a stale latest row, or the ledger is malformed
- **THEN** the gate exits non-zero naming the archive path, mismatched fact expected/actual values, ledger path/row and amendment reasons; `--write` refuses to rewrite facts regions while any such drift remains

#### Scenario: Ledger corrections leave historical archive files unchanged

- **WHEN** a ledger row resolves archived drift during closeout
- **THEN** that archive's `expected-facts.tsv`, `amendment.md`, `proposal.md`, `design.md` and `tasks.md` remain byte-identical, existing legacy amendments stay untouched, and corrections accumulate only by appending rows to the single ledger file; the separate ADR 0134 baseline repair is the only explicitly authorized archived expected-facts edit

### Requirement: Closeout helper appends corrections without editing archived changes

`cmake/record_archive_fact_corrections.py` SHALL provide deterministic
check/write closeout: default read-only mode reports unresolved archived fact
drift, while `--write --successor SLUG --date YYYY-MM-DD` appends one
full-snapshot ledger row per unresolved archive, is idempotent, refuses
malformed inputs, requires SLUG to resolve to an active change directory or
archived change name/suffix, and never modifies files under
`openspec/changes/archive/`.

#### Scenario: Check mode is read-only and reports unresolved drift

- **WHEN** the helper runs without `--write` on a tree where all archived facts resolve via after/amendment/ledger or where some remain unresolved
- **THEN** it modifies no files, exits 0 when all records resolve, exits 1 naming unresolved archives/count and the required write invocation when corrections are needed, and exits 2 on usage or malformed ledger errors

#### Scenario: Write mode appends one sorted row per unresolved archive and is idempotent

- **WHEN** `--write --successor SLUG --date YYYY-MM-DD` runs twice on a tree with unresolved archived drift
- **THEN** the first run appends one full current-fact snapshot row per unresolved archive in archive-name order to `quality/archive-fact-corrections.tsv`, the second run appends zero rows and leaves the ledger byte-identical, and the gate accepts every newly corrected archive

#### Scenario: Helper rejects malformed metadata and ledger safely

- **WHEN** the helper receives a missing/invalid successor, an unknown/preflight successor slug, invalid date, malformed ledger, unknown archive or illegal fact value
- **THEN** it exits non-zero with deterministic diagnostics, writes nothing and leaves existing ledger bytes unchanged; temporary-copy tests cover every failure mode

#### Scenario: Fixture closeout edits one ledger and zero archived files

- **WHEN** a temporary fixture with several archived expected-facts changes and stale legacy amendments is closed out with `--write`
- **THEN** all corrections live in one ledger file, every archived directory/file remains byte-identical, the normal architecture-docs gate and `--check-change-facts` pass, and no per-archive `amendment.md` is appended or rewritten

### Requirement: Tooling budgets records and final verification bind the change

Capability `quality/tooling-closeout-efficiency` SHALL bind 20 scenarios at
floor 100.0; ADR 0127, `quality/architecture-facts` deltas, docs/rules/config/
glossary/CHANGELOG, scenario map and facts SHALL record modular generator,
split tests and closeout ledger; facts update capabilities 244->245,
requirements 1911->1916, scenarios 5836->5856, ADRs 125->126 and archived
changes 417->418 with `source_cpp` 283 unchanged.

#### Scenario: Tooling ceilings and import DAG are tested

- **WHEN** the new tooling/ledger tests run
- **THEN** generator helper <=600/facade <=200 and compiled-data support/surface/ownership <=500 line ceilings are asserted, Python imports are acyclic, and temporary-copy negative cases fail closed for oversized files, malformed ledger, stale correction rows and unsafe helper arguments

#### Scenario: ADR documentation and rules record the new workflow

- **WHEN** ADR 0127, `docs/adr/README.md`, `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`, `AGENTS.md`, `openspec/config.yaml`, JSON-schema docs, `CHANGELOG.md` and glossaries are inspected
- **THEN** they record the generator module seams/ceilings, split test ownership, ledger path/version/16-column grammar/latest-row precedence/legacy compatibility, closeout helper command, exact measured line counts and closeout file reduction; docs links and spec consistency pass

#### Scenario: Traceability facts and quality summary update without lowering floors

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py`, `check_architecture_docs.py --show-facts` and `check_quality_gates_docs.py` run after archive
- **THEN** `quality/tooling-closeout-efficiency` is bound 20/20 at floor 100.0, all 245 capabilities meet floors, scenario map/floors are raised or equal with nothing lowered, facts are modules 19, headers 553 (500+53), `source_cpp` 283, CLI 23, capabilities 245, requirements 1916, scenarios 5856, ADRs 126 and archived changes 418, and the generated quality summary matches authorities

#### Scenario: Final sequential verification passes with ledger closeout

- **WHEN** strict OpenSpec validation, static quality gates, targeted schema/ledger/tests, CI tier, both coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially one job at a time
- **THEN** all steps/cells pass with zero failures and only existing named skips, no production C++/headers/schemas/contracts/generated outputs changed, all older archived amendment files remain byte-identical while one ledger file records closeout corrections, no floor/ceiling is lowered and the worktree is clean
