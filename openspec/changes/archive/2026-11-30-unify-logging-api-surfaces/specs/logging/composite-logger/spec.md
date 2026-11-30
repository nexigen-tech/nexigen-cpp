# Spec Delta

## ADDED Requirements

### Requirement: Composite exposes aggregated diagnostics

`CompositeLogger<Loggers...>` SHALL aggregate `dropped()` and `pending()` over
all members when every member provides the snapshot; the empty composite and
`NullLogger` return zero. A member without the snapshot keeps the rest of the
logger surface but makes that aggregate method unavailable at compile time.
`DroppedStats` SHALL support additive accumulation.

#### Scenario: Drops sum across members

- **WHEN** a composite with two members reports different non-zero drops and a
  caller reads `composite.dropped()`
- **THEN** each `DroppedStats` field is the sum of the members' fields and
  `total()` is the sum of the member totals

#### Scenario: Pending records sum across members

- **WHEN** two members have different pending record counts
- **THEN** `composite.pending()` returns their sum

#### Scenario: Empty and Null composites report zero

- **WHEN** `CompositeLogger<>` or `CompositeLogger<NullLogger>` is queried
- **THEN** `dropped()` is all zeros and `pending()` is zero

#### Scenario: Members without snapshots are rejected at compile time

- **WHEN** a composite member does not provide `dropped()` or `pending()`
- **THEN** calling the corresponding composite method is a compile-time error,
  while the rest of the logger surface remains usable
