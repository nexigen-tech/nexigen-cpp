# Spec Delta

## ADDED Requirements

### Requirement: Expected change facts are checked against computed facts

`cmake/check_architecture_docs.py --check-change-facts <dir>` SHALL read the
change's `expected-facts.tsv` (`# fact<TAB>before<TAB>after`, one non-negative
integer row per canonical fact) and compare it with computed facts. Active
changes (`openspec/changes/<slug>`) SHALL match `before`; archived changes
(`openspec/changes/archive/<date>-<slug>`) SHALL match `after`. Missing or
malformed data SHALL exit 2 naming the path/row; mismatches SHALL exit 1 naming
the fact, expected and actual values.

#### Scenario: Active change baseline matches

- **WHEN** the helper runs on an active change whose `before` values equal the computed facts
- **THEN** it exits 0, reports the expected `after` values and modifies no file

#### Scenario: Active baseline mismatch fails

- **WHEN** an active change's `before` value differs from the computed fact
- **THEN** it exits 1 naming the fact, expected `before` value and actual value

#### Scenario: Archived change after values match

- **WHEN** the helper runs on an archived change whose `after` values equal the computed facts
- **THEN** it exits 0 with an archived match summary

#### Scenario: Missing or malformed expected-facts fails closed

- **WHEN** `expected-facts.tsv` is absent, has a wrong header, misses or duplicates a fact, or contains a non-integer value
- **THEN** it exits 2 naming the path and row or missing key without modifying tracked files

### Requirement: Archived fact mismatches require a valid amendment

When an archived change's computed facts differ from `after`, the helper SHALL
pass only if `amendment.md` exists, contains `Date:` and `Status:` lines, names
every mismatched fact and its actual value, and is referenced from at least one
of `proposal.md`, `design.md` or `tasks.md`. Otherwise it SHALL exit 1 naming
each missing or invalid amendment condition.

#### Scenario: Valid amendment accepts archived mismatch

- **WHEN** an archived change mismatches and `amendment.md` has `Date:`/`Status:`, names each mismatched fact and actual value, and is referenced from the change artifacts
- **THEN** the helper exits 0 reporting the mismatched facts as amended

#### Scenario: Missing or incomplete amendment fails

- **WHEN** an archived change mismatches and `amendment.md` is missing, lacks `Date:`/`Status:`, or omits a mismatched fact or actual value
- **THEN** the helper exits 1 naming the amendment problem instead of accepting the drift

#### Scenario: Unreferenced amendment fails

- **WHEN** an archived change mismatches and a complete `amendment.md` is not referenced by any of `proposal.md`, `design.md` or `tasks.md`
- **THEN** the helper exits 1 requiring a reference to `amendment.md` in the archived artifacts
