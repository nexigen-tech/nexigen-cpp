# Spec Delta

## REMOVED Requirements

### Requirement: Archived fact mismatches require a valid amendment

**Reason**: Replaced by the amendment-or-ledger requirement so closeout
corrections can be recorded once in a central append-only ledger while legacy
per-archive amendments remain accepted.

**Migration**: Use `Archived fact mismatches require a valid amendment or
ledger correction`; existing `amendment.md` files need no change, and new
successor closeouts append matching rows to
`quality/archive-fact-corrections.tsv`.

## ADDED Requirements

### Requirement: Archived fact mismatches require a valid amendment or ledger correction

When an archived change's computed facts differ from `after`, the helper SHALL
pass if either `amendment.md` meets its Date/Status/structured-fact/reference
rules or the latest matching row in `quality/archive-fact-corrections.tsv`
matches every mismatched fact's actual value; otherwise it SHALL exit 1 naming
every failed condition.

#### Scenario: Valid amendment accepts archived mismatch

- **WHEN** an archived change mismatches and `amendment.md` has `Date:`/`Status:`, a structured fact entry with the actual value for every mismatched fact, and an exact `amendment.md` reference
- **THEN** the helper exits 0 reporting the mismatched facts as amended

#### Scenario: Missing or incomplete amendment fails

- **WHEN** an archived change mismatches and neither `amendment.md` nor a matching latest ledger row supplies `Date:`/`Status:`-equivalent metadata and every actual mismatched fact value
- **THEN** the helper exits 1 naming every amendment problem and ledger-correction reason instead of accepting the drift

#### Scenario: Unreferenced amendment fails

- **WHEN** an archived change mismatches and a complete `amendment.md` is not referenced by any of `proposal.md`, `design.md` or `tasks.md` and no matching ledger row resolves it
- **THEN** the helper exits 1 requiring an exact `amendment.md` reference or a valid ledger correction

#### Scenario: Substring reference does not count

- **WHEN** an archived change mismatches and the only amendment reference is a longer name such as `old-amendment.md` or `amendment.md.bak`, with no matching ledger row
- **THEN** the helper exits 1 requiring an exact `amendment.md` filename or path reference or a valid ledger correction

#### Scenario: Prose-only fact mention is not a structured line

- **WHEN** an archived change mismatches and `amendment.md` mentions a fact and actual value only inside prose and no latest ledger row matches every mismatched fact
- **THEN** the helper exits 1 naming the missing structured fact/ledger correction instead of accepting the drift

## MODIFIED Requirements

### Requirement: Archived changes with expected-facts are verified in static gates

The normal architecture-docs check (`scripts/run-quality-gates.sh`, hooks,
CTest and `scripts/validate.sh`) SHALL validate every archived change carrying
`expected-facts.tsv` against computed facts, accepting matching `after`
values, a valid `amendment.md`, or a valid matching latest row in
`quality/archive-fact-corrections.tsv`; malformed data, invalid corrections
and drift without either SHALL fail, legacy archives without the file SHALL
pass, and `--write` SHALL refuse while errors exist.

#### Scenario: Stale archived change without amendment fails the static gate

- **WHEN** an archived change's `expected-facts.tsv` `after` value differs from the computed fact and the architecture-docs gate runs via the shared static runner, hook, CTest or `scripts/validate.sh` without a valid `amendment.md` or matching latest ledger row
- **THEN** the gate exits non-zero naming the archived change path, the fact expected/actual values and the amendment/ledger problem

#### Scenario: Valid amendment passes the static gate

- **WHEN** an archived change's `after` values differ from computed facts and either `amendment.md` has `Date:`/`Status:`, structured fact entries with the actual values and an exact `amendment.md` reference, or the latest ledger row matches every mismatched fact
- **THEN** the normal architecture-docs gate accepts the archive as corrected and reports the corrected facts

#### Scenario: Legacy archive without expected-facts remains accepted

- **WHEN** an archived change directory has no `expected-facts.tsv` and the normal architecture-docs gate runs
- **THEN** the gate accepts the legacy archive and reports no error for it

#### Scenario: Malformed archived expected-facts fails closed

- **WHEN** an archived change's `expected-facts.tsv` has a wrong header, misses or duplicates a fact, or contains a non-integer value, or the corrections ledger is malformed
- **THEN** the normal architecture-docs gate exits non-zero naming the archive-relative path and row, missing key or ledger path/line without writing files

#### Scenario: Write mode refuses while archived facts drift

- **WHEN** `--write` runs while an archived change has stale `after` values without a valid amendment or matching ledger correction
- **THEN** the gate exits non-zero before rewriting any facts region and names the archived-change error
