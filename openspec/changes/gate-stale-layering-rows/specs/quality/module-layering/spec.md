# Spec Delta

## MODIFIED Requirements

### Requirement: Another module's detail headers are not included

A source file SHALL NOT include `detail/` headers of a module other than its own.
Sources under `tools/` MAY include `detail/` headers of the module their daemon
wraps and SHALL NOT include `detail/` headers of any other module. `core/detail`
includes SHALL be counted against a per-module `core-detail-count` baseline row,
not forbidden outright. Each module SHALL have at most one such row, and a
duplicate row SHALL fail the check.

#### Scenario: A foreign detail include fails the check

- **WHEN** a file under `src/hub/` includes a header under `nexigen/exec/detail/` and the pair is not in the baseline
- **THEN** the layering check exits non-zero and names the file, line and included header

#### Scenario: A daemon may use its own module's detail

- **WHEN** `tools/nexigen-metricsd` includes a header under `nexigen/metrics/detail/`
- **THEN** the check reports no violation

#### Scenario: core detail is baselined

- **WHEN** a file includes a header under `nexigen/core/detail/`
- **THEN** the check counts it against the per-module core-detail row and fails if the count exceeds that row

#### Scenario: A core-detail row with no remaining include fails as stale

- **WHEN** a `core-detail-count` row names a module that no longer includes any `nexigen/core/detail/` header
- **THEN** the check exits non-zero, reports the row as stale and asks for it to be deleted

#### Scenario: A duplicate core-detail row fails

- **WHEN** two `core-detail-count` rows name the same module
- **THEN** the check exits non-zero and names the duplicate row

### Requirement: Existing violations are recorded in a dated, shrink-only baseline

Violations that existed when the gate was introduced SHALL be listed in a tracked
baseline with a deadline and a reason per row. A new violation not in the
baseline SHALL fail the check. A baseline row whose violation no longer exists
SHALL fail the check as stale, and a row past its deadline SHALL fail the check.
A `core-detail-count` row counts as stale when its module no longer includes any
`nexigen/core/detail/` header, so the count rule is symmetric: an include without
a row and a row without an include both fail. Baseline rows SHALL NOT be added
after the gate lands, except to reduce the recorded count.

#### Scenario: A new violation is not covered by the baseline

- **WHEN** a violation appears that has no matching baseline row
- **THEN** the check exits non-zero

#### Scenario: A fixed violation leaves a stale row

- **WHEN** a baseline row names an include that no longer exists in the tree
- **THEN** the check exits non-zero and asks for the row to be deleted

#### Scenario: An expired row fails

- **WHEN** a baseline row's deadline is earlier than the check date
- **THEN** the check exits non-zero and names the row

#### Scenario: The baseline is empty at the end of this change

- **WHEN** the `layering-contracts` change is archived
- **THEN** no baseline row remains for the upward or same-rank rules, and only `core/detail` count rows remain

#### Scenario: The baseline holds no rows

- **WHEN** the `gate-stale-layering-rows` change is archived
- **THEN** `cmake/layering-baseline.tsv` contains only its header line
