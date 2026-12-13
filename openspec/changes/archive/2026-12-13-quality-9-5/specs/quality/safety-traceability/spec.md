# Spec Delta

## MODIFIED Requirements

### Requirement: Traceability matrix

`docs/safety/traceability.md` SHALL contain exactly one row per catalog
requirement, and each row SHALL state a status, at least one owning OpenSpec
capability path, and evidence. A `supported` or `partial` row SHALL name existing
capability specs and at least one existing evidence path; a `partial` row SHALL
also state its limitation. The table SHALL have eight fixed columns: identifier,
summary, status, capabilities, evidence, note, owner, target date.

#### Scenario: Supported row is evidence-backed

- **WHEN** a requirement is marked `supported`
- **THEN** its row names at least one existing capability spec and at least one existing evidence path

#### Scenario: Partial row states its limitation

- **WHEN** a requirement is marked `partial`
- **THEN** its row names the gap that keeps it from being `supported`

#### Scenario: Missing row fails the gate

- **WHEN** a catalog requirement has no matrix row
- **THEN** the traceability gate exits non-zero and names the missing identifier

#### Scenario: Unknown identifier fails the gate

- **WHEN** the matrix contains an identifier that is absent from the catalog
- **THEN** the traceability gate exits non-zero and names the unknown identifier

#### Scenario: Dangling paths fail the gate

- **WHEN** a row references a capability spec or evidence path that does not exist
- **THEN** the traceability gate exits non-zero and names the missing path

#### Scenario: Unexpected column set fails the gate

- **WHEN** the matrix header names a different set or order of columns
- **THEN** the traceability gate exits non-zero and names the missing or extra column

## ADDED Requirements

### Requirement: Unclosed rows carry an owner and a target date

Every `partial` and `not-implemented` row SHALL name an owner and an ISO target
date, or SHALL instead record an accepted deviation that replaces the row. A
target date in the past without a reclassification SHALL fail the gate, so an
unclosed gap cannot stay unclosed silently.

#### Scenario: Partial row without an owner fails

- **WHEN** a `partial` row has an empty owner or an empty target date
- **THEN** the traceability gate exits non-zero and names the requirement and the missing field

#### Scenario: Unclosed gap without an owner fails

- **WHEN** a `not-implemented` row has an empty owner or an empty target date
- **THEN** the traceability gate exits non-zero and names the requirement and the missing field

#### Scenario: An expired target date fails

- **WHEN** a row's target date is earlier than the current date and the row is still `partial` or `not-implemented`
- **THEN** the traceability gate exits non-zero, names the requirement, its owner and the expired date

#### Scenario: Accepted deviation replaces the row

- **WHEN** a row records an accepted deviation with a recorded decision
- **THEN** the owner and target-date requirement does not apply and the gate accepts the row

#### Scenario: A dated row that is still open passes

- **WHEN** an open row names an owner and a target date that has not passed
- **THEN** the gate accepts the row and reports the remaining open rows per status
