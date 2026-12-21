# Spec Delta

## ADDED Requirements

### Requirement: Archived changes with expected-facts are verified in static gates

The normal architecture-docs check (`scripts/run-quality-gates.sh`, hooks,
CTest and `scripts/validate.sh`) SHALL validate every archived change carrying
`expected-facts.tsv` against computed facts, accepting matching `after` values
or a valid `amendment.md`. Malformed data, invalid amendments and drift
without a valid amendment SHALL fail; legacy archives without the file SHALL
pass; `--write` SHALL refuse while any change-fact error exists.

#### Scenario: Stale archived change without amendment fails the static gate

- **WHEN** an archived change's `expected-facts.tsv` `after` value differs from the computed fact and the architecture-docs gate runs via the shared static runner, hook, CTest or `scripts/validate.sh` without a valid `amendment.md`
- **THEN** the gate exits non-zero naming the archived change path, the fact expected/actual values and the amendment problem

#### Scenario: Valid amendment passes the static gate

- **WHEN** an archived change's `after` values differ from computed facts and `amendment.md` has `Date:`/`Status:`, structured fact entries with the actual values and an exact `amendment.md` reference in `proposal.md`, `design.md` or `tasks.md`
- **THEN** the normal architecture-docs gate accepts the archive as amended

#### Scenario: Legacy archive without expected-facts remains accepted

- **WHEN** an archived change directory has no `expected-facts.tsv` and the normal architecture-docs gate runs
- **THEN** the gate accepts the legacy archive and reports no error for it

#### Scenario: Malformed archived expected-facts fails closed

- **WHEN** an archived change's `expected-facts.tsv` has a wrong header, misses or duplicates a fact, or contains a non-integer value
- **THEN** the normal architecture-docs gate exits non-zero naming the archive-relative path and row or missing key without writing files

#### Scenario: Write mode refuses while archived facts drift

- **WHEN** `--write` runs while an archived change has stale `after` values without a valid amendment
- **THEN** the gate exits non-zero before rewriting any facts region and names the archived-change error
