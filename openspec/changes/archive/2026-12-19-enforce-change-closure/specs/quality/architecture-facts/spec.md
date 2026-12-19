# Spec Delta

## MODIFIED Requirements

### Requirement: Archived fact mismatches require a valid amendment

When an archived change's computed facts differ from `after`, the helper SHALL
pass only if `amendment.md` exists, contains `Date:` and `Status:` lines, names
every mismatched fact and its actual value, and is referenced by an exact
`amendment.md` filename/path token in at least one of `proposal.md`,
`design.md` or `tasks.md`. Otherwise it SHALL exit 1 naming each missing or
invalid amendment condition.

#### Scenario: Valid amendment accepts archived mismatch

- **WHEN** an archived change mismatches and `amendment.md` has `Date:`/`Status:`, names each mismatched fact and actual value, and is referenced by an exact `amendment.md` filename or path in the change artifacts
- **THEN** the helper exits 0 reporting the mismatched facts as amended

#### Scenario: Missing or incomplete amendment fails

- **WHEN** an archived change mismatches and `amendment.md` is missing, lacks `Date:`/`Status:`, or omits a mismatched fact or actual value
- **THEN** the helper exits 1 naming the amendment problem instead of accepting the drift

#### Scenario: Unreferenced amendment fails

- **WHEN** an archived change mismatches and a complete `amendment.md` is not referenced by any of `proposal.md`, `design.md` or `tasks.md`
- **THEN** the helper exits 1 requiring a reference to `amendment.md` in the archived artifacts

#### Scenario: Substring reference does not count

- **WHEN** an archived change mismatches and the only reference is a longer name such as `old-amendment.md` or `amendment.md.bak`
- **THEN** the helper exits 1 requiring an exact `amendment.md` filename or path reference

## ADDED Requirements

### Requirement: Active changes require expected-facts.tsv in static gates

The normal architecture-docs check invoked by `scripts/run-quality-gates.sh`,
the git hooks, CTest and `scripts/validate.sh` SHALL require every active change
directory under `openspec/changes/<slug>` to contain a valid `expected-facts.tsv`
(`# fact<TAB>before<TAB>after`, all canonical facts). Missing or malformed files
SHALL fail the gate naming the full change-relative path and error; archived
changes without the file SHALL remain accepted.

#### Scenario: Active change without expected-facts fails the static gate

- **WHEN** an active change directory exists under `openspec/changes/<slug>` without `expected-facts.tsv` and the architecture-docs gate runs via the shared static runner, hook or CTest
- **THEN** the gate exits non-zero naming `openspec/changes/<slug>/expected-facts.tsv`

#### Scenario: Valid active change and legacy archive pass

- **WHEN** every active change has a valid `expected-facts.tsv` and an archived change has none
- **THEN** the gate passes and reports no active-change error

#### Scenario: Malformed active expected-facts fails with path and error

- **WHEN** an active change's `expected-facts.tsv` has a wrong header, a missing, duplicate or unknown fact, or a non-integer value
- **THEN** the gate fails naming the full change-relative path and row or missing key without writing files
