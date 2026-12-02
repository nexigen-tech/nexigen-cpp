# Spec Delta

## ADDED Requirements

### Requirement: Composite aggregates diagnostic snapshots

`CompositeLogger<Loggers...>` SHALL aggregate `skipped_records()` as the sum of
its members and expose `flush_diagnostic()`/`startup_diagnostic()` as the first
non-empty member value in pack order, when every member provides the
corresponding snapshot. The empty composite and `NullLogger` return zero or
empty. A member without a snapshot makes only that aggregate method unavailable
at compile time.

#### Scenario: Skip counts sum across members

- **WHEN** two members report different cumulative skipped-record counts
- **THEN** `composite.skipped_records()` returns their sum

#### Scenario: Diagnostics use the first non-empty member

- **WHEN** the first member's flush or startup diagnostic is empty and the second
  member's is non-empty
- **THEN** the composite returns the second member's text, and the first
  non-empty value wins when several are set

#### Scenario: Empty and Null composites report zero and empty

- **WHEN** `CompositeLogger<>` or `CompositeLogger<NullLogger>` is queried
- **THEN** `skipped_records()` is zero and both diagnostics are empty

#### Scenario: Missing snapshots reject only the aggregate

- **WHEN** a member does not provide `skipped_records()`, `flush_diagnostic()` or
  `startup_diagnostic()`
- **THEN** the corresponding composite method is a compile-time error while the
  rest of the logger surface remains usable
