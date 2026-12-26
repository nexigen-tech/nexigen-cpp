# quality/json-schema-contracts Specification

## Purpose
Versioned external JSON schema contracts for observe HTTP/SSE/snapshot/UI/config, suite manifest, metrics-bridge section and generated logging/metrics/tracing/recorder configs, with golden examples, structural compatibility gate and platform-contract synchronization (ADR 0107).

## Requirements

### Requirement: External JSON contracts use one versioned schema catalog

`quality/json-schemas.tsv` SHALL be the strict versioned catalog (`# schemas_version 1`) of external JSON contracts with schema id, owner, version, schema file under `schemas/`, kind, consumers, status and ADR, validated by `cmake/check_json_schema_compatibility.py` and synchronized with the `json-schema-catalog` platform contract.

#### Scenario: Catalog schema and uniqueness are validated

- **WHEN** `quality/json-schemas.tsv` is parsed
- **THEN** every row has a unique id, existing owner, positive version, existing `schemas/*.schema.json` path, valid kind, non-empty unique consumers, status `stable|experimental` and accepted ADR naming the schema and `json-schema-contracts`

#### Scenario: Schema files carry valid version metadata

- **WHEN** a registered schema file is inspected
- **THEN** it parses as JSON, declares draft 2020-12 `$schema`, stable `$id`, `type: object`, and `x-nexigen-schema` equal to `<schema>@<version>` with only local `#/...` references

#### Scenario: Golden examples validate against schemas

- **WHEN** the gate validates `schemas/examples/<schema>/valid/*.json` and `invalid/*.json`
- **THEN** every valid example passes the supported schema subset and every invalid example fails with the expected path

#### Scenario: Malformed or unknown catalog rows fail

- **WHEN** a row has an unknown kind/status, missing owner/file/ADR, duplicate id or schema-file id/version drift
- **THEN** the gate exits non-zero naming the row and problem

#### Scenario: Platform contract row stays synchronized

- **WHEN** `schemas_version`, source or marker differ from the `json-schema-catalog` row in `quality/platform-contracts.tsv` (`json-schema-catalog`, ADR 0107)
- **THEN** the gate exits non-zero naming both values and the platform-contract row

### Requirement: Breaking JSON schema changes require a version bump and ADR

The compatibility gate SHALL compare each schema and catalog row against the baseline (git ref or explicit baseline): removal or breaking structural change requires a higher schema version and a new ADR naming the schema and `json-schema-contracts`, additive optional changes pass at the same version, and unchanged rows pass.

#### Scenario: Removing or renaming a property requires version bump

- **WHEN** a stable schema removes or renames a property, endpoint or event, or changes a property type
- **THEN** the gate rejects it unless the catalog version increased above baseline and a different accepted ADR names the schema

#### Scenario: Required, enum or constraint tightening requires version bump

- **WHEN** a schema adds a required property, removes an enum value, changes `const`, narrows a union, switches `additionalProperties` to false or tightens numeric/length bounds
- **THEN** the gate rejects it without a higher version and new ADR naming the schema

#### Scenario: Additive optional change passes at same version

- **WHEN** a schema only adds an optional property, relaxes a constraint or edits a description
- **THEN** the gate accepts the change at the same version and reports it as compatible

#### Scenario: Version decrease or removal is rejected

- **WHEN** a schema version decreases or a baseline schema disappears from the catalog
- **THEN** the gate exits non-zero naming the schema and both versions or the removal

#### Scenario: New schema and unchanged baseline pass

- **WHEN** a new schema row has valid metadata, schema file, examples and a new ADR
- **THEN** the gate accepts it and reports the schema count and kinds

### Requirement: Observe external JSON and SSE contracts are registered

The initial catalog SHALL register `observe-http-api`, `observe-sse-events`, `observe-host-snapshot`, `observe-ui-preferences` and `observe-config` with JSON Schema files and golden examples matching current observe emitters, SSE events, snapshot JSON, localStorage profile (`nexigen.observe.ui.v1`) and strict config parser.

#### Scenario: Observe API envelope and routes match schema

- **WHEN** `nexigen_observe_http_tests` emit health/overview/observe-log/error envelopes
- **THEN** golden documents validate against `observe-http-api` and include `schema_version`, `generated_mono_ns`, `time_base` and route payload fields

#### Scenario: SSE events match schema

- **WHEN** observe stream fixtures emit `entity_delta`, `metric_batch`, `log_batch`, `event`, `app_phase`, `observe_log`, `gap` and `resync_required`
- **THEN** each event payload validates against `observe-sse-events` and gap/resync records carry bounded fields

#### Scenario: Host snapshot JSON matches schema

- **WHEN** `nexigen_observe_host_tests` serialize the full and partial host snapshots
- **THEN** their JSON validates against `observe-host-snapshot`, including `sources`, `warnings`, `cpu`, `interrupts`, `sensors` and `inventory`

#### Scenario: UI preferences schema guards local profile

- **WHEN** `nexigen_observe_ui_static_test` reads or writes the `nexigen.observe.ui.v1` profile
- **THEN** valid preference examples validate and examples containing token or credential keys are rejected

#### Scenario: Observe config schema matches strict parser

- **WHEN** `nexigen_observe_model_tests` load valid and hostile `ObserveConfig` documents
- **THEN** valid examples validate against `observe-config` and unknown key, wrong type or out-of-range examples are rejected

### Requirement: Config and manifest JSON contracts are registered

The initial catalog SHALL register `metrics-bridge-config`, `suite-manifest`, `logging-config`, `metrics-config`, `tracing-config` and `recorder-config` schemas matching current `to_json`/`from_json` emitters and parsers, while preserving existing metric/config payloads and contracts.

#### Scenario: Suite manifest schema matches emitted documents

- **WHEN** exec tests emit and parse the canonical `suite.json` fixture
- **THEN** the document validates against `suite-manifest` and includes version, suite/apps, recorder and optional metrics_bridge sections

#### Scenario: Instance settings schemas match generated files

- **WHEN** exec/application settings snapshots are written as `logging.json`, `metrics.json` and `tracing.json`
- **THEN** each generated document validates against its registered schema and preserves current nested sink shapes

#### Scenario: Recorder and existing bridge config stay compatible

- **WHEN** `recd.json` and `metrics_bridge.json` fixtures are validated
- **THEN** they validate against `recorder-config` and `metrics-bridge-config` without changing the existing `metrics-bridge-config` platform-contract row or emitted documents

#### Scenario: Config schemas reject unknown keys where parsers do

- **WHEN** invalid examples add unknown keys, wrong types or out-of-range values to strict config schemas
- **THEN** schema validation rejects them consistently with the corresponding strict JSON parsers

### Requirement: Gate, examples, traceability and docs bind the catalog

The schema gate and fixture tests SHALL be integrated into the quality-gate runner, CTest and traceability, examples SHALL live under `schemas/examples/`, and ADR 0107, `docs/agents/json-schemas.md`, rule 8.7, `platform-contracts` docs, CHANGELOG and facts/amendments SHALL record the policy.

#### Scenario: Gate fixture tests cover failure modes

- **WHEN** `tests/quality/json_schema_compatibility_gate_test.py` runs on fixture trees
- **THEN** it covers malformed rows, schema metadata drift, valid/invalid examples, breaking changes with and without version/ADR, additive changes, removal, version decrease and platform-contract mismatch

#### Scenario: Gate runs in quality-gate runner and CTest

- **WHEN** the quality-gate runner and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_json_schema_compatibility` is registered, and `nexigen_json_schema_compatibility_gate` and `nexigen_json_schema_compatibility_gate_selftest` exist with skip-return-77 behavior

#### Scenario: Traceability and scenario map reflect the capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/json-schema-contracts` is bound to existing tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and documentation record the schema policy

- **WHEN** ADR 0107, `docs/agents/json-schemas.md`, rule 8.7, AGENTS, `docs/agents/platform-contracts.md`, architecture docs, `docs/observe.md` and CHANGELOG are inspected
- **THEN** the catalog schema, compatibility rules, initial schemas, migration workflow and review checklist are documented and linked
