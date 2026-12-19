# Spec Delta

## MODIFIED Requirements

### Requirement: Realtime viewer tooling is measured

The canonical COM coverage tier (`scripts/validate.sh --tier coverage-com` and the CI `coverage-com` job) SHALL configure `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_COM=ON`, all three `NEXIGEN_BUILD_*VIEW=ON` and all three `*_GUI=OFF`, SHALL run the `coverage` target, SHALL score each viewer as its own module bucket against its declared floor, and SHALL include their headless, transport and command-line contract tests. A viewer GUI layer excluded from scoring SHALL have that exclusion declared with the window requirement as its reason.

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

## ADDED Requirements

### Requirement: Viewer-enabled COM coverage uses its own aggregate scope

Coverage configured with COM and all three headless viewers SHALL select the `com-viewers` aggregate scope and enforce its `coverage.total` row together with the viewer module floors. The non-viewer `-` and `com` aggregate scopes SHALL remain unchanged and enforced in their own configurations. A COM coverage configuration with only a subset of the three viewers SHALL fail configuration and name all three required viewer build options.

#### Scenario: Com-viewers aggregate floor is enforced

- **WHEN** `scripts/validate.sh --tier coverage-com` or the CI `coverage-com` job runs
- **THEN** the coverage target enforces the `coverage.total com-viewers` floor and fails when the viewer-enabled aggregate is below it

#### Scenario: Stock aggregate scopes are preserved

- **WHEN** the non-COM coverage tier or a COM coverage configuration with viewers disabled runs
- **THEN** aggregate enforcement still reads the `-` or `com` row respectively and its denominator excludes viewer sources

#### Scenario: Partial viewer coverage configuration fails clearly

- **WHEN** coverage is configured with COM and fewer than all three headless viewer builds enabled
- **THEN** configuration fails and names `NEXIGEN_BUILD_CANVIEW`, `NEXIGEN_BUILD_LOGVIEW` and `NEXIGEN_BUILD_VIDEOVIEW`
