# logging/validated-config Specification

## Purpose
Pins parse-don't-validate logger configuration: immutable `Validated*Config` values exposed through nested `Builder`s, validated JSON/settings factories and one private invariant unit, validated-only logger/daemon initializers, registered logger-config JSON schemas with generated validators/coverage, immutable policy/loader snapshots and guardrail registry v3 (ADRs 0113/0120/0121).

## Requirements

### Requirement: Logger configurations are created as immutable validated values

Each public logger config SHALL have an immutable `Validated*Config` counterpart in its owning logger header with private storage, read-only accessors, a nested `Builder` and static validated `from_json`/`to_json`; merged logger settings map through the file/console/iceoryx2 settings factories, while `ValidatedLogDaemonConfig` uses its builder or validated JSON. Raw top-level construction DTOs SHALL be absent without shims (ADR 0120).

#### Scenario: Validated types are declared in existing owner headers

- **WHEN** the public logging headers are inspected
- **THEN** the four `Validated*Config` types live in `file_logger.hpp`, `console_logger.hpp`, `iceoryx2_logger.hpp` and `log_daemon_config.hpp`, the three logger settings factories live in the three logger headers, and no new public header or header-count change is introduced

#### Scenario: Validated types expose no public data members

- **WHEN** the config API registry/gate scans validated types
- **THEN** each validated type has zero public data members, private immutable storage and read-only accessors returning the nested policy/placement/path values

#### Scenario: Factories validate complete configs

- **WHEN** the nested builders, validated JSON factories or settings factories construct a valid logger config
- **THEN** it returns a `Validated*Config` preserving every field value and nested policy

#### Scenario: Factories reject every invalid config atomically

- **WHEN** builder/JSON input has an overlong/empty path, invalid throttle, custom rotation without period, invalid worker/main thread spec or other existing invariant violation
- **THEN** the factory returns `InvalidArgument` with the existing canonical field reason and produces no validated value

#### Scenario: Validated values are immutable and movable

- **WHEN** code copies or moves a validated config
- **THEN** its value semantics hold, no public setter or mutable field exists, and modifying source builder/policy values does not alter the validated value

### Requirement: Logger invariants have one source and loggers accept validated configs

All logger config invariants SHALL be centralized in one private validation unit used by builders, validated JSON and settings factories; loggers SHALL expose only `initialize(const Validated*Config&, ...)` and settings overloads that map to validated values, without raw-config overloads, shims or behavior changes (ADR 0120).

#### Scenario: One validation unit defines all invariants

- **WHEN** validation tests scan/execute the logger config validation unit
- **THEN** string/path bounds, throttle, rotation, retention, poll interval and ThreadSpec rules live there once and are shared by all builders and factories

#### Scenario: Initializers consume validated configs without revalidation

- **WHEN** `FileLogger`, `ConsoleLogger` or `Iceoryx2Logger` initializes from a `Validated*Config`
- **THEN** the logger uses the validated fields directly, starts the same worker/rotation/retention behavior, and retains capacity/parameter checks where template-specific

#### Scenario: Legacy raw-config initializers delegate safely

- **WHEN** manifest/config callers use builder, validated JSON or settings factories instead of removed raw initializers
- **THEN** the shared validation unit reports the same `InvalidArgument`/field diagnostics, raw overloads are absent and no compatibility shim remains

#### Scenario: Settings mapping produces validated configs

- **WHEN** the file/console/iceoryx2 `make_validated_*_config(const Settings&)` helpers and the `initialize(const Settings&)` overloads run
- **THEN** settings mapping returns validated configs directly with identical defaults, redaction, diagnostics and errors, and the retained convenience overloads validate internally before delegating to the validated initializers

#### Scenario: LogDaemon validates before startup

- **WHEN** `nexigen-logd` loads validated JSON or builds via `ValidatedLogDaemonConfig::Builder`/validated JSON parsing
- **THEN** it obtains `ValidatedLogDaemonConfig` before applying the main thread spec, preserving existing errors and behavior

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

The change SHALL keep logger output formats, rotation/retention, worker affinity/scheduling, defaults, error codes, diagnostic text, `logging.json` schema and runtime hot paths unchanged while retiring raw construction APIs and migrating all callers to builders, validated JSON/settings factories and guardrail v2.

#### Scenario: Existing logger behavior and errors stay identical

- **WHEN** logging config/logger/settings/rotation/retention/worker/daemon tests and allocation/latency checks run
- **THEN** valid outputs/affinity/rotation/retention/diagnostics match pre-change behavior and invalid cases report the same field reasons

#### Scenario: In-repo callers migrate to validated configs

- **WHEN** app policies, execution_manager, observe, tools, examples and tests construct logger configs
- **THEN** they use builders, validated JSON/settings factories and validated-only initialize paths with identical behavior

#### Scenario: Guardrail registry v2 tracks validated types

- **WHEN** the unified `quality/config-api.tsv` (`# config_api 3`) and `cmake/check_config_api.py` register module `logging` validated-config/policy/loader/builder rows
- **THEN** all four `Validated*Config` types, immutable policy/loader types and nested builders are registered with zero public data members, old raw member rows are gone, and the gate rejects public fields/builder drift/raw reintroduction or unregistered new config types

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
