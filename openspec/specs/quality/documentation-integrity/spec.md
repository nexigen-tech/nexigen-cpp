# quality/documentation-integrity Specification

## Purpose

Defines the documentation and archive-record integrity contract: preserved
archived expected-facts baselines, fail-closed successor validation in the
archive-fact corrections ledger, synchronized active quality prose/risk notes,
and the records/ADR verification that keeps the documentation criterion true.

## Requirements

### Requirement: Archived baseline facts are restored and preserved

The archived `retire-nexigen-hub` and `docs-record-integrity` `expected-facts.tsv`
files SHALL preserve their historical `before` baselines and actual post-archive
`after` values; ADR 0134/0135 SHALL record the one-time repairs, and future
archived baselines SHALL NOT be rewritten to post-change values.

#### Scenario: Retire-nexigen-hub archived baseline matches pre-change facts

- **WHEN** `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv` is read
- **THEN** its before column is 19 modules, 548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 250 capabilities, 1 942 requirements, 5 956 scenarios, 131 ADRs and 423 archived changes, while its after column is 18/534/480/54/274/22/247/1903/5840/132/424

#### Scenario: Archived facts gate remains green after baseline repair

- **WHEN** `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv` is read and `check_architecture_docs.py --root .`/`--check-change-facts` run for both repaired archives
- **THEN** the docs-change before column is 18/534/480/54/274/22/247/1903/5840/132/424, its after is 18/534/480/54/274/22/248/1908/5860/133/425, and both archived checks exit zero with preserved after values and no drift

#### Scenario: Baseline guard rejects post-change rewrites

- **WHEN** the documentation-integrity test checks both restored baselines against their original values or a fixture rewrites `before` to equal post-change values
- **THEN** the restored records pass and the rewrite fixture fails closed naming the archived path and fact

#### Scenario: Other historical archives stay frozen

- **WHEN** `git diff --diff-filter=M b2fba659 -- openspec/changes/archive` and the archive tree are inspected
- **THEN** only the authorized `retire-nexigen-hub/expected-facts.tsv` modification appears among pre-existing archives, newly added archive directories are ignored, and all other archived files/ADRs remain byte-identical

### Requirement: Archive-fact ledger successors resolve and preflight rows are removed

`quality/archive-fact-corrections.tsv` SHALL retain append-only closeout
snapshots with no preflight rows; after the 2026-12-29 closeouts it has 989
data rows, and every `successor` SHALL resolve to an active change directory or
archived change name/suffix; unknown/preflight successors SHALL fail closed.

#### Scenario: Ledger drops preflight rows and retains final snapshots

- **WHEN** `quality/archive-fact-corrections.tsv` is parsed after the closeout
- **THEN** it has 989 data rows: zero preflight rows, 92 `retire-nexigen-hub` rows at 18/534/480/54/274/22/247/1903/5840/132/424, 93 `docs-record-integrity` rows at 18/534/480/54/274/22/248/1908/5860/133/425 and 94 `fix-record-integrity-closeout` rows at 18/534/480/54/274/22/248/1908/5860/134/426, with all successors resolving to archives

#### Scenario: Unknown or preflight successor fails closed

- **WHEN** a fixture ledger row names a successor that is neither an active change directory nor an archived change name/suffix
- **THEN** `archive_fact_corrections.py` and `check_architecture_docs.py` fail non-zero naming the ledger path, line and successor; valid active/archived successors remain accepted

#### Scenario: Append-only history and latest-row precedence stay intact

- **WHEN** the ledger parser and resolver evaluate historical rows and final successor rows
- **THEN** existing rows are preserved in order, exact duplicate rows are still rejected, the latest matching row still wins, and archived `after` drift still resolves or fails closed as before

#### Scenario: Check and write helpers share successor validation

- **WHEN** `archive_fact_corrections.py --self-test`, `record_archive_fact_corrections.py --self-test` and the closeout tests run
- **THEN** both helpers accept only active/archived successor slugs, reject unknown/preflight slugs without writing, and preserve deterministic check/write diagnostics

### Requirement: Active quality prose and risk notes reflect post-hub truth

Active quality documentation and traceability notes SHALL state current
post-ADR-0133/0134 facts: `TODO.md` residual status matches the live
`report_test_cycle.py`/matrix evidence (baseline 5/10 scopes OVER, wall 1211 s),
header-cost is 48 rows, and public-surface risk/traceability reasons use 480
public / 534 total headers.

#### Scenario: TODO residual risk matches current test-cycle evidence

- **WHEN** `TODO.md`, `cmake/report_test_cycle.py --root .` and the residual-risk section are inspected
- **THEN** the section matches the current report/matrix measurement (baseline 5 of 10 scopes OVER, wall sum 1211 s, over-budget debug-com 228/166, release-com 221/163, tsan-com 262/203, asan-com 265/195, coverage-com 382.88/327), keeps the 48-header cost note, references ADR 0133, and contains no stale 9/10, 1213 s or 1652 s claim

#### Scenario: Traceability risk reasons and notes use 480/534

- **WHEN** `quality/traceability-risk.tsv` and `quality/traceability.tsv` are scanned for public-surface rows
- **THEN** the three public-surface risk reasons describe current 480 public / 534 total headers, the public-surface traceability note says at-most-480, and no current 494/548 claim remains in either registry

#### Scenario: Active prose truth gates stay green

- **WHEN** `check_docs_links.py`, `check_quality_gates_docs.py`, `spec_consistency_test.py` and the quick-hygiene test run
- **THEN** all exit zero, generated summary facts are unchanged at 18 modules/534 headers/480 public, and the updated prose contains no stale current-count or test-cycle claims

#### Scenario: Risk/traceability floors and rows remain unchanged

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** the registries retain 248 capabilities, 248 risk rows, 68 ratchet gates and 4 065 bound scenarios with no floor lowered

### Requirement: Documentation integrity ADR specs and tests are registered

ADR `0134-documentation-record-integrity.md` and ADR
`0135-repair-record-integrity-closeout.md` SHALL be Accepted and indexed, the
`quality/tooling-closeout-efficiency` successor rules SHALL stay enforced,
docs/agents/quality-gates and config/glossary/changelog SHALL record the record
policy, and capability `quality/documentation-integrity` SHALL bind 20
scenarios through its dedicated test and both CTest branches.

#### Scenario: ADR 0134 records repair cleanup rule and alternatives

- **WHEN** `docs/adr/0134-documentation-record-integrity.md`, `docs/adr/0135-repair-record-integrity-closeout.md` and `docs/adr/README.md` are inspected
- **THEN** ADR 0134 remains Accepted and records the initial baseline/ledger repair, and ADR 0135 is Accepted on 2026-12-29 recording the restored `docs-record-integrity` baseline, post-archive `--diff-filter=M` guard repair, fresh matrix verification, rejected alternatives and exact values

#### Scenario: Specs and active docs record the new record policy

- **WHEN** `openspec validate fix-record-integrity-closeout --strict`, `openspec validate --specs --strict`, `check_architecture_docs.py`, `check_docs_links.py` and `check_quality_gates_docs.py` run
- **THEN** strict validations pass, `quality/documentation-integrity` remains in main specs, docs/agents/quality-gates and AGENTS/config/README/CHANGELOG/glossary reference ADR 0135, and no former archive-integrity rule is weakened

#### Scenario: Documentation-integrity test binds all twenty scenarios

- **WHEN** `tests/quality/documentation_integrity_test.py` and `tests/CMakeLists.txt` are inspected and the test runs after archive
- **THEN** the test is at most 500 lines, contains exactly 20 `@scenario quality/documentation-integrity#...` annotations, passes with zero failures, and `nexigen_documentation_integrity_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: Traceability and risk rows bind the new capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive closeout
- **THEN** `quality/documentation-integrity` remains bound 20/20 at standard floor 100.0, risk rows remain 248 (critical 103 / standard 95 / low 50), scenario-map/floors stay exact with nothing lowered, and all capabilities meet floors

### Requirement: Final verification records clean facts and closeout

The change SHALL pass static gates, targeted documentation/ledger/archive
tests, CI, coverage tiers and the canonical sequential matrix with no runtime or
budget regression, and archive closeout SHALL record final facts without
preflight ledger rows or stale matrix evidence.

#### Scenario: Static and targeted verification passes

- **WHEN** `scripts/run-quality-gates.sh`, strict OpenSpec validations, `archive_fact_corrections` selftests, `documentation_integrity_test`, `retire_nexigen_hub_test` and packaging/quality tests run
- **THEN** all exit zero with no stale baseline/ledger/prose errors, the post-archive test failure is gone, and no historical archive other than the two authorized baseline repairs changed

#### Scenario: Debug Release TSan and ASan matrix passes

- **WHEN** `scripts/validate.sh --tier ci` and `scripts/run-test-matrix.sh -j 64` run sequentially after the fixes (never parallel heavy builds)
- **THEN** Debug, Release (`-O3 -march=native -flto` with latency gates), TSan and ASan cells pass in COM and COM-free configurations with `nexigen_documentation_integrity_test` green in every cell, zero failures and only pre-existing named skips; the recorded matrix summary is fresh for archived HEAD

#### Scenario: Coverage and quality floors remain intact

- **WHEN** both coverage tiers, `check_ratchet.py`, `gen_scenario_map.py --check`, `check_quality_gates_docs.py` and `check_architecture_docs.py --show-facts` run after archive
- **THEN** all coverage floors pass without lowering, ratchet/risk rows and floors stay exact, and facts are 18 modules, 534 headers (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 248 capabilities, 1 908 requirements, 5 860 scenarios, 134 ADRs and 426 archived changes

#### Scenario: Single-pass ledger closeout leaves clean tree

- **WHEN** the change is archived and `record_archive_fact_corrections.py --root . --write --successor fix-record-integrity-closeout --date 2026-12-29` runs once
- **THEN** the ledger has 989 data rows (895 + 94 final snapshots) with all successors resolving to archives, zero `docs-record-integrity-preflight`/preflight rows restore, both repaired baselines stay preserved, `graphify update .` runs, and the committed worktree is clean
