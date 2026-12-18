# Spec Delta

## ADDED Requirements

### Requirement: Definitions-support headers are declared in one registry

`cmake/definitions-support.tsv` SHALL be the single declaration of installed `detail/` exceptions and allowed cross-module `detail/` includes. Rows SHALL name header, `both`/`com_only` COM mode, owner, ADR and reason; CMake install, layering gate, install-surface test and packaging smoke SHALL consume the registry instead of hardcoded lists. Invalid or missing rows SHALL fail, and installed detail files SHALL equal the allowed rows for the COM mode.

#### Scenario: One registry drives all consumers

- **WHEN** the install rules, layering gate, install-surface test and packaging smoke check definitions support
- **THEN** they all read `cmake/definitions-support.tsv` and no active tool keeps a second hardcoded support-header list

#### Scenario: Invalid registry fails fast

- **WHEN** the manifest is missing, malformed, has a duplicate row, an unknown `com_mode`, a missing header file, an owner mismatch or a missing ADR reference
- **THEN** the definitions-support gate and/or CMake configure/package checks fail and name the offending row or field

#### Scenario: Installed set follows the COM mode

- **WHEN** the package is installed COM-free or with COM enabled
- **THEN** exactly the `both` rows are installed in COM-free and all `both` plus `com_only` rows in COM, and any extra, missing or disallowed detail file fails the install checks
