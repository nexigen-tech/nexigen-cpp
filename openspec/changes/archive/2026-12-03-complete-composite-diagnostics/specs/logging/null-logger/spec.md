# Spec Delta

## ADDED Requirements

### Requirement: NullLogger exposes empty diagnostic snapshots

`NullLogger` SHALL expose `skipped_records() == 0`, an empty
`flush_diagnostic()` and an empty `startup_diagnostic()`, so it participates in
composite diagnostic folds without special cases.

#### Scenario: All null diagnostics are empty

- **WHEN** `skipped_records()`, `flush_diagnostic()` and
  `startup_diagnostic()` are called on a `NullLogger`
- **THEN** the count is zero and both views are empty

#### Scenario: Null member contributes nothing to a composite

- **WHEN** a `CompositeLogger` contains a `NullLogger`
- **THEN** `NullLogger` contributes zero skips and no diagnostic text to the
  aggregate
