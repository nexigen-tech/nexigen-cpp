# Tasks

Uniform validated `TelemetrySpoolConfig` construction, centralized invariants,
validated `TelemetrySpool::open`/callers, one JSON schema registration,
unified guardrail rows/docs/tests/traceability and generated artifacts: no
spool format/runtime/default/hot-path change, no new public header/module/
target/CLI/`source_cpp`, no threshold/floor lowering. Requires
`config-api-guardrail`; land after metrics/tracing/chrono waves (before final
`app-settings-validation`). Rebase `expected-facts.tsv` `before` at each
predecessor archive; full eight-cell matrix remains deferred to final
`app-settings-validation`. Heavy builds/tests/coverage sequentially with
`-j 64`. Do not touch unrelated dirty files.

## 0. Baseline

- [x] 0.1 Confirm current baseline and cumulative expected facts (before
  predecessors: 231 caps/1 848 reqs/5 584 scenarios/112 ADRs/404 archives; if
  implemented after guardrail+metrics+tracing+chrono, expected `before` =
  235/1 867/5 660/116/408; after this wave 236/1 871/5 676/117/409). Confirm
  clean tree/facts. Inventory spool config fields/invariants, JSON behavior,
  `TelemetrySpool::open` callers and tests.

## 1. Validated type, invariants and open integration

- [x] 1.1 Add `ValidatedTelemetrySpoolConfig` + `make_validated_telemetry_spool_config`
  in existing `telemetry_spool_config.hpp` (private storage/ctor, read-only
  accessors, `to_string`, no public fields/setters, no new public header).
- [x] 1.2 Centralize path/max_bytes/worker_thread invariants shared by factory
  and legacy `validate()` preserving errors/precedence; leave `to_json`/`from_json`
  behavior and semantic-vs-structural separation unchanged; add factory
  equivalence/immutability/diagnostic tests.
- [x] 1.3 Add `TelemetrySpool::open(const ValidatedTelemetrySpoolConfig&)`
  overload using accessors; raw overload validates via factory and preserves
  error/degraded behavior. Migrate spool config builders in logging/metrics/
  tracing sinks, metrics bridge, chronod, phmd, sm and tests to validated
  factory/open where natural; preserve runtime/spool format behavior.

## 2. JSON schema, generated validation and coverage

- [x] 2.1 Register `telemetry-spool-config` in `quality/json-schemas.tsv`
  (version 1, owner com, kind config, ADR 0118); create schema/examples for
  current JSON dialect matching parser acceptance/strictness.
- [x] 2.2 Add `partial` profile; regenerate generator outputs including
  `src/com/generated/json_schema_validation.hpp` and manifests; integrate
  generated structural validation in `src/com/telemetry_spool_config.cpp`
  before projection/factory with consumed results; verify drift/compat/
  generated/enforcement gates.
- [x] 2.3 Extend field-coverage manifest/probe registry/fixtures for all
  emitter/parser/parser-partial paths; extend conformance/parity tests; measure
  counts for ADR 0118; verify `migration_candidates=0` and platform contracts
  unchanged.

## 3. Guardrail, capability, traceability, ADR/docs and closeout

- [x] 3.1 Add com raw/validated rows/rules to unified `quality/config-api.tsv`/
  `check_config_api.py` (+fixture tests); verify logging+metrics+tracing+chrono+
  com report counts and all checks.
- [x] 3.2 Add traceability/risk rows `com/spool-config-api` (`standard`, floor
  100.0, 16/16 bound) and annotations for all 16 scenarios; verify
  `openspec validate com-spool-config-validation --strict` and
  `openspec validate --specs --strict`.
- [x] 3.3 Add ADR 0118 (`0118-com-spool-config-api.md`), docs/agents/
  com-spool-config-api.md, update com/telemetry-spool/logging/metrics/tracing/
  bridge specs/docs/architecture/quality-gates/glossaries/CHANGELOG; append
  amendments and close facts.
- [x] 3.4 Archive closeout: archive change, regenerate scenario map/floors
  (5 676 scenarios; 70 gates; risk floors for all 236 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 236, requirements 1 871, scenarios 5 676, ADRs 117, archived
  409; amend predecessors and verify.
- [x] 3.5 Run sequential verification: openspec validations; config API gate;
  schema compatibility/generated/field-coverage/enforcement gates; spool/sink/
  bridge/chronod/phmd/sm tests; quality gates; `scripts/validate.sh --tier ci
  --j 64`; both coverage tiers `-j 64`; temp-copy negative tests (invalid spool
  config accepted, factory drift, schema drift, uncovered path, ignored
  validation, missing guardrail row) fail closed; clean `git status`; no
  generated logs committed. Full eight-cell matrix is run only in the final
  `app-settings-validation` wave.

Archive facts amended in `amendment.md`.
