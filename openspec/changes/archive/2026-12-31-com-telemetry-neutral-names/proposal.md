# Proposal

## Why

ADR 0136 made the installed `nexigen::com` facade transport-free and moved the
iceoryx2 implementation behind a private backend SPI, so components now depend
only on `nexigen::com`. Public telemetry names, settings keys, schema metadata
and active specs still say `Iceoryx2*`, however: they describe a backend that
these APIs no longer name or require directly, and they obscure the fact that a
future backend can replace iceoryx2 without touching the telemetry components.

This change removes that last active telemetry naming leak while preserving the
iceoryx2 implementation's legitimate backend identity, wire compatibility and
historical records.

## What Changes

- **BREAKING (C++ source API)**: rename the public telemetry surface to the
  backend-neutral `Com*` vocabulary with a clean break, adding no alias types,
  alias headers or shim headers:
  - logging: `Iceoryx2Logger` -> `ComLogger`,
    `ValidatedIceoryx2LoggerConfig` -> `ValidatedComLoggerConfig`,
    `Iceoryx2Sink` -> `ComSink`, `Iceoryx2SinkSettings` -> `ComSinkSettings`,
    and their `iceoryx2_*` helpers/factories to `com_*`;
  - metrics: `Iceoryx2MetricSink` -> `ComMetricSink`,
    `ValidatedIceoryx2MetricSinkConfig` -> `ValidatedComMetricSinkConfig`,
    `Iceoryx2MetricSinkSettings` -> `ComMetricSinkSettings`;
  - tracing: `Iceoryx2TraceSink` -> `ComTraceSink`,
    `ValidatedIceoryx2TraceSinkConfig` -> `ValidatedComTraceSinkConfig`,
    `Iceoryx2TraceSinkSettings` -> `ComTraceSinkSettings`;
  - app policy: `Iceoryx2Policy` -> `ComPolicy`,
    `BuiltInIceoryx2Policy` -> `BuiltInComPolicy`,
    `iceoryx2_shared_node()` -> `com_shared_node()`;
  - rename the corresponding `include/nexigen/**/iceoryx2*.hpp` and
    `src/**/iceoryx2*.cpp` files to `com*` names, including the installed
    `app/detail/com_policy_impl.hpp` definitions-support header;
  - update diagnostic strings, `std::formatter`, `to_string()` and JSON
    serialization to the new type names.
- **BREAKING (JSON settings dialect)**: rename `logging.sinks.iceoryx2`,
  `metrics.sinks.iceoryx2` and `tracing.sinks.iceoryx2` to `sinks.com`.
  `sinks.iceoryx2` is retired and SHALL NOT be read: its presence produces an
  actionable diagnostic naming `sinks.com` and a failure status, while valid
  sibling/new keys still apply. Generated suite profiles, canonical
  serialization and active examples emit only `sinks.com`.
- **BREAKING JSON contract versions**: raise `logging-config`, `metrics-config`
  and `tracing-config` from `@1` to `@2` for the property rename, add a new
  accepted ADR naming those schemas and `json-schema-contracts`, and regenerate
  descriptors, profiles, field coverage, golden examples, parity fixtures and
  conformance probes. The three registered sink-config schema IDs
  (`iceoryx2-logger-config`, `iceoryx2-metric-sink-config`,
  `iceoryx2-trace-sink-config`) stay frozen as historical external contract IDs
  because the JSON schema catalog forbids row removal; their titles/descriptions
  become neutral and the generator-derived private validator identifiers remain
  tied to those IDs.
- **Active telemetry vocabulary**: update all active telemetry-facing specs and
  docs to `Com*`, `sinks.com` and `nexigen::com` wording, including requirement
  and scenario names, `GLOSSARY.md`/`GLOSSARY_RUS.md`, architecture diagrams,
  agent docs, examples, tools and tests. Rename the three telemetry capability
  IDs mechanically after archive: `logging/iceoryx2-logger` ->
  `logging/com-logger`, `metrics/iceoryx2-metric-sink` ->
  `metrics/com-metric-sink`, `tracing/iceoryx2-trace-sink` ->
  `tracing/com-trace-sink`. Update scenario bindings, traceability, risk rows,
  header-cost/budget samples and registry/gate rules in lockstep.
- **Unchanged**: wire frames (`LogFrame`, `MetricFrame`, `SpanFrame`,
  `TransportHeader`), layouts, `wire_type_name<T>()`, `IOX2_TYPE_NAME`, COM
  service names, `src/com/backend/iceoryx2/`, `NEXIGEN_COM_BACKEND=iceoryx2`,
  packaging dependency, raw-iox2 interop tests, backend-specific
  `com/transport-backend` and raw transport specs, old ADRs and archived
  changes.

## Capabilities

### New Capabilities

None — this change renames and updates existing telemetry capabilities; it
introduces no new behavioral capability.

### Modified Capabilities

Every listed capability has a delta because its requirements or scenarios name
the renamed public telemetry surface, sink settings or configuration types.

- `app/compile-surface`: built-in policy/type names become `Com*`.
- `app/policies`: policy requirements/scenarios become COM policy wording and
  read `sinks.com`.
- `com/telemetry-spool`: spool tap requirement names `ComLogger` and
  `ComMetricSink`.
- `examples/app-quickstart`: quickstart recording requirement uses
  `ComPolicy`.
- `examples/simulation-suite`: telemetry daemon requirement names COM sinks.
- `examples/suite-2-apps`: telemetry daemon requirement names COM sinks.
- `exec/app-suite`: COM-only suite profile and snapshot requirements use
  `sinks.com`.
- `exec/logging`: composite mirror requirement names `ComLogger`.
- `exec/telemetry`: suite telemetry profile wording becomes COM.
- `logging/composite-logger`: composite member requirement names `ComLogger`.
- `logging/config-api`: validated logger config type names become `Com*`.
- `logging/iceoryx2-logger`: all logger requirements/config/diagnostics/
  spool/worker requirements become COM logger wording; capability path is
  renamed to `logging/com-logger` after archive.
- `logging/log-daemon`: daemon requirements name `ComLogger`.
- `logging/logger-concept`: logger concept/config/diagnostic/flush requirements
  name `ComLogger`.
- `logging/logger-options`: capacity scenario names `ComLogger`.
- `logging/logger-quiescence`: conforming logger list names `ComLogger`.
- `logging/logging-settings`: sink mapping/nesting/primary-sink requirements
  move to `sinks.com`, reject retired `sinks.iceoryx2`, and update schema
  version wording.
- `logging/validated-config`: validated logger config JSON scenarios name
  `ValidatedComLoggerConfig`; frozen schema IDs stay named.
- `metrics/config-api`: validated metric sink type and JSON-dialect
  requirements use `ComMetricSink` names; frozen schema IDs stay named.
- `metrics/iceoryx2-metric-sink`: all sink requirements/config/diagnostics/
  spool/gap requirements become COM metric sink wording; capability path is
  renamed to `metrics/com-metric-sink` after archive.
- `metrics/metrics-daemon`: daemon scenario names `ComMetricSink`.
- `metrics/metrics-settings`: sink member/parser/precedence/schema requirements
  move to `sinks.com`, reject retired `sinks.iceoryx2`, and name schema v2.
- `quality/config-api`: logging nested-policy gate scenario names
  `ValidatedComLoggerConfig`.
- `quality/wide-header-closure`: logger closure requirement/scenarios become
  COM logger wording and use neutral header path.
- `tools/nexigen-metrics-bridge`: bridge sink/logging requirements name
  `ComMetricSink`/`ComLogger` and `sinks.com`.
- `tracing/config-api`: validated trace sink type and JSON-dialect requirements
  use `ComTraceSink` names; frozen schema IDs stay named.
- `tracing/iceoryx2-trace-sink`: all sink requirements/config/diagnostics/
  optional-transport requirements become COM trace sink wording; capability
  path is renamed to `tracing/com-trace-sink` after archive.
- `tracing/tracing-settings`: sink member/parser/schema/rate-limit requirements
  move to `sinks.com`, reject retired `sinks.iceoryx2`, and name schema v2.

## Impact

- **Performance, latency, allocation:** zero production hot-path effect
  (expected 0 ns added, 0 bytes allocated). Class templates, frame layouts and
  publish/receive paths are unchanged; only diagnostic strings and names
  change. Settings loading remains cold path and gains one explicit retired-key
  detection branch before existing parsing; no producer, worker or transport
  code is added. No new `alignas(64)` layout, shard sizing or atomic memory
  ordering is introduced.
- **C++ API/code:** renames 10 public headers, 1 installed definitions-support
  header, their source/JSON units, public types/functions and diagnostic/
  formatter strings; updates all in-repo callers in app, exec, logging, metrics,
  tracing, tools, examples, benchmarks and tests, compile-surface probes and
  contract/spec annotations. No alias header/type survives; `public_headers`
  stays 480 (534 total, 54 detail), `source_cpp` stays 276, modules stay 18,
  CLI stays 22, capabilities stay 249.
- **JSON/contracts:** `sinks.com` replaces `sinks.iceoryx2` in the three
  settings schemas and examples; old keys are diagnosed and rejected rather
  than silently ignored. `logging-config`, `metrics-config` and `tracing-config`
  bump to `@2`; the three sink-config IDs stay frozen (catalog removal is
  forbidden by `json-schema-catalog`) while titles/descriptions are neutral.
  New ADR 0139 records these decisions and names `json-schema-contracts`,
  `json-schema-profiles`, `json-schema-catalog` and `config-api` as required;
  regenerate descriptors, profiles, field coverage, parity fixtures and
  conformance probes.
- **Specs/traceability/records:** 28 existing capability deltas; 3 renamed
  capability directories are relocated after archive
  (`logging/com-logger`, `metrics/com-metric-sink`, `tracing/com-trace-sink`).
  New rejection requirements add 3 requirements and 9 scenarios, taking active
  totals from 1 913/5 880 to 1 916/5 889 while capabilities stay 249; update
  `quality/scenario-map.tsv`, `traceability.tsv`, risk rows, `@scenario`
  bindings, `docs/adr/0139-*.md`, ADR index, `CHANGELOG.md`,
  `docs/architecture.md` Mermaid diagrams, glossary/Russian copies, agent docs,
  articles, generated facts/overview and archive fact records.
- **Gates/registry:** update `quality/config-api.tsv` and
  `cmake/check_config_api.py` (`MODULE_RULES`, fixtures),
  `cmake/header-closure-budget.tsv`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`/release-bar evidence, `cmake/definitions-support.tsv`,
  `cmake/json-free-headers.txt`, tidy baseline, SBOM, install/export lists and
  quality fixtures. Run `openspec validate com-telemetry-neutral-names --strict`,
  JSON schema compatibility/generated/coverage/enforcement gates, config-api
  gate, traceability/scenario/doc gates, quality gates, both coverage tiers and
  the sequential eight-cell test matrix with `-j 64`.
- **Dependencies/systems:** no new external dependency; no change to backend
  selection, packaging linkage, wire/service identity or raw-iox2 test scope.
