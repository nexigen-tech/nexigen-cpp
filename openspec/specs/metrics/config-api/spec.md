# metrics/config-api Specification

## Purpose

Defines the validated construction API, grouped capacity policy, centralized invariants, registered JSON schema dialects and unified guardrail for metrics configurations while preserving existing provider, daemon, sink, settings and runtime behavior.

## Requirements

### Requirement: Metrics construction configs become immutable validated values

`MetricProviderConfig`, `MetricDaemonConfig` and `Iceoryx2MetricSinkConfig` SHALL have immutable `Validated*Config` counterparts in their existing headers (`metric_provider_config.hpp`, `metric_daemon_config.hpp`, `iceoryx2_metric_sink_config.hpp`) with private fields/read-only accessors and factories `make_validated_*_config` returning `core::Result` without new public headers.

#### Scenario: Validated metrics types live in existing headers

- **WHEN** metrics public headers are inspected
- **THEN** `ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig` and `ValidatedIceoryx2MetricSinkConfig` plus their factories are declared in the existing owning headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the config API gate scans validated metrics types
- **THEN** each has zero public data members, no setters, private storage/constructor and read-only accessors preserving nested policy/capacity values

#### Scenario: Valid factories preserve values

- **WHEN** `make_validated_metric_provider_config`, `make_validated_metric_daemon_config` or `make_validated_iceoryx2_metric_sink_config` receives a valid raw config
- **THEN** the returned validated config preserves every field/default and `to_string()` diagnostics

#### Scenario: Invalid configs fail atomically

- **WHEN** a raw metric config violates capacity bounds, daemon service/storage rules or sink service/app-id/run-scope rules
- **THEN** the factory returns `InvalidArgument` with the canonical field reason and produces no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** a validated metrics config is copied/moved and the source raw DTO is subsequently mutated
- **THEN** the validated value stays unchanged and no public mutation API exists

### Requirement: Metrics invariants and capacity policy are centralized

A private `src/metrics/metric_config_validation.hpp` unit SHALL be the single source for provider capacity/interval/placement, daemon service/storage/thread and sink service/app-id/run-scope invariants; provider capacity fields SHALL be grouped into `MetricCapacityConfig` in the existing header while JSON keys/defaults remain compatible.

#### Scenario: Provider capacity policy is grouped

- **WHEN** `MetricProviderConfig` is inspected
- **THEN** it carries a `MetricCapacityConfig capacity` member grouping meter/counter/gauge/state/statistics/histogram/observable-counter limits, with no duplicate top-level capacity fields

#### Scenario: Capacity JSON keys and defaults stay compatible

- **WHEN** provider config JSON serializes/parses
- **THEN** existing keys (`max_meters` ... `max_observable_counters`) map to the nested capacity policy with identical defaults/bounds and existing diagnostics

#### Scenario: Invariants have one source

- **WHEN** provider, daemon and sink factories, legacy `validate()`/JSON paths and settings mapping run
- **THEN** all use the private validation unit with identical accepted values, field order and errors

#### Scenario: Existing behavior and error contracts are preserved

- **WHEN** metrics provider/daemon/sink/settings/serialization tests run
- **THEN** outputs, defaults, registration/allocation behavior, errors and diagnostics match pre-change behavior

### Requirement: Metrics providers, daemon and sinks consume validated configs

`MetricProvider`, `Iceoryx2MetricSink` and `nexigen-metricsd` SHALL accept validated configs on validated construction/load paths while raw-config overloads and settings mapping delegate through the factories consistently.

#### Scenario: Provider accepts validated config

- **WHEN** `MetricProvider` is constructed from `ValidatedMetricProviderConfig`
- **THEN** it uses validated accessors without re-running config invariants and preserves construction/registry/worker behavior

#### Scenario: Raw provider selectors delegate safely

- **WHEN** existing callers construct `MetricProvider` from `MetricProviderConfig`
- **THEN** the overload validates through the factory first and reports the same failure behavior

#### Scenario: Metrics daemon loads validated config

- **WHEN** `nexigen-metricsd` loads its JSON config file
- **THEN** it obtains `ValidatedMetricDaemonConfig` through the factory before creating directories/subscribers/threads, preserving existing exit/error behavior

#### Scenario: Iceoryx2 metric sink accepts validated config

- **WHEN** `Iceoryx2MetricSink` is constructed from `ValidatedIceoryx2MetricSinkConfig` or raw config
- **THEN** validated construction skips revalidation; raw construction delegates through the factory with identical results

### Requirement: Metrics external config JSON dialects are registered and covered

The provider, daemon and Iceoryx2 sink config JSON dialects SHALL be registered as `metric-provider-config`, `metric-daemon-config` and `iceoryx2-metric-sink-config` config schemas, with examples, partial profiles, generated validators, field coverage and conformance coverage; existing `metrics-config` (`metrics.json`) schema stays unchanged.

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
- **THEN** `metrics.json` schema/keys/defaults are unchanged and no existing payload behavior changes

### Requirement: Metrics rows, traceability and docs join the unified guardrail

Metrics configs SHALL add rows/module rules to the unified `quality/config-api.tsv`/`check_config_api.py` from `config-api-guardrail`, with traceability, ADR 0115, docs and facts updated.

#### Scenario: Guardrail covers metrics raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** metrics raw members (including grouped capacity policy) and validated types are registered with zero-public-field/factory checks, nested-capacity/forbidden-flat rules and no removed-header violations

#### Scenario: Traceability and scenario map bind metrics capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `metrics/config-api` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, docs and verification close metrics wave

- **WHEN** ADR 0115, docs, CHANGELOG, generated facts and sequential quality/CI/coverage runs are inspected (full matrix deferred to the final wave)
- **THEN** profiles/factories, capacity grouping, JSON schemas, compatibility and verification are documented and all runs pass with only existing skips
