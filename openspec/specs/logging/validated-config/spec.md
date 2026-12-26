# logging/validated-config Specification

## Purpose
Pins parse-don't-validate logger configuration: immutable `Validated*Config` values created only through `make_validated_*_config` factories backed by one private invariant unit, validated logger/daemon initializers with compatibility raw overloads, registered logger-config JSON schemas with generated validators/coverage, and guardrail registry v2 (ADR 0113).

## Requirements

### Requirement: Logger configurations are created as immutable validated values

Each public logger config SHALL have a validated immutable counterpart declared in its existing owning logger header (`ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedIceoryx2LoggerConfig`, `ValidatedLogDaemonConfig`) with private fields and read-only accessors, constructible only through `make_validated_*_config(...) -> core::Result<Validated..., ...>` factories; raw config DTOs SHALL remain untrusted construction inputs.

#### Scenario: Validated types are declared in existing owner headers

- **WHEN** the public logging headers are inspected
- **THEN** the four `Validated*Config` types and `make_validated_*_config` declarations live in `file_logger.hpp`, `console_logger.hpp`, `iceoryx2_logger.hpp` and `log_daemon_config.hpp`, with no new public header or header-count change

#### Scenario: Validated types expose no public data members

- **WHEN** the config API registry/gate scans validated types
- **THEN** each validated type has zero public data members, private immutable storage and read-only accessors returning the nested policy/placement/path values

#### Scenario: Factories validate complete configs

- **WHEN** `make_validated_file_logger_config`, `make_validated_console_logger_config`, `make_validated_iceoryx2_logger_config` or `make_validated_log_daemon_config` receives a valid raw config
- **THEN** it returns a `Validated*Config` preserving every field value and nested policy

#### Scenario: Factories reject every invalid config atomically

- **WHEN** a raw config has an overlong/empty path, invalid throttle, custom rotation without period, invalid worker/main thread spec or other existing invariant violation
- **THEN** the factory returns `InvalidArgument` with the existing canonical field reason and produces no validated value

#### Scenario: Validated values are immutable and movable

- **WHEN** code copies or moves a validated config
- **THEN** its value semantics hold, no public setter or mutable field exists, and modifying the source raw DTO does not alter the validated value

### Requirement: Logger invariants have one source and loggers accept validated configs

All logger config invariants SHALL be centralized in one private validation unit used by factories, JSON/config paths and compatibility wrappers; loggers SHALL expose `initialize(const Validated*Config&, ...)` overloads that trust already-validated values, and existing raw-config overloads SHALL delegate through the factory without changing diagnostics or behavior.

#### Scenario: One validation unit defines all invariants

- **WHEN** validation tests scan/execute the logger config validation unit
- **THEN** string/path bounds, throttle, rotation, retention, poll interval and ThreadSpec rules live there once and are shared by all factories and legacy wrappers

#### Scenario: Initializers consume validated configs without revalidation

- **WHEN** `FileLogger`, `ConsoleLogger` or `Iceoryx2Logger` initializes from a `Validated*Config`
- **THEN** the logger uses the validated fields directly, starts the same worker/rotation/retention behavior, and retains capacity/parameter checks where template-specific

#### Scenario: Legacy raw-config initializers delegate safely

- **WHEN** existing callers/tests call `initialize(const FileLoggerConfig&)`, console, iceoryx2 or daemon loaders with raw configs
- **THEN** the overload validates through the shared factory first and reports the same `InvalidArgument`/diagnostic behavior as before

#### Scenario: Settings mapping produces validated configs

- **WHEN** `apply_to(settings, config)` and the `initialize(const Settings&)` overloads run for file/console/iceoryx2 loggers
- **THEN** settings mapping produces the same DTO values, validates through the factory, and initializes with identical defaults, redaction and errors

#### Scenario: LogDaemon validates before startup

- **WHEN** `nexigen-logd` loads JSON or builds `LogDaemonConfig`
- **THEN** it obtains `ValidatedLogDaemonConfig` through the factory before applying the main thread spec, preserving existing errors and behavior

### Requirement: Logger-config JSON dialects are registered and schema-validated

The four logger-config JSON dialects SHALL be registered as `file-logger-config`, `console-logger-config`, `iceoryx2-logger-config` and `log-daemon-config` config schemas (version 1, `schemas/config/`) with golden examples, generated validators, partial profiles, field-coverage emitter/parser/parser-partial rows and conformance probes; legacy `background_cpus`/`bg_cpu_affinity` keys stay accepted.

#### Scenario: Four logger-config schemas are registered

- **WHEN** `quality/json-schemas.tsv` and `schemas/config/` are inspected
- **THEN** the four schema rows exist at version 1 with ADR 0113, schema files, examples and `migration_candidates=0`; catalog count grows 15 to 19 with config 11 to 15

#### Scenario: JSON keys and validation behavior match parsers

- **WHEN** valid/invalid examples and roundtrip tests for all four logger config JSON documents run
- **THEN** existing keys map through the nested policies, canonical placement keys are emitted, legacy placement keys are accepted, malformed fields reject atomically and unknown keys/non-objects follow parser behavior

#### Scenario: Generated descriptors/profiles cover logger configs

- **WHEN** `generate_json_schema_contracts.py --write`, drift gate and enforcement gate run
- **THEN** `src/logging/generated/json_schema_validation.hpp` includes validators/profile functions for the four new schemas, `quality/json-schema-profiles.tsv` has `partial` profiles for all 15 config schemas, and generated outputs stay fresh

#### Scenario: Field coverage covers logger-config properties

- **WHEN** `quality/json-schema-field-coverage.tsv` and probe registry are validated
- **THEN** every property path of the four new config schemas has emitter, parser and parser-partial coverage with valid probes/fixtures

### Requirement: Behavior and compatibility are preserved while raw configs migrate

The change SHALL keep logger output formats, rotation/retention, worker affinity/scheduling, defaults, error codes, diagnostic text, `logging.json` schema and runtime hot paths unchanged while migrating callers to validated configs and updating the config API guardrail for validated types.

#### Scenario: Existing logger behavior and errors stay identical

- **WHEN** logging config/logger/settings/rotation/retention/worker/daemon tests and allocation/latency checks run
- **THEN** valid outputs/affinity/rotation/retention/diagnostics match pre-change behavior and invalid cases report the same field reasons

#### Scenario: In-repo callers migrate to validated configs

- **WHEN** app policies, execution_manager, observe, tools, examples and tests construct logger configs
- **THEN** they either use the factory/validated initialize path or remain on the compatibility raw overload with identical behavior

#### Scenario: Guardrail registry v2 tracks validated types

- **WHEN** the unified `quality/config-api.tsv` (`# config_api 1`) and `cmake/check_config_api.py` register the migrated module `logging` validated rows
- **THEN** all four `Validated*Config` types are registered with zero public data members (`member=-`, role `validated-config`), raw config members stay registered, and the gate rejects public fields on validated types or unregistered new config types

#### Scenario: No runtime or external contract drift

- **WHEN** public-surface, JSON schema compatibility, platform-contract, layering, header-size/closure and schema-field-coverage gates run
- **THEN** public headers stay 577/630, platform contracts 13, `logging.json` schema unchanged, hot paths receive no added validation work, and no new public header/target/CLI/module is added

### Requirement: Rules, traceability and documentation enforce validated construction

The architecture rules, AGENTS pointer, ADR 0113, docs, traceability and generated records SHALL require logger configs to be validated through factories before logger use and document the JSON schema registration, compatibility migration and guardrail update.

#### Scenario: Traceability and scenario map bind the capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `logging/validated-config` is bound to existing/new tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: Rule and ADR record parse-don't-validate construction

- **WHEN** `docs/agents/architecture-rules.md`, AGENTS, ADR 0113, `docs/agents/logging-config-api.md` and new validated-config docs are inspected
- **THEN** immutable validated types/factories, single invariant unit, JSON schema registration, migration/legacy compatibility and review checklist are documented and linked

#### Scenario: Documentation and generated records stay synchronized

- **WHEN** `check_architecture_docs.py`, `check_docs_links.py` and overview artifacts are checked
- **THEN** facts match capabilities 230 -> 231, requirements 1 843 -> 1 848, scenarios 5 562 -> 5 584, ADRs 111 -> 112, archived changes 403 -> 404, and docs/reference links resolve

#### Scenario: Canonical verification passes sequentially

- **WHEN** quality gates, targeted logging/config/schema tests, CI tier, both coverage tiers and the eight-cell matrix run sequentially with `-j 64`
- **THEN** all cells pass with zero failures and only existing named skips, and generated descriptors/coverage/facts remain current
