# Tasks

Metrics config encapsulation/validated construction, capacity grouping,
centralized invariants, provider/daemon/sink integration, three JSON schema
registrations, guardrail rows/docs/tests/traceability and generated artifacts:
no runtime output/behavior/hot-path change, no new public header/module/target/
CLI/`source_cpp`, no `metrics-config`/`metrics.json` schema change, no
placement field rename, no threshold/floor lowering. Depends on
`config-api-guardrail`; implement after it (rebase `expected-facts.tsv` `before`
to then-current facts when archiving predecessor). Heavy builds/tests/coverage
run sequentially with `-j 64`; full matrix is deferred to the final
`app-settings-validation` wave. Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm current baseline (before predecessor: 19 modules, 630 headers
  577+53, 274 `source_cpp`, 23 CLI, 231 capabilities, 1 848 requirements,
  5 584 scenarios, 112 ADRs, 404 archived changes; 19 schemas/13 contracts;
  scenario map 2 746/5 584=49.18 %). After `config-api-guardrail` lands, expected
  `before` is 232 capabilities/1 852 requirements/5 600 scenarios/113 ADRs/
  405 archived changes; rebase expected-facts accordingly. Confirm facts match
  and clean tree.
- [x] 0.2 Inventory metrics config fields/JSON keys/defaults/invariants from
  `metric_provider_config.cpp` (`validate`/`registry_block_bytes`/JSON),
  `metric_daemon_config.hpp/.cpp`, `iceoryx2_metric_sink_config.hpp/.cpp`,
  provider template/private constructors (`metric_provider.hpp`), sink
  constructor, metricsd loader/main, bridge derivation/callers/tests; list
  callers for capacity field migration to `capacity`; capture diagnostic order
  and `to_string` text.

## 1. Grouping, validated types and centralized validation

- [x] 1.1 Add `MetricCapacityConfig` in existing
  `metric_provider_config.hpp` grouping 8 capacity fields; refactor
  `MetricProviderConfig` to `capacity` (remove flat duplicates) preserving
  defaults, `to_string()` spelling/order and flat JSON keys (`max_meters` ...
  `max_observable_counters`) via mapping in `metric_provider_config.cpp`.
  Migrate callers/tests/bridge derivation to `cfg.capacity.*`.
- [x] 1.2 Add immutable `ValidatedMetricProviderConfig`,
  `ValidatedMetricDaemonConfig`, `ValidatedIceoryx2MetricSinkConfig` + factories
  `make_validated_*_config` in existing owner headers (private storage/ctors,
  read-only accessors, `to_string`, no public fields/setters, no new headers).
- [x] 1.3 Create private `src/metrics/metric_config_validation.hpp` with shared
  provider capacity/interval/placement, daemon service/storage/thread, sink
  service/app-id/run-scope rules preserving existing errors/precedence; wire
  factories and legacy `validate()` compatibility methods; add factory
  equivalence tests (valid/invalid/order/atomicity, capacity JSON roundtrip,
  diagnostics/to_string).

## 2. Provider/daemon/sink integration

- [x] 2.1 Add `MetricProvider` validated-config constructor overloads
  (public template + private SinkBinding/DiagnosticBinding path); validated
  ctor uses accessors without re-running config invariants; raw `MetricProviderConfig`
  overloads validate through factory and preserve failure behavior; update
  bridge `derive_provider_config` caller to validate. Preserve registry
  allocation/worker/error behavior.
- [x] 2.2 Update `tools/nexigen-metricsd`: `load_config` parses JSON/validates
  through factory into `ValidatedMetricDaemonConfig`; session/banner/flush use
  accessors; preserve missing-file `SystemError`, malformed/invalid
  `InvalidArgument` and exit behavior.
- [x] 2.3 Add `Iceoryx2MetricSink` validated-config constructor overload; raw
  constructor delegates via factory; preserve validation behavior/errors and
  sink setup. Ensure `JsonFileMetricSinkConfig` remains settings DTO.

## 3. JSON schemas, generated validation and coverage

- [x] 3.1 Add three catalog rows (`metric-provider-config`,
  `metric-daemon-config`, `iceoryx2-metric-sink-config`) to
  `quality/json-schemas.tsv` (version 1, owner metrics, kind config, ADR 0115);
  create draft 2020-12 schema files under `schemas/config/` matching JSON
  keys/types/bounds/`additionalProperties: true`; add valid/invalid examples
  under `schemas/examples/<schema>/`.
- [x] 3.2 Add 3 `partial` profile rows to `quality/json-schema-profiles.tsv`;
  regenerate generator outputs (`src/metrics/generated/json_schema_validation.hpp`,
  production/test manifests); integrate generated structural validation in
  metrics config `.cpp`/daemon JSON parsing before projection/factory with
  consumed results; verify drift/compatibility/generated/enforcement gates.
- [x] 3.3 Extend `quality/json-schema-field-coverage.tsv`, probe registry and
  field-coverage/parity fixtures with emitter/parser/parser-partial rows for
  all three schema properties; update conformance/parity tests; measure counts
  for ADR 0115; verify schema/field-coverage/enforcement gates.

## 4. Guardrail, capability, traceability, ADR/docs and closeout

- [x] 4.1 Add metrics raw/validated rows and module rules to
  `quality/config-api.tsv` and `check_config_api.py` (required nested capacity,
  forbidden flat capacity fields, validated factory checks) + fixture tests;
  verify gate report covers logging+metrics types/members/validated counts.
- [x] 4.2 Add traceability/risk rows for `metrics/config-api` (`standard`, floor
  100.0, 20/20 bound) and `@scenario metrics/config-api#...` annotations for
  all 20 scenarios; verify `openspec validate metrics-config-validation
  --strict` and `openspec validate --specs --strict` (233/0 after archive).
- [x] 4.3 Add ADR 0115 (`0115-metrics-config-api.md`, Accepted, 2026-12-26),
  docs/agents/metrics-config-api.md, update metrics specs/docs, quality-gates,
  architecture, thread-management/observability docs, glossaries, CHANGELOG;
  append amendments and close facts.
- [x] 4.4 Archive closeout: archive change, regenerate scenario map/floors
  (verify 5 620 scenarios; 70 gates; risk floors for all 233 capabilities),
  refresh facts twice; verify facts modules 19, headers 630 (577+53),
  `source_cpp` 274, CLI 23, capabilities 233, requirements 1 857, scenarios
  5 620, ADRs 114, archived 406; amend predecessors; verify facts archived.
- [x] 4.5 Run sequential verification: `openspec validate ... --strict`,
  `--specs --strict`, `--archived --strict`; `check_config_api --report`;
  `check_json_schema_compatibility --report` (22 schemas, config 18,
  migration_candidates=0); `check_json_contract_generated --report`;
  `check_json_schema_field_coverage --report`;
  `check_json_schema_enforcement --report`; fixture tests; metrics/bridge/
  daemon tests; quality gates; `scripts/validate.sh --tier ci --j 64`; both
  coverage tiers `-j 64`; all PASS, no generated logs committed; the full
  eight-cell test matrix is deferred to the final `app-settings-validation`
  wave;
  verify failure modes in temp copy (bad capacity grouping, factory accepts
  invalid, schema drift, uncovered property, ignored parser validation, missing
  guardrail row) fail closed; clean `git status`.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
