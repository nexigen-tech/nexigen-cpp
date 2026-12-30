# tracing/config-api Specification

## Purpose
Defines immutable validated tracing construction configs, centralized invariants, validated provider/daemon/sink consumption, three registered tracing JSON schema dialects and the unified config guardrail for tracing.

## Requirements

### Requirement: Tracing construction configs become immutable validated values

`tracing` construction SHALL expose only immutable `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` and `ValidatedComTraceSinkConfig` values in their existing owning headers with private storage/read-only accessors; raw DTOs and shims SHALL NOT return (ADR 0120).

#### Scenario: Validated tracing types live in existing headers

- **WHEN** tracing public headers are inspected
- **THEN** `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` and `ValidatedComTraceSinkConfig` and their factories are declared in existing owning headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the unified config API gate scans validated tracing types
- **THEN** each has zero public data members, no setters, private storage/ctor and read-only accessors

#### Scenario: Valid factories preserve values

- **WHEN** builders, validated JSON or settings factories construct valid tracing configs
- **THEN** returned validated configs preserve every field/default and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** builder/JSON input violates provider pool/rate/poll, daemon name/interval/directory/dump/thread or sink service/app-id/run-scope rules
- **THEN** the factory returns `InvalidArgument` with field reason and no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated tracing config is copied/moved and source builder/policy values are subsequently mutated
- **THEN** the validated value stays unchanged with no public mutation API

### Requirement: Tracing invariants are centralized without behavior drift

A private `src/tracing/tracing_config_validation.hpp` SHALL centralize provider (`max_tracers` [1, max_tracers_limit], rate-budget pair, poll bounds/placement), daemon (service/recovery/event/app names, interval [5,1000] ms, ring >0, absolute dump dir, dumps >0, bg thread spec) and sink (service ≤250/run-scope, app id) invariants, extracting implicit provider checks without changing accepted values or error behavior.

#### Scenario: Provider config gets one validation authority

- **WHEN** `ValidatedTracerProviderConfig` invariants are checked by builders, JSON/settings factories and provider paths
- **THEN** `max_tracers`, span-rate window pair, poll interval and placement rules come from the single private unit and match existing accepted/rejected behavior

#### Scenario: Daemon validation is preserved

- **WHEN** daemon configs with invalid names, interval, ring, dump dir, dump count or bg thread spec are validated
- **THEN** existing rejection behavior/status is preserved through the factory and legacy `validate()`

#### Scenario: Sink validation is preserved

- **WHEN** COM trace sink configs violate service length/run-scope or app-id rules
- **THEN** the factory rejects with `InvalidArgument`/field reason matching current behavior

#### Scenario: Existing behavior and diagnostics are pinned

- **WHEN** tracing provider/daemon/sink/settings/record-format tests run
- **THEN** defaults, output behavior, error codes and `to_string` diagnostics remain unchanged

### Requirement: Tracing providers, daemon and sinks consume validated configs

`TracerProvider`, `nexigen-traced` and `ComTraceSink` SHALL accept only validated configs built through nested builders, validated JSON and validated settings factories; raw overloads are removed (ADR 0120), while `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` remain input DTOs.

#### Scenario: Provider accepts validated config

- **WHEN** `TracerProvider` is constructed from `ValidatedTracerProviderConfig`
- **THEN** it uses accessors without re-running config invariants and preserves worker/pool/sink behavior

#### Scenario: Raw provider overload delegates

- **WHEN** callers attempt raw construction or use validated builder/factory construction
- **THEN** raw construction is unavailable and invalid inputs fail in the builder/factory with the same field tokens/defaults

#### Scenario: Trace daemon loads validated config

- **WHEN** `nexigen-traced` loads its JSON config file
- **THEN** it obtains `ValidatedTraceDaemonConfig` before creating session/resources and preserves existing exit/error behavior

#### Scenario: COM trace sink accepts validated config

- **WHEN** `ComTraceSink` is constructed from validated config
- **THEN** validated construction skips revalidation and invalid raw inputs fail in the builder/factory identically

### Requirement: Tracing external config JSON dialects are registered and covered

The provider, daemon and COM sink JSON dialects SHALL be registered as `tracer-provider-config`, `trace-daemon-config` and `iceoryx2-trace-sink-config` config schemas with examples, partial profiles, generated validators, field coverage and conformance coverage; the `tracing-config` settings schema SHALL move to version 2 with `sinks.com`, while the three sink-config schema IDs stay frozen.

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
- **THEN** `tracing.json` is at schema version 2 with `sinks.com`, retired `sinks.iceoryx2` is rejected, and existing payload behavior is unchanged

### Requirement: Tracing rows, traceability and docs join the unified guardrail

Tracing configs SHALL be registered in `quality/config-api.tsv` (`# config_api 3`) and checked by `cmake/check_config_api.py` with validated-config/immutable-loader/builder rows and module rules, with traceability, ADRs 0116/0120/0121, docs and facts updated.

#### Scenario: Guardrail covers tracing raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** tracing validated types/builders and immutable loader snapshot rows with nested builders are registered, raw/old member rows are absent, and zero-public-field/factory/raw-rejection checks pass while logging/metrics rows remain valid

#### Scenario: Traceability and scenario map bind tracing capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `tracing/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close tracing wave

- **WHEN** ADR 0116, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** validated types/factories, centralized invariants, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
