# Spec Delta

## MODIFIED Requirements

### Requirement: Archived fact mismatches require a valid amendment

When an archived change's computed facts differ from `after`, the helper SHALL
pass only if `amendment.md` exists, contains `Date:` and `Status:` lines, has a
structured start-of-line fact entry (`<fact>: <actual>` or `<fact> = <actual>`,
with optional list marker and markdown emphasis) for every mismatched fact, and
is referenced by an exact `amendment.md` filename/path token in `proposal.md`,
`design.md` or `tasks.md`. Otherwise it SHALL exit 1 naming every failed
condition.

#### Scenario: Valid amendment accepts archived mismatch

- **WHEN** an archived change mismatches and `amendment.md` has `Date:`/`Status:`, a structured fact entry with the actual value for every mismatched fact, and an exact `amendment.md` reference
- **THEN** the helper exits 0 reporting the mismatched facts as amended

#### Scenario: Missing or incomplete amendment fails

- **WHEN** an archived change mismatches and `amendment.md` is missing, lacks `Date:`/`Status:`, or lacks a structured fact entry with the actual value for a mismatched fact
- **THEN** the helper exits 1 naming the amendment problem instead of accepting the drift

#### Scenario: Unreferenced amendment fails

- **WHEN** an archived change mismatches and a complete `amendment.md` is not referenced by any of `proposal.md`, `design.md` or `tasks.md`
- **THEN** the helper exits 1 requiring a reference to `amendment.md` in the archived artifacts

#### Scenario: Substring reference does not count

- **WHEN** an archived change mismatches and the only reference is a longer name such as `old-amendment.md` or `amendment.md.bak`
- **THEN** the helper exits 1 requiring an exact `amendment.md` filename or path reference

#### Scenario: Prose-only fact mention is not a structured line

- **WHEN** an archived change mismatches and `amendment.md` mentions a fact and actual value only inside prose rather than a structured start-of-line fact entry
- **THEN** the helper exits 1 naming the missing structured fact entry instead of accepting the drift

### Requirement: Active changes require expected-facts.tsv in static gates

The normal architecture-docs check (`scripts/run-quality-gates.sh`, git hooks,
CTest and `scripts/validate.sh`) SHALL require every active change under
`openspec/changes/<slug>` to have a valid `expected-facts.tsv` whose `before`
values equal the computed facts. Missing, malformed or mismatched records SHALL
fail naming the full path and, for mismatch, the fact, expected before and
actual values; archived legacy changes without the file remain accepted.

#### Scenario: Active change without expected-facts fails the static gate

- **WHEN** an active change directory exists under `openspec/changes/<slug>` without `expected-facts.tsv` and the architecture-docs gate runs via the shared static runner, hook or CTest
- **THEN** the gate exits non-zero naming `openspec/changes/<slug>/expected-facts.tsv`

#### Scenario: Valid active change and legacy archive pass

- **WHEN** every active change has a valid `expected-facts.tsv` with `before` equal to computed facts and an archived change has none
- **THEN** the gate passes and reports no active-change error

#### Scenario: Malformed active expected-facts fails with path and error

- **WHEN** an active change's `expected-facts.tsv` has a wrong header, a missing, duplicate or unknown fact, or a non-integer value
- **THEN** the gate fails naming the full change-relative path and row or missing key without writing files

#### Scenario: Active before facts must match computed values

- **WHEN** an active change's `expected-facts.tsv` `before` value differs from the computed fact and the normal architecture-docs gate runs
- **THEN** the gate exits non-zero naming the change path, fact, expected before value and actual value
