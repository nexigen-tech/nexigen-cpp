# metrics/config-api Specification

## Purpose

Defines the validated construction API, grouped capacity policy, centralized invariants, registered JSON schema dialects and unified guardrail for metrics configurations while preserving existing provider, daemon, sink, settings and runtime behavior.

## Requirements

### Requirement: Metrics construction configs become immutable validated values

`metrics` construction SHALL expose only immutable `ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig` and `ValidatedComMetricSinkConfig` values in their existing owning headers with private storage/read-only accessors; raw DTOs and shims SHALL NOT return (ADR 0120).

#### Scenario: Validated metrics types live in existing headers

- **WHEN** metrics public headers are inspected
- **THEN** `ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig` and `ValidatedComMetricSinkConfig` plus their factories are declared in the existing owning headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the config API gate scans validated metrics types
- **THEN** each has zero public data members, no setters, private storage/constructor and read-only accessors preserving nested policy/capacity values

#### Scenario: Valid factories preserve values

- **WHEN** builders, validated JSON or settings factories construct a valid metrics config
- **THEN** the returned validated config preserves every field/default and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** builder/JSON input violates capacity bounds, daemon service/storage rules or sink service/app-id/run-scope rules
- **THEN** the factory returns `InvalidArgument` with the canonical field reason and produces no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated metrics config is copied/moved and source builder/policy values are subsequently mutated
- **THEN** the validated value stays unchanged and no public mutation API exists

### Requirement: Metrics invariants and capacity policy are centralized

A private `src/metrics/metric_config_validation.hpp` unit SHALL be the single source for provider capacity/interval/placement, daemon service/storage/thread and sink service/app-id/run-scope invariants; provider capacity fields SHALL be grouped into `MetricCapacityConfig` in the existing header while JSON keys/defaults remain compatible.

#### Scenario: Provider capacity policy is grouped

- **WHEN** `ValidatedMetricProviderConfig` and its `Builder` are inspected
- **THEN** `MetricCapacityConfig capacity` groups meter/counter/gauge/state/statistics/histogram/observable-counter limits, with no duplicate top-level capacity fields

#### Scenario: Capacity JSON keys and defaults stay compatible

- **WHEN** provider config JSON serializes/parses
- **THEN** existing keys (`max_meters` ... `max_observable_counters`) map to the nested capacity policy with identical defaults/bounds and existing diagnostics

#### Scenario: Invariants have one source

- **WHEN** provider, daemon and sink builders, validated JSON factories and settings mapping run
- **THEN** all use the private validation unit with identical accepted values, field order and errors

#### Scenario: Existing behavior and error contracts are preserved

- **WHEN** metrics provider/daemon/sink/settings/serialization tests run
- **THEN** outputs, defaults, registration/allocation behavior, errors and diagnostics match pre-change behavior

### Requirement: Metrics providers, daemon and sinks consume validated configs

`MetricProvider`, `ComMetricSink` and `nexigen-metricsd` SHALL accept only validated configs constructed through nested builders, validated JSON and validated settings factories; raw-config constructors/loaders are removed (ADR 0120).

#### Scenario: Provider accepts validated config

- **WHEN** `MetricProvider` is constructed from `ValidatedMetricProviderConfig`
- **THEN** it uses validated accessors without re-running config invariants and preserves construction/registry/worker behavior

#### Scenario: Raw provider selectors delegate safely

- **WHEN** callers attempt raw construction or use validated provider selectors
- **THEN** raw construction is unavailable and builders/factories return the same `InvalidArgument` field tokens before any provider exists

#### Scenario: Metrics daemon loads validated config

- **WHEN** `nexigen-metricsd` loads its JSON config file
- **THEN** it obtains `ValidatedMetricDaemonConfig` through the factory before creating directories/subscribers/threads, preserving existing exit/error behavior

#### Scenario: COM metric sink accepts validated config

- **WHEN** `ComMetricSink` is constructed from `ValidatedComMetricSinkConfig`
- **THEN** validated construction skips revalidation and invalid raw inputs fail in the builder/factory with identical field tokens

### Requirement: Metrics external config JSON dialects are registered and covered

The provider, daemon and COM sink config JSON dialects SHALL be registered as `metric-provider-config`, `metric-daemon-config` and `iceoryx2-metric-sink-config` config schemas, with examples, partial profiles, generated validators, field coverage and conformance coverage; the `metrics-config` (`metrics.json`) settings schema SHALL move to version 2 with `sinks.com`, while the three sink-config schema IDs stay frozen.

#### Scenario: Three metrics schemas are registered

- **WHEN** `quality/json-schemas.tsv` is inspected
- **THEN** the three schema rows exist at version 1 under `schemas/config/` with ADR 0115, golden valid/invalid examples and `migration_candidates=0`

#### Scenario: Generated validators and profiles cover metrics schemas

- **WHEN** generator/drift/enforcement gates run
- **THEN** `src/metrics/generated/json_schema_validation.hpp` includes validators/profile functions for the three schemas, `json-schema-profiles.tsv` has partial rows for all config schemas, and parser copies consume generated validation results

#### Scenario: Field coverage includes emitter/parser/partial paths

- **WHEN** field-coverage gate and conformance tests run
- **THEN** every property path of the three schemas has emitter, parser and parser-partial rows/probes/fixtures

#### Scenario: Existing metrics JSON contract is unchanged

- **WHEN** `metrics-config` schema compatibility and metrics settings tests run
- **THEN** `metrics.json` is at schema version 2 with `sinks.com`, retired `sinks.iceoryx2` is rejected, and existing payload behavior is unchanged

### Requirement: Metrics rows, traceability and docs join the unified guardrail

Metrics configs SHALL be registered in `quality/config-api.tsv` (`# config_api 3`) and checked by `cmake/check_config_api.py` with validated-config/immutable-policy/immutable-loader/builder rows, module rules, traceability, ADRs 0115/0120/0121, docs and facts updated.

#### Scenario: Guardrail covers metrics raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** metrics validated types/builders, immutable `MetricCapacityConfig` policy rows and immutable loader snapshots are registered, raw/old member rows are absent, and zero-public-field/factory/raw-rejection rules pass

#### Scenario: Traceability and scenario map bind metrics capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `metrics/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close metrics wave

- **WHEN** ADR 0115, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** profiles/factories, capacity grouping, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
