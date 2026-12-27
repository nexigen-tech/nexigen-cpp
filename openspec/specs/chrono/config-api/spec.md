# chrono/config-api Specification

## Purpose
Defines immutable validated chrono construction configs, centralized invariants, validated provider/publisher/chronod consumption, two registered chrono JSON schema dialects and the unified config guardrail for chrono.

## Requirements

### Requirement: Chrono construction configs become immutable validated values

`chrono::ProviderConfig` and `chrono::TimeBaseDaemonConfig` SHALL have immutable `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig` counterparts in their existing owning headers (`provider_config.hpp`, `time_base_daemon_config.hpp`) with private storage/read-only accessors and `make_validated_*_config` factories returning `core::Result`, without new public headers.

#### Scenario: Validated chrono types live in existing headers

- **WHEN** chrono public headers are inspected
- **THEN** `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig` plus their factories are declared in existing headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the unified config API gate scans validated chrono types
- **THEN** each has zero public data members, no setters, private storage/ctor and read-only accessors

#### Scenario: Valid factories preserve values

- **WHEN** factories receive valid provider or daemon configs
- **THEN** returned validated values preserve every field, nested hardware domain and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** a raw chrono config violates interval/threshold/thread/domain/name/spool rules
- **THEN** the factory returns `InvalidArgument` with the corresponding field reason and no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated chrono config is copied/moved and the source raw DTO is mutated
- **THEN** the validated value stays unchanged with no public mutation API

### Requirement: Chrono invariants are centralized without behavior drift

A private `src/chrono/chrono_config_validation.hpp` SHALL centralize provider (worker ThreadSpec, interval/kind) and time-base daemon (publish interval, holdover, time-sync thresholds, spool budget, main/bg ThreadSpec, hardware domain names) invariants extracted from existing provider/worker/daemon loader checks, preserving current `load_time_base_daemon_config` error codes and acceptance behavior.

#### Scenario: Provider validation is explicit

- **WHEN** provider configs with invalid worker thread or interval/kind constraints are validated through factory/legacy paths
- **THEN** the shared unit rejects them consistently with existing worker/provider behavior and valid defaults remain accepted

#### Scenario: Daemon validation matches existing loader

- **WHEN** `TimeBaseDaemonConfig` documents with invalid publish interval/holdover/time-sync/spool budget/thread specs/domain names are loaded
- **THEN** `load_time_base_daemon_config`, legacy parser and factory reject them with the same error codes/unchanged output semantics

#### Scenario: Hardware domains are validated with their parent

- **WHEN** daemon configs contain hardware domains with empty names or invalid fields
- **THEN** factory/daemon validation rejects consistently while preserving serialized JSON fields and valid domain declarations

#### Scenario: Existing behavior and diagnostics stay pinned

- **WHEN** chrono provider/daemon/settings/host-clock tests run
- **THEN** defaults, output behavior, error codes and `to_string` diagnostics remain unchanged

### Requirement: Chrono providers and daemon consume validated configs

`chrono::Provider` and `nexigen-chronod` SHALL accept/use validated configs while raw-config overloads, `apply_to`/settings mapping and daemon loader compatibility delegate through the factories consistently.

#### Scenario: Provider accepts validated config

- **WHEN** `chrono::Provider` is constructed from `ValidatedProviderConfig`
- **THEN** it uses accessors without re-running config invariants and preserves worker/snapshot behavior

#### Scenario: Raw provider overload delegates

- **WHEN** existing callers construct `Provider` from `ProviderConfig`
- **THEN** the overload validates through the factory first and preserves existing behavior/defaults

#### Scenario: Chronod loads validated daemon config

- **WHEN** `nexigen-chronod` loads its config file
- **THEN** it obtains `ValidatedTimeBaseDaemonConfig` before applying main/bg thread specs, telemetry, history and memory locking; missing/malformed/invalid file errors are unchanged

#### Scenario: Settings mapping stays compatible

- **WHEN** `load_chrono_settings`/`apply_to(settings, ProviderConfig&)` run
- **THEN** mapped interval/worker_thread/kind fields and diagnostics match pre-change results and can be validated through factory unchanged

### Requirement: Chrono external config JSON dialects are registered and covered

The standalone provider and time-base daemon config JSON dialects SHALL be registered as `chrono-provider-config` and `time-base-daemon-config` config schemas with examples, partial profiles, generated validators, field coverage and conformance coverage; existing `chrono-config` settings schema stays unchanged.

#### Scenario: Two chrono schemas are registered

- **WHEN** `quality/json-schemas.tsv` is inspected
- **THEN** the two schema rows exist at version 1 under `schemas/config/` with ADR 0117, valid/invalid examples (including legacy provider placement key) and `migration_candidates=0`

#### Scenario: Generated validators and profiles cover chrono schemas

- **WHEN** generator/drift/enforcement gates run
- **THEN** `src/chrono/generated/json_schema_validation.hpp` includes validators/profile functions for the two schemas, profiles include partial rows for all config schemas, and parser paths consume generated validation results

#### Scenario: Field coverage includes emitter/parser/partial paths

- **WHEN** field-coverage gate and conformance tests run
- **THEN** every property path of both schemas has emitter, parser and parser-partial rows/probes/fixtures

#### Scenario: Existing chrono JSON contract is unchanged

- **WHEN** `chrono-config` compatibility and chrono settings tests run
- **THEN** `chrono.json` schema/keys/defaults and existing payload behavior are unchanged

### Requirement: Chrono rows, traceability and docs join the unified guardrail

Chrono configs SHALL add raw (including nested hardware domains) and validated rows/module rules to unified `quality/config-api.tsv`/`check_config_api.py` (from `config-api-guardrail`), with traceability, ADR 0117, docs and facts updated.

#### Scenario: Guardrail covers chrono raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** `ProviderConfig`, `TimeBaseDaemonConfig`, `HardwareDomainConfig` raw members and two validated types are registered with zero-public-field/factory checks while logging/metrics/tracing rows remain valid

#### Scenario: Traceability and scenario map bind chrono capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `chrono/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close chrono wave

- **WHEN** ADR 0117, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** validated types/factories, centralized invariants, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
