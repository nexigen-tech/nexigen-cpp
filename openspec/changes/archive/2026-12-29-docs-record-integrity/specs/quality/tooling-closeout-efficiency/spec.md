# Spec Delta

## MODIFIED Requirements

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
