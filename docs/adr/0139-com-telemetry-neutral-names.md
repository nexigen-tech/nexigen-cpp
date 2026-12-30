# ADR 0139: COM-neutral telemetry names and `sinks.com` settings dialect

- **Status:** Accepted
- **Date:** 2026-12-30
- **Change:** `com-telemetry-neutral-names`
- **Decision:** Rename the public telemetry C++ surface to the backend-neutral
  `Com*` vocabulary with a clean break and no aliases or shim headers, rename
  the settings key `sinks.iceoryx2` to `sinks.com` while rejecting and
  diagnosing the retired key, raise the `logging-config`, `metrics-config` and
  `tracing-config` schemas to `x-nexigen-schema` `@2` with ADR 0139 as the
  accepted decision record for `json-schema-contracts`, keep the three frozen
  sink-config schema IDs (`iceoryx2-logger-config`,
  `iceoryx2-metric-sink-config`, `iceoryx2-trace-sink-config`) as external
  contract identities with neutral titles/descriptions, update
  `json-schema-profiles`, `json-schema-catalog` and `config-api` registries and
  gates in lockstep, and limit the rename to telemetry-facing active surfaces
  while preserving the iceoryx2 backend identity, wire/service contracts,
  historical ADRs and archives.

## Context

ADR 0136 moved the installed `nexigen::com` facade behind a private transport
backend SPI, so telemetry components depend only on `nexigen::com`. Active
public names (`Iceoryx2*`), the `sinks.iceoryx2` settings key, schema metadata
and active telemetry specs still described the backend directly. The external
contract gates constrain the cleanup: `quality/json-schemas.tsv` rows cannot be
removed (`json-schema-contracts` / `json-schema-catalog`), breaking schema
changes need a higher version and an accepted ADR, `quality/config-api.tsv` and
`cmake/check_config_api.py` pin construction type names/headers, and
`public_headers` is at its 480 ceiling.

## Decisions

### D1. `Com*` public vocabulary with clean break

Rename the public telemetry types, functions, headers and source units:
`Iceoryx2Logger` -> `ComLogger`, `ValidatedIceoryx2LoggerConfig` ->
`ValidatedComLoggerConfig`, `detail::Iceoryx2Sink` -> `detail::ComSink`,
`Iceoryx2SinkSettings` -> `ComSinkSettings`, `iceoryx2_*` helpers ->
`com_*`, `Sinks::iceoryx2()`/`with_iceoryx2`/`set_iceoryx2` ->
`com()`/`with_com`/`set_com`, `Iceoryx2MetricSink` -> `ComMetricSink`,
`ValidatedIceoryx2MetricSinkConfig` -> `ValidatedComMetricSinkConfig`,
`Iceoryx2MetricSinkSettings` -> `ComMetricSinkSettings`,
`Iceoryx2TraceSink` -> `ComTraceSink`, `ValidatedIceoryx2TraceSinkConfig` ->
`ValidatedComTraceSinkConfig`, `Iceoryx2TraceSinkSettings` ->
`ComTraceSinkSettings`, `Iceoryx2Policy` -> `ComPolicy`,
`BuiltInIceoryx2Policy` -> `BuiltInComPolicy`, and `iceoryx2_shared_node()` ->
`com_shared_node()`. Rename the corresponding public headers and source/JSON
units to `com*` paths, including `app/policies/com_policy.hpp` and installed
`app/detail/com_policy_impl.hpp`. No alias types, forwarding headers or
compatibility shims are added; all in-repo callers, compile-surface probes,
diagnostics, formatters and JSON type strings move together.

### D2. Settings key v2 and retired-key rejection

Rename `logging.sinks.iceoryx2`, `metrics.sinks.iceoryx2` and
`tracing.sinks.iceoryx2` to `sinks.com` in serializers, generated suite profile
defaults, active examples and schemas. Loaders read only `sinks.com`; when
`sinks.iceoryx2` is present its values are ignored, a diagnostic naming
`sinks.com` is emitted for each retired nested field, loading returns failure,
and other valid fields still apply. When both keys are present `sinks.com`
wins. Canonical JSON output emits only `sinks.com`.

### D3. Settings schema `@2` with frozen sink-config IDs

Bump `logging-config`, `metrics-config` and `tracing-config` from
`x-nexigen-schema` `@1` to `@2`; the property rename is a breaking
`json-schema-contracts` change recorded by this ADR. The sink-config schema IDs
`iceoryx2-logger-config`, `iceoryx2-metric-sink-config` and
`iceoryx2-trace-sink-config` stay frozen as historical external contract
identities because `json-schema-catalog` forbids row removal; only their
titles/descriptions become neutral and generator-derived private validator
identifiers remain tied to those IDs. Update `quality/json-schema-profiles.tsv`,
field coverage, golden examples (`iceoryx2-only.json` -> `com-only.json`),
parity fixtures and conformance probes, and regenerate descriptors/compiled
units with the JSON-contract generator.

### D4. Telemetry-only boundary and unchanged contracts

Update active telemetry names in specs, traceability, scenario maps, risk rows,
docs, architecture Mermaid diagrams, glossaries/Russian copies, agent docs,
examples, tools and tests. Leave `src/com/backend/iceoryx2/`,
`NEXIGEN_COM_BACKEND=iceoryx2`, packaging dependency, `<iox2/iceoryx2.hpp>`,
`IOX2_TYPE_NAME`, `wire_type_name<T>()`, raw-iox2 interop tests/specs,
backend-specific `com/transport-backend` specs, old ADRs and archived changes
byte-identical. Wire frames, layouts, COM service names and backend selection
do not change.

### D5. Registries, evidence and counts

Update `quality/config-api.tsv`, `cmake/check_config_api.py` `MODULE_RULES`
(keeping removed `logging/iceoryx2_logger_config.hpp` forbidden),
`cmake/definitions-support.tsv`, header closure budgets, header-cost sample
and evidence, JSON-free header list, tidy baseline, install/export lists,
packaging probes and SBOM. `public_headers` stays 480 (534 total, 54 detail),
`source_cpp` stays 276, modules stay 18, CLI stays 22, capabilities stay 249;
the three added retired-key rejection requirements raise requirements/scenarios
to 1 916/5 889.

## Consequences

- Downstream C++ users and JSON configs migrate to `Com*` and `sinks.com`;
  retired config keys fail loudly with an actionable diagnostic instead of
  silently falling back to defaults.
- The frozen sink-config schema IDs retain the historical `iceoryx2` token as
  external identity, documented as an approved exception.
- No hot-path, allocation, layout, wire-format or backend-selection change is
  introduced.
