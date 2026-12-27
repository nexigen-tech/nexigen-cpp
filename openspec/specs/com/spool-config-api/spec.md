# com/spool-config-api Specification

## Purpose
Defines the immutable validated COM spool construction config, centralized path/budget/worker invariants, validated `TelemetrySpool::open` and caller integration, the registered `telemetry-spool-config` structural JSON schema and the unified config guardrail for spool types.

## Requirements

### Requirement: ValidatedTelemetrySpoolConfig is an immutable validated value

`com` spool construction SHALL expose only immutable `ValidatedTelemetrySpoolConfig` in existing `telemetry_spool_config.hpp` with private storage/read-only accessors, nested `Builder`, and static validated `from_json`/`to_json`; the raw `TelemetrySpoolConfig` DTO and its factory/overloads SHALL NOT return (ADR 0120).

#### Scenario: Validated spool type lives in existing header

- **WHEN** `include/nexigen/com/telemetry_spool_config.hpp` is inspected
- **THEN** `ValidatedTelemetrySpoolConfig` and its nested `Builder`/validated `from_json` are declared there, public headers stay 577 and no new header is added

#### Scenario: Validated spool type exposes no public data fields

- **WHEN** the unified config API gate scans validated spool type
- **THEN** it has zero public data members, private storage/ctor, no setters and read-only accessors preserving path/max_bytes/worker_thread values

#### Scenario: Valid factory preserves values

- **WHEN** a builder, validated JSON or settings factory constructs a valid spool config
- **THEN** returned `ValidatedTelemetrySpoolConfig` preserves all fields and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** builder/JSON input has empty path, `max_bytes` below the minimum spool size or invalid `worker_thread`
- **THEN** factory/builder returns `InvalidArgument` with canonical field token/error and no partial validated value

### Requirement: Spool invariants are centralized and JSON behavior is preserved

A single private validation unit SHALL define path non-empty, `max_bytes >= 128` and `worker_thread.validate()` rules used by builder, validated JSON factory and callers, while `to_json(const ValidatedTelemetrySpoolConfig&)`/static validated `from_json` preserve the registered dialect, unknown-key and atomic rejection behavior.

#### Scenario: `validate()` and factory share one rule set

- **WHEN** valid, empty-path, undersized-budget and invalid-thread specs are checked through builder and factory
- **THEN** both accept/reject identically with the same `ErrorCode`/field precedence

#### Scenario: JSON dialect stays compatible

- **WHEN** validated configs round-trip through `to_json`/static `from_json`, receive partial or unknown keys, or non-object/wrong-typed values
- **THEN** registered keys/defaults, optional `worker_thread` serialization and atomic rejection behavior match pre-change JSON contract rules

#### Scenario: Structural validation remains separate from semantic invariants

- **WHEN** generated structural schema validates a document missing path or with zero budget
- **THEN** the structural schema remains separate while validated `from_json`/builder/factory/`open` reject it as `InvalidArgument` with the canonical field token

#### Scenario: Existing spool behavior is preserved

- **WHEN** telemetry spool open/read/write/wrap/replay/degrade and bridge/logger/chronod/sm tests run
- **THEN** behavior, error codes and diagnostics match pre-change results

### Requirement: TelemetrySpool and callers consume validated configs

`TelemetrySpool::open` SHALL expose only `const ValidatedTelemetrySpoolConfig&` using validated accessors without re-running config invariants (raw overload removed, ADR 0120); internal callers, bridge, tools and tests SHALL build through builders/validated JSON/settings factories.

#### Scenario: TelemetrySpool accepts validated config

- **WHEN** `TelemetrySpool::open` is called with `ValidatedTelemetrySpoolConfig`
- **THEN** it uses accessors directly and preserves open/degrade/worker start behavior

#### Scenario: Raw open overload delegates safely

- **WHEN** callers attempt raw open or build via builder/factory before opening
- **THEN** raw open is unavailable, builder/factory rejects invalid inputs with the same `InvalidArgument` field tokens, and valid validated values open unchanged

#### Scenario: Internal spool callers migrate compatibly

- **WHEN** logging/metrics/tracing sinks, metrics bridge, chronod/phmd/sm and tests build spool configs
- **THEN** they build validated configs via builders/JSON/settings factories before open with unchanged placement/error behavior

#### Scenario: Validated values are immutable

- **WHEN** a validated spool config is copied/moved and source builder/policy values are mutated
- **THEN** validated path/max_bytes/worker_thread stay unchanged and no public mutation API exists

### Requirement: Spool JSON schema, guardrail, traceability and docs

The spool config JSON dialect SHALL be registered as `telemetry-spool-config` schema with examples, partial profile, generated validator, field coverage and conformance probes; `quality/config-api.tsv` (`# config_api 3`)/`check_config_api.py` SHALL register validated/builder rows with module rules; ADRs 0118/0120/0121, docs and traceability SHALL record the change.

#### Scenario: Spool schema is registered and covered

- **WHEN** `quality/json-schemas.tsv`, schema/profile/field-coverage files and gates are inspected
- **THEN** `telemetry-spool-config` exists at version 1 with valid/invalid examples, partial profile, generated validator under `src/com/generated/`, emitted/parser/parser-partial path coverage and `migration_candidates=0`

#### Scenario: Guardrail covers spool types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** `ValidatedTelemetrySpoolConfig` and nested `Builder` rows are registered under module `com`, raw rows are absent, and all prior logging/metrics/tracing/chrono rows remain valid

#### Scenario: Traceability and scenario map bind spool capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `com/spool-config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close spool wave

- **WHEN** ADR 0118, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected
- **THEN** validated type/factory, invariants, JSON schema, guardrail, compatibility and verification are documented and all runs pass with only existing skips
