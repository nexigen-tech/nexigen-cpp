# Spec Delta

## MODIFIED Requirements

### Requirement: Realtime viewer tooling is measured

The canonical COM coverage tier (`scripts/validate.sh --tier coverage-com` and CI
`coverage-com` job) SHALL configure `NEXIGEN_ENABLE_COVERAGE=ON`,
`NEXIGEN_ENABLE_COM=ON`, all three `NEXIGEN_BUILD_*VIEW=ON` and `*_GUI=OFF`, run the
`coverage` target, score each viewer as its own module bucket against its declared
floor, and include headless, transport and command-line contract tests. A viewer GUI
layer excluded from scoring SHALL declare that exclusion with the window requirement as
reason.

#### Scenario: Viewers are scored

- **WHEN** the canonical COM coverage tier runs
- **THEN** each of the three viewers reports its own coverage line against its declared floor

#### Scenario: Viewer tests run

- **WHEN** the canonical COM coverage tier runs
- **THEN** the headless, transport and command-line contract tests of every viewer execute

#### Scenario: Excluded GUI layer is declared

- **WHEN** a viewer GUI layer is excluded from scoring
- **THEN** the exclusion table names it with the window requirement as the reason and the report prints the excluded line count

#### Scenario: A viewer below its floor fails

- **WHEN** a viewer bucket reports less than its declared floor
- **THEN** the coverage target exits non-zero and names the viewer
