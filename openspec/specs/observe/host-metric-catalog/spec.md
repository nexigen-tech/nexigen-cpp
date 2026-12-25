# observe/host-metric-catalog Specification

## Purpose
Defines the host-metric catalog contract: a versioned strict registry of host-observable metric names, kinds, units, source, labels, status and owner, checked against emitted probe/metrics-bridge descriptors and the platform-contract row.

## Requirements

### Requirement: Host metric catalog is the single source of truth

Host-observable metrics SHALL be registered in `quality/host-metrics.tsv` with kind, unit, source, label schema, status and owner, and checked by `cmake/check_host_metrics_catalog.py`. Emitted metric names/kinds/units from probe and metrics-bridge SHALL match the registry exactly; unknown/missing rows, invalid labels/status, catalog-version mismatches and breaking row changes without a version bump SHALL fail.

#### Scenario: Unregistered emitted metric fails

- **WHEN** a production probe or metrics-bridge source emits a metric name absent from `quality/host-metrics.tsv`
- **THEN** the host-metric catalog gate exits non-zero naming the metric, source file and owner

#### Scenario: Registered metric missing from source fails

- **WHEN** a registered metric has no matching emitted descriptor/name in its declared source
- **THEN** the host-metric catalog gate exits non-zero naming the stale metric row

#### Scenario: Kind or unit mismatch fails

- **WHEN** a code descriptor's instrument kind or unit differs from the registered row
- **THEN** the host-metric catalog gate exits non-zero naming metric, registered and emitted values

#### Scenario: Invalid label schema fails

- **WHEN** a row has empty or duplicate labels, unknown label keys, or omits required `source`/`entity`
- **THEN** the host-metric catalog gate exits non-zero naming the metric and label problem

#### Scenario: Breaking catalog change needs a version bump

- **WHEN** an existing metric row is removed or its kind, unit, source, labels or status changes without increasing `catalog_version` above the baseline
- **THEN** the host-metric catalog gate exits non-zero naming the metric and both catalog versions

#### Scenario: Catalog version matches the platform contract

- **WHEN** the registry `catalog_version` or source marker differs from the `host-metric-catalog` row in `quality/platform-contracts.tsv`
- **THEN** the host-metric catalog gate exits non-zero naming both values and the platform-contract row

#### Scenario: Valid catalog passes

- **WHEN** every registered metric matches its emitted source descriptor/name, labels/status are valid and the catalog version matches the accepted platform-contract row
- **THEN** the host-metric catalog gate exits zero and reports the metric and source counts
