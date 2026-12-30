# Spec Delta

## MODIFIED Requirements

### Requirement: Gate supports module-specific policy rules without forks

`cmake/check_config_api.py` SHALL apply module-specific rule tables (nested policy requirements, forbidden flat fields, removed headers and validated factory naming) per module while sharing one parser/extractor; logging rules SHALL be preserved and new modules SHALL add table entries instead of copying the gate.

#### Scenario: Logging nested-policy rules stay enforced

- **WHEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedComLoggerConfig` or `ValidatedLogDaemonConfig` builders/types are checked
- **THEN** nested policy/placement requirements, forbidden flat duplicate fields, removed raw config types/overloads/shims and removed logging config headers are rejected

#### Scenario: New module rules are data-driven

- **WHEN** a fixture registers a second module with validated-config rows and its own required/forbidden fields
- **THEN** the same gate validates both modules without code duplication and reports per-module counts

#### Scenario: Validated type without factory fails

- **WHEN** a registered `Validated*Config` type lacks static `from_json`/`to_json`, a nested `Builder`/exact builder rows, or exposes a public data member
- **THEN** the gate fails naming module, header and type

#### Scenario: Removed header rule is enforced per module

- **WHEN** a module's removed config header exists again in the tree
- **THEN** the gate fails naming module and header
