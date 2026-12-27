# quality/config-api Specification

## Purpose
Pin public construction-configuration surfaces across nexigen modules through one strict registry and data-driven gate so unregistered fields, flattened policies, stale rows and validated-type violations fail closed.

## Requirements

### Requirement: One strict config API registry covers every module

`quality/config-api.tsv` SHALL be the strict public construction-config registry (`# config_api 3`) with `module`, `header`, `type`, `member`, `role` and `adr` columns covering validated configs, immutable policy/loader types and builder methods across modules; `cmake/check_config_api.py` SHALL validate ownership, roles, ADRs, immutability, builder exactness, old-member-row rejection and raw-config rejection.

#### Scenario: Registry schema and module ownership are validated

- **WHEN** `quality/config-api.tsv` is parsed
- **THEN** every row has a valid module, header under `include/nexigen/<module>/`, type/member identifier, role token and accepted ADR naming `config-api` or `quality/config-api`

#### Scenario: Logging rows migrate without loss

- **WHEN** the old `quality/logging-config-api.tsv` v2 rows are compared with the unified registry
- **THEN** all 24 logging type records (4 validated configs, 5 immutable policy types, 3 immutable loader snapshots and their 12 builders) are present once with 0 raw/old member rows under module `logging`

#### Scenario: Duplicate or stale rows fail

- **WHEN** a row duplicates `(module, type, member)`, names an absent header/type/member, uses an unknown role or has surrounding whitespace
- **THEN** the gate exits non-zero naming the row and problem

#### Scenario: Validated config records enforce immutability

- **WHEN** a row has `member=-` and role `validated-config`
- **THEN** the gate verifies the type has zero public data members, private immutable storage, no public setters, a static validated `from_json`, `to_json`, a nested `Builder` and exact registered builder methods

### Requirement: Gate supports module-specific policy rules without forks

`cmake/check_config_api.py` SHALL apply module-specific rule tables (nested policy requirements, forbidden flat fields, removed headers and validated factory naming) per module while sharing one parser/extractor; logging rules SHALL be preserved and new modules SHALL add table entries instead of copying the gate.

#### Scenario: Logging nested-policy rules stay enforced

- **WHEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedIceoryx2LoggerConfig` or `ValidatedLogDaemonConfig` builders/types are checked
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

### Requirement: Gate, CTest and quality runner migrate without duplicate checks

The old `quality/logging-config-api.tsv`, `cmake/check_logging_config_api.py` and `tests/quality/logging_config_api_gate_test.py` SHALL be replaced by the unified registry/gate/test; `cmake/quality_gate_runner.py`, both Python branches of `tests/CMakeLists.txt`, traceability rows and docs SHALL reference only `check_config_api` and `nexigen_config_api_gate` names.

#### Scenario: Old gate and test are removed cleanly

- **WHEN** repository files and references are inspected
- **THEN** `check_logging_config_api.py`, `logging-config-api.tsv` and its fixture test are absent with no wrapper, and no gate/test references the old names

#### Scenario: Runner and both CMake Python branches register unified gate

- **WHEN** `cmake/quality_gate_runner.py` and `tests/CMakeLists.txt` are inspected
- **THEN** `check_config_api` replaces the old runner entry, and `nexigen_config_api_gate` plus `nexigen_config_api_gate_selftest` exist in both Python branches with skip-return-77 behavior

#### Scenario: Fixture test covers migrated and new failure modes

- **WHEN** `tests/quality/config_api_gate_test.py` runs on fixture trees
- **THEN** it covers valid logging migration, extra/missing/renamed member, flattened duplicate, old header, malformed ADR, validated type with public member/missing factory and a second module rule table

#### Scenario: Logging traceability stays green after rename

- **WHEN** `check_traceability.py` and `check_ratchet.py` run
- **THEN** the `logging/config-api` row references the new gate/test ids, all test ids exist and floors pass

### Requirement: Rules, ADR, docs and facts record the unified guardrail

Rule 7.9, AGENTS, `docs/agents/config-api.md`, updated logging config-API docs, ADR 0114, quality-gates, traceability/risk rows, scenario map and generated records SHALL describe the unified registry/gate and future module extension workflow.

#### Scenario: Traceability and scenario map bind the capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/config-api` is bound to existing tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: Rule and docs describe module rule-table workflow

- **WHEN** `docs/agents/architecture-rules.md`, AGENTS, ADR 0114 and `docs/agents/config-api.md` are inspected
- **THEN** registry schema, module rule tables, validated-type checks, migration from logging names and review checklist are documented and linked

#### Scenario: Facts and archived records stay synchronized

- **WHEN** `check_architecture_docs.py` and `check_change_facts` on the archived change run
- **THEN** current facts match capabilities 238, requirements 1 881, scenarios 5 716, ADRs 119, archived changes 411 and unchanged header/source/CLI facts

#### Scenario: Canonical verification passes sequentially

- **WHEN** quality gates, gate fixture tests, CI tier, both coverage tiers and the canonical full eight-cell matrix run sequentially with `-j 64`
- **THEN** all steps pass with zero failures and only existing named skips
