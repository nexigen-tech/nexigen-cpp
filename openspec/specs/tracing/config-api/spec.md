# tracing/config-api Specification

## Purpose
Defines immutable validated tracing construction configs, centralized invariants, validated provider/daemon/sink consumption, three registered tracing JSON schema dialects and the unified config guardrail for tracing.

## Requirements

### Requirement: Tracing construction configs become immutable validated values

`TracerProviderConfig`, `TraceDaemonConfig` and `Iceoryx2TraceSinkConfig` SHALL have immutable `Validated*Config` counterparts in their existing owning headers (`tracer_provider_config.hpp`, `trace_daemon_config.hpp`, `iceoryx2_trace_sink_config.hpp`) with private storage/read-only accessors and `make_validated_*_config` factories returning `core::Result`, without new public headers.

#### Scenario: Validated tracing types live in existing headers

- **WHEN** tracing public headers are inspected
- **THEN** `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` and `ValidatedIceoryx2TraceSinkConfig` and their factories are declared in existing owning headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the unified config API gate scans validated tracing types
- **THEN** each has zero public data members, no setters, private storage/ctor and read-only accessors

#### Scenario: Valid factories preserve values

- **WHEN** factories receive valid raw tracing configs
- **THEN** returned validated configs preserve every field/default and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** a raw tracing config violates provider pool/rate/poll, daemon name/interval/directory/dump/thread or sink service/app-id/run-scope rules
- **THEN** the factory returns `InvalidArgument` with field reason and no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated tracing config is copied/moved and the raw DTO is subsequently mutated
- **THEN** the validated value stays unchanged with no public mutation API

### Requirement: Tracing invariants are centralized without behavior drift

A private `src/tracing/tracing_config_validation.hpp` SHALL centralize provider (`max_tracers` [1, max_tracers_limit], rate-budget pair, poll bounds/placement), daemon (service/recovery/event/app names, interval [5,1000] ms, ring >0, absolute dump dir, dumps >0, bg thread spec) and sink (service ≤250/run-scope, app id) invariants, extracting implicit provider checks without changing accepted values or error behavior.

#### Scenario: Provider config gets one validation authority

- **WHEN** `TracerProviderConfig` invariants are checked by factories, settings/provider paths and compatibility APIs
- **THEN** `max_tracers`, span-rate window pair, poll interval and placement rules come from the single private unit and match existing accepted/rejected behavior

#### Scenario: Daemon validation is preserved

- **WHEN** daemon configs with invalid names, interval, ring, dump dir, dump count or bg thread spec are validated
- **THEN** existing rejection behavior/status is preserved through the factory and legacy `validate()`

#### Scenario: Sink validation is preserved

- **WHEN** iceoryx2 trace sink configs violate service length/run-scope or app-id rules
- **THEN** the factory rejects with `InvalidArgument`/field reason matching current behavior

#### Scenario: Existing behavior and diagnostics are pinned

- **WHEN** tracing provider/daemon/sink/settings/record-format tests run
- **THEN** defaults, output behavior, error codes and `to_string` diagnostics remain unchanged

### Requirement: Tracing providers, daemon and sinks consume validated configs

`TracerProvider`, `nexigen-traced` and `Iceoryx2TraceSink` SHALL accept validated configs while raw-config overloads and settings mapping delegate through the factories consistently; `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` remain input DTOs.

#### Scenario: Provider accepts validated config

- **WHEN** `TracerProvider` is constructed from `ValidatedTracerProviderConfig`
- **THEN** it uses accessors without re-running config invariants and preserves worker/pool/sink behavior

#### Scenario: Raw provider overload delegates

- **WHEN** existing callers construct `TracerProvider` from `TracerProviderConfig`
- **THEN** it validates via factory first and preserves existing failure behavior/defaults

#### Scenario: Trace daemon loads validated config

- **WHEN** `nexigen-traced` loads its JSON config file
- **THEN** it obtains `ValidatedTraceDaemonConfig` before creating session/resources and preserves existing exit/error behavior

#### Scenario: Iceoryx2 trace sink accepts validated config

- **WHEN** `Iceoryx2TraceSink` is constructed from validated or raw config
- **THEN** validated construction skips revalidation and raw construction delegates through the factory identically

### Requirement: Tracing external config JSON dialects are registered and covered

The provider, daemon and iceoryx2 sink JSON dialects SHALL be registered as `tracer-provider-config`, `trace-daemon-config` and `iceoryx2-trace-sink-config` config schemas with examples, partial profiles, generated validators, field coverage and conformance coverage; existing `tracing-config` settings schema stays unchanged.

#### Scenario: Three tracing schemas are registered

- **WHEN** `quality/json-schemas.tsv` is inspected
- **THEN** the three rows exist at version 1 under `schemas/config/` with ADR 0116, valid/invalid examples and `migration_candidates=0`

#### Scenario: Generated validators and profiles cover tracing schemas

- **WHEN** generator/drift/enforcement gates run
- **THEN** `src/tracing/generated/json_schema_validation.hpp` includes validators/profile functions for the three schemas, profiles include partial rows for all config schemas, and parser paths consume generated validation results

#### Scenario: Field coverage includes emitter/parser/partial paths

- **WHEN** field-coverage gate and conformance tests run
- **THEN** every property path of the three schemas has emitter, parser and parser-partial rows/probes/fixtures

#### Scenario: Existing tracing JSON contract is unchanged

- **WHEN** `tracing-config` compatibility and tracing settings tests run
- **THEN** `tracing.json` schema/keys/defaults and existing payload behavior are unchanged

### Requirement: Tracing rows, traceability and docs join the unified guardrail

Tracing configs SHALL add raw/validated rows and module rules to unified `quality/config-api.tsv`/`check_config_api.py` (from `config-api-guardrail`), with traceability, ADR 0116, docs and facts updated.

#### Scenario: Guardrail covers tracing raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** tracing raw members and validated types are registered with zero-public-field/factory checks and module rules, while logging/metrics rows remain valid

#### Scenario: Traceability and scenario map bind tracing capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `tracing/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close tracing wave

- **WHEN** ADR 0116, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** validated types/factories, centralized invariants, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
