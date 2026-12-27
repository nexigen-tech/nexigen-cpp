# chrono/config-api Specification

## Purpose
Defines immutable validated chrono construction configs, centralized invariants, validated provider/publisher/chronod consumption, two registered chrono JSON schema dialects and the unified config guardrail for chrono.

## Requirements

### Requirement: Chrono construction configs become immutable validated values

`chrono` construction SHALL expose only immutable `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig` values in existing `provider_config.hpp`/`time_base_daemon_config.hpp`. The removed raw `ProviderConfig`/`TimeBaseDaemonConfig` DTOs SHALL NOT return (ADR 0120).

#### Scenario: Validated chrono types live in existing headers

- **WHEN** chrono public headers are inspected
- **THEN** `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig` plus their factories are declared in existing headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the unified config API gate scans validated chrono types
- **THEN** each has zero public data members, no setters, private storage/ctor and read-only accessors

#### Scenario: Valid factories preserve values

- **WHEN** builders, validated JSON or settings factories construct valid provider/daemon configs
- **THEN** returned validated values preserve every field, nested hardware domain and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** builder/JSON input violates interval/threshold/thread/domain/name/spool rules
- **THEN** the factory returns `InvalidArgument` with the corresponding field reason and no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated chrono config is copied/moved and source builder/policy values are mutated
- **THEN** the validated value stays unchanged with no public mutation API

### Requirement: Chrono invariants are centralized without behavior drift

A private `src/chrono/chrono_config_validation.hpp` SHALL centralize provider (worker ThreadSpec, interval/kind) and time-base daemon (publish interval, holdover, time-sync thresholds, spool budget, main/bg ThreadSpec, hardware domain names) invariants extracted from existing provider/worker/daemon loader checks, preserving `load_validated_time_base_daemon_config` error codes and accepted JSON dialect behavior.

#### Scenario: Provider validation is explicit

- **WHEN** provider configs with invalid worker thread or interval/kind constraints are validated through factory/legacy paths
- **THEN** the shared unit rejects them consistently with existing worker/provider behavior and valid defaults remain accepted

#### Scenario: Daemon validation matches existing loader

- **WHEN** daemon JSON documents with invalid publish interval/holdover/time-sync/spool budget/thread specs/domain names are loaded
- **THEN** validated JSON parsing, builders and `load_validated_time_base_daemon_config` reject them with the same error codes/unchanged output semantics

#### Scenario: Hardware domains are validated with their parent

- **WHEN** daemon configs contain hardware domains with empty names or invalid fields
- **THEN** factory/daemon validation rejects consistently while preserving serialized JSON fields and valid domain declarations

#### Scenario: Existing behavior and diagnostics stay pinned

- **WHEN** chrono provider/daemon/settings/host-clock tests run
- **THEN** defaults, output behavior, error codes and `to_string` diagnostics remain unchanged

### Requirement: Chrono providers and daemon consume validated configs

`chrono::Provider`, `TimeBasePublisher`, `ChronoWorker` and `nexigen-chronod` SHALL accept/use only validated configs built through nested builders, validated JSON and validated settings factories; raw overloads are removed (ADR 0120).

#### Scenario: Provider accepts validated config

- **WHEN** `chrono::Provider` is constructed from `ValidatedProviderConfig`
- **THEN** it uses accessors without re-running config invariants and preserves worker/snapshot behavior

#### Scenario: Raw provider overload delegates

- **WHEN** callers attempt raw construction or use validated builder/factory construction
- **THEN** raw construction is unavailable and builder/factory invalid inputs report the same field tokens/defaults

#### Scenario: Chronod loads validated daemon config

- **WHEN** `nexigen-chronod` loads its config file
- **THEN** it obtains `ValidatedTimeBaseDaemonConfig` before applying main/bg thread specs, telemetry, history and memory locking; missing/malformed/invalid file errors are unchanged

#### Scenario: Settings mapping stays compatible

- **WHEN** `load_chrono_settings`/`make_validated_provider_config(settings)` run
- **THEN** mapped interval/worker_thread/kind fields and diagnostics match pre-change results and return validated configs directly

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

Chrono configs SHALL be registered in `quality/config-api.tsv` (`# config_api 3`) with validated-config/builder/immutable `HardwareDomainConfig` policy/immutable loader rows and module rules, with traceability, ADRs 0117/0120/0121, docs and facts updated.

#### Scenario: Guardrail covers chrono raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** two validated types/builders, immutable `HardwareDomainConfig` policy and immutable loader snapshot rows with nested builders are registered, raw/old member rows are absent, and zero-public-field/factory/raw-rejection checks pass while logging/metrics/tracing rows remain valid

#### Scenario: Traceability and scenario map bind chrono capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `chrono/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close chrono wave

- **WHEN** ADR 0117, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** validated types/factories, centralized invariants, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
