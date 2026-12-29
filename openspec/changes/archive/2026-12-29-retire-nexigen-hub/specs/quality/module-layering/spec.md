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

- **WHEN** a file under `src/exec/` includes a header under `nexigen/metrics/detail/` and the pair is not in the baseline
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
