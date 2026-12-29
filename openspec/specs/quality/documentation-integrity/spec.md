# quality/documentation-integrity Specification

## Purpose

Defines the documentation and archive-record integrity contract: preserved
archived expected-facts baselines, fail-closed successor validation in the
archive-fact corrections ledger, synchronized active quality prose/risk notes,
and the records/ADR verification that keeps the documentation criterion true.

## Requirements

### Requirement: Archived baseline facts are restored and preserved

The archived `retire-nexigen-hub` `expected-facts.tsv` SHALL restore its
historical `before` column to the original pre-change baseline and keep its
actual post-archive `after` values; ADR 0134 SHALL record the one-time
correction, and future archived baselines SHALL NOT be rewritten to post-change
values.

#### Scenario: Retire-nexigen-hub archived baseline matches pre-change facts

- **WHEN** `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv` is read
- **THEN** its before column is 19 modules, 548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 250 capabilities, 1 942 requirements, 5 956 scenarios, 131 ADRs and 423 archived changes, while its after column is 18/534/480/54/274/22/247/1903/5840/132/424

#### Scenario: Archived facts gate remains green after baseline repair

- **WHEN** `check_architecture_docs.py --root .` and `--check-change-facts openspec/changes/archive/2026-12-29-retire-nexigen-hub` run
- **THEN** both exit zero, archived facts resolve with the preserved after values, and no amendment/ledger drift is reported for this archive

#### Scenario: Baseline guard rejects post-change rewrites

- **WHEN** the documentation-integrity test checks the restored baseline against the creation-commit values or a fixture rewrites `before` to equal post-change values
- **THEN** the restored record passes and the rewrite fixture fails closed naming the archived path and fact

#### Scenario: Other historical archives stay frozen

- **WHEN** the change diff is inspected
- **THEN** only the authorized `retire-nexigen-hub/expected-facts.tsv` baseline (and its ADR reference) changes among archived records, and all other archived changes/ADRs remain byte-identical

### Requirement: Archive-fact ledger successors resolve and preflight rows are removed

`quality/archive-fact-corrections.tsv` SHALL remove the 92 superseded
`retire-nexigen-hub-preflight` rows (894 → 802 data rows) while retaining the
final `retire-nexigen-hub` rows; every remaining row's `successor` SHALL resolve
to an active change directory or an archived change name, and unknown/preflight
successors SHALL fail closed in parser and fixture tests.

#### Scenario: Ledger drops preflight rows and retains final snapshots

- **WHEN** `quality/archive-fact-corrections.tsv` is parsed after cleanup
- **THEN** it has 802 data rows, zero `retire-nexigen-hub-preflight` rows, 92 `retire-nexigen-hub` rows at 18/534/480/54/274/22/247/1903/5840/132/424, and all eight remaining successor slugs resolve to archived changes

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

Active quality documentation and traceability notes SHALL state the current
post-ADR-0133 facts rather than pre-hub numbers: `TODO.md` residual test-cycle
status is 5/10 scopes OVER with matrix wall sum 1213 s, header-cost is 48 rows,
and public-surface risk/traceability reasons use 480 public / 534 total headers.

#### Scenario: TODO residual risk matches current test-cycle evidence

- **WHEN** `TODO.md`, `cmake/report_test_cycle.py --root .` and the residual-risk section are inspected
- **THEN** the section states 5 of 10 scopes OVER, wall sum 1213 s and the current over-budget scopes (`debug-com` 229/166, `release-com` 221/163, `tsan-com` 260/203, `asan-com` 267/195, `coverage-com` 384.27/327), keeps the 48-header cost note, references ADR 0133, and contains no current claim of 9/10 or 1652 s

#### Scenario: Traceability risk reasons and notes use 480/534

- **WHEN** `quality/traceability-risk.tsv` and `quality/traceability.tsv` are scanned for public-surface rows
- **THEN** the three public-surface risk reasons describe current 480 public / 534 total headers, the public-surface traceability note says at-most-480, and no current 494/548 claim remains in either registry

#### Scenario: Active prose truth gates stay green

- **WHEN** `check_docs_links.py`, `check_quality_gates_docs.py`, `spec_consistency_test.py` and the quick-hygiene test run
- **THEN** all exit zero, generated summary facts are unchanged at 18 modules/534 headers/480 public, and the updated prose contains no stale current-count or test-cycle claims

#### Scenario: Risk/traceability floors and rows remain unchanged

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run before adding the new capability
- **THEN** the four hub-free registries retain their baseline counts/floors (247 capabilities, 247 risk rows, 68 ratchet gates, 4 045 bound scenarios) with no floor lowered

### Requirement: Documentation integrity ADR specs and tests are registered

ADR `0134-documentation-record-integrity.md` SHALL be Accepted and indexed,
the `quality/tooling-closeout-efficiency` delta SHALL update archive-fact
successor rules, docs/agents/quality-gates and config/glossary/changelog SHALL
record the new truth, and capability `quality/documentation-integrity` SHALL
bind 20 scenarios through a dedicated test and both CTest branches.

#### Scenario: ADR 0134 records repair cleanup rule and alternatives

- **WHEN** `docs/adr/0134-documentation-record-integrity.md` and `docs/adr/README.md` are inspected
- **THEN** ADR 0134 is Accepted on 2026-12-29 and records the baseline repair values, the 92-row preflight cleanup, the successor-resolution rule, active-prose sync, rejected alternatives (keep preflight rows, leave baseline overwritten, rewrite archive history broadly) and verification

#### Scenario: Specs and active docs record the new record policy

- **WHEN** `openspec validate docs-record-integrity --strict`, `openspec validate --specs --strict`, `check_architecture_docs.py`, `check_docs_links.py` and `check_quality_gates_docs.py` run
- **THEN** strict validations pass, `quality/tooling-closeout-efficiency` includes the successor rule, docs/agents/quality-gates describes the 802-row ledger and baseline repair, AGENTS/config/README/CHANGELOG/glossary references are current, and no former archive-integrity rule is weakened

#### Scenario: Documentation-integrity test binds all twenty scenarios

- **WHEN** `tests/quality/documentation_integrity_test.py` and `tests/CMakeLists.txt` are inspected and the test runs
- **THEN** the test is at most 500 lines, contains exactly 20 `@scenario quality/documentation-integrity#...` annotations, passes, and `nexigen_documentation_integrity_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: Traceability and risk rows bind the new capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive closeout
- **THEN** `quality/documentation-integrity` is bound 20/20 at standard floor 100.0, risk rows become 248 (critical 103 / standard 95 / low 50), scenario-map/floors are updated by script without lowering, and all capabilities meet floors

### Requirement: Final verification records clean facts and closeout

The change SHALL pass static gates, targeted documentation/ledger tests, CI,
coverage tiers and the canonical sequential matrix with no runtime or budget
regression, and archive closeout SHALL record final facts without restoring
preflight ledger rows.

#### Scenario: Static and targeted verification passes

- **WHEN** `scripts/run-quality-gates.sh`, strict OpenSpec validations, `archive_fact_corrections` selftests, `documentation_integrity_test`, `retire_nexigen_hub_test` and packaging/quality tests run
- **THEN** all exit zero with no stale hub/baseline/ledger/prose errors and no historical archive other than the authorized baseline repair changed

#### Scenario: Debug Release TSan and ASan matrix passes

- **WHEN** `scripts/validate.sh --tier ci` and `scripts/run-test-matrix.sh -j 64` run sequentially (never parallel heavy builds)
- **THEN** Debug, Release (`-O3 -march=native -flto` with latency gates), TSan and ASan cells pass in COM and COM-free configurations with zero failures and only pre-existing named skips

#### Scenario: Coverage and quality floors remain intact

- **WHEN** both coverage tiers, `check_ratchet.py`, `gen_scenario_map.py --check`, `check_quality_gates_docs.py` and `check_architecture_docs.py --show-facts` run after archive
- **THEN** all coverage floors pass without lowering, ratchet/risk floors equal or rise, and facts are 18 modules, 534 headers (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 248 capabilities, 1 908 requirements, 5 860 scenarios, 133 ADRs and 425 archived changes

#### Scenario: Single-pass ledger closeout leaves clean tree

- **WHEN** the change is archived and `record_archive_fact_corrections.py --root . --write --successor docs-record-integrity --date 2026-12-29` runs once
- **THEN** the ledger has one final snapshot per unresolved archive with resolvable successors, zero `retire-nexigen-hub-preflight`/preflight rows are restored, archived baselines stay preserved, `graphify update .` is run, and the committed worktree is clean
