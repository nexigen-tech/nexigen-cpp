# com/spool-config-api Specification

## Purpose
Defines the immutable validated COM spool construction config, centralized path/budget/worker invariants, validated `TelemetrySpool::open` and caller integration, the registered `telemetry-spool-config` structural JSON schema and the unified config guardrail for spool types.

## Requirements

### Requirement: TelemetrySpoolConfig gets an immutable validated value

`com::TelemetrySpoolConfig` SHALL have an immutable `ValidatedTelemetrySpoolConfig` counterpart in existing `telemetry_spool_config.hpp` with private storage, read-only accessors (`path()`, `max_bytes()`, `worker_thread()`, `to_string()`) and a `make_validated_telemetry_spool_config` factory returning `core::Result`, without new public headers.

#### Scenario: Validated spool type lives in existing header

- **WHEN** `include/nexigen/com/telemetry_spool_config.hpp` is inspected
- **THEN** `ValidatedTelemetrySpoolConfig` and `make_validated_telemetry_spool_config` are declared there, public headers stay 577 and no new header is added

#### Scenario: Validated spool type exposes no public data fields

- **WHEN** the unified config API gate scans validated spool type
- **THEN** it has zero public data members, private storage/ctor, no setters and read-only accessors preserving path/max_bytes/worker_thread values

#### Scenario: Valid factory preserves values

- **WHEN** factory receives a valid `TelemetrySpoolConfig`
- **THEN** returned `ValidatedTelemetrySpoolConfig` preserves all fields and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** path is empty, `max_bytes` is below the minimum spool size or `worker_thread` fails validation
- **THEN** factory returns `InvalidArgument` with canonical field token/error and no partial validated value

### Requirement: Spool invariants are centralized and JSON behavior is preserved

A single private validation unit SHALL define path non-empty, `max_bytes >= 128` and `worker_thread.validate()` rules used by factory, legacy `TelemetrySpoolConfig::validate()` and callers, while existing `to_json`/`from_json` and unknown-key/non-object/atomic parsing behavior stay unchanged.

#### Scenario: `validate()` and factory share one rule set

- **WHEN** valid, empty-path, undersized-budget and invalid-thread specs are checked through factory and legacy `validate()`
- **THEN** both accept/reject identically with the same `ErrorCode`/field precedence

#### Scenario: JSON dialect stays compatible

- **WHEN** `TelemetrySpoolConfig` round-trips through `to_json`/`from_json`, receives partial or unknown keys, or non-object/wrong-typed values
- **THEN** existing acceptance/rejection and optional `worker_thread` serialization behavior match pre-change results

#### Scenario: Structural validation remains separate from semantic invariants

- **WHEN** JSON parser accepts a document missing path or with zero budget
- **THEN** JSON parsing does not prematurely reject it solely on semantic validation; factory/`open` rejects it as invalid config

#### Scenario: Existing spool behavior is preserved

- **WHEN** telemetry spool open/read/write/wrap/replay/degrade and bridge/logger/chronod/sm tests run
- **THEN** behavior, error codes and diagnostics match pre-change results

### Requirement: TelemetrySpool and callers consume validated configs

`TelemetrySpool::open` SHALL expose a `const ValidatedTelemetrySpoolConfig&` overload using validated accessors without re-running config invariants; the raw `TelemetrySpoolConfig` overload SHALL delegate through the factory preserving existing error behavior, and internal callers/bridge/tools and tests SHALL migrate to validated configs where natural.

#### Scenario: TelemetrySpool accepts validated config

- **WHEN** `TelemetrySpool::open` is called with `ValidatedTelemetrySpoolConfig`
- **THEN** it uses accessors directly and preserves open/degrade/worker start behavior

#### Scenario: Raw open overload delegates safely

- **WHEN** existing callers call `TelemetrySpool::open(const TelemetrySpoolConfig&)`
- **THEN** validation runs through the shared factory first and returns the same `InvalidArgument`/error behavior

#### Scenario: Internal spool callers migrate compatibly

- **WHEN** logging/metrics/tracing sinks, metrics bridge, chronod/phmd/sm and tests build spool configs
- **THEN** they validate through factory before open (or use raw compatibility) with unchanged placement/error behavior

#### Scenario: Validated values are immutable

- **WHEN** a validated spool config is copied/moved and source raw DTO is mutated
- **THEN** validated path/max_bytes/worker_thread stay unchanged and no public mutation API exists

### Requirement: Spool JSON schema, guardrail, traceability and docs

The spool config JSON dialect SHALL be registered as `telemetry-spool-config` schema with examples, partial profile, generated validator, field coverage and conformance probes; `quality/config-api.tsv`/`check_config_api.py` from `config-api-guardrail` SHALL register raw/validated spool rows with module rules; ADR 0118, docs and traceability SHALL record the change.

#### Scenario: Spool schema is registered and covered

- **WHEN** `quality/json-schemas.tsv`, schema/profile/field-coverage files and gates are inspected
- **THEN** `telemetry-spool-config` exists at version 1 with valid/invalid examples, partial profile, generated validator under `src/com/generated/`, emitted/parser/parser-partial path coverage and `migration_candidates=0`

#### Scenario: Guardrail covers spool types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** `TelemetrySpoolConfig` raw members and `ValidatedTelemetrySpoolConfig` validated row are registered under module `com` with module rules and all prior logging/metrics/tracing/chrono rows remain valid

#### Scenario: Traceability and scenario map bind spool capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `com/spool-config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close spool wave

- **WHEN** ADR 0118, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected
- **THEN** validated type/factory, invariants, JSON schema, guardrail, compatibility and verification are documented and all runs pass with only existing skips
