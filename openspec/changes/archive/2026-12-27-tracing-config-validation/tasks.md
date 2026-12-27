# Tasks

Tracing config validated construction, centralized invariants, provider/daemon/
sink integration, three JSON schema registrations, guardrail rows/docs/tests/
traceability and generated artifacts: no runtime output/behavior/hot-path
change, no new public header/module/target/CLI/`source_cpp`, no `tracing-config`
schema/platform-contract change, no placement renames, no threshold/floor
lowering. Requires `config-api-guardrail` and should land after
`metrics-config-validation`; rebase `expected-facts.tsv` `before` to
then-current facts at each predecessor archive. Heavy builds/tests/coverage
run sequentially with `-j 64`; full matrix is deferred to the final
`app-settings-validation` wave. Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm current baseline and expected cumulative facts (before
  predecessor waves: 231 caps/1 848 reqs/5 584 scenarios/112 ADRs/404 archives;
  after metrics+guardrail when implementing this wave, expected `before` =
  233/1 857/5 620/114/406; after this wave 234/1 862/5 640/115/407). Confirm
  clean tree and facts.
- [x] 0.2 Inventory tracing config fields/defaults/invariants/JSON keys from
  `tracer_provider_config.hpp`, `trace_daemon_config.hpp/.cpp`,
  `iceoryx2_trace_sink_config.hpp`, `src/tracing/record_format.cpp`,
  `tracing_settings.cpp` validation tables, `tracer_provider.hpp` ctor paths,
  `tools/nexigen-traced/main.cpp`/`trace_daemon_session.hpp`, sink ctor and
  tests; determine exact provider validation rules/accepted boundary values and
  failure behavior of noexcept provider constructors without changing runtime
  behavior.

## 1. Validated types and centralized invariants

- [x] 1.1 Add immutable `ValidatedTracerProviderConfig`,
  `ValidatedTraceDaemonConfig`, `ValidatedIceoryx2TraceSinkConfig` + factories
  in existing owner headers (private fields/ctors, read-only accessors,
  `to_string`, no public data members/setters, no new headers).
- [x] 1.2 Create private `src/tracing/tracing_config_validation.hpp` with
  single authority for provider (`max_tracers` bounds/rate pair/poll/
  background_cpus), daemon (names/interval/ring/dir/dumps/bg thread) and sink
  (service ≤250/run-scope/app_id) rules preserving existing `validate()`/Status
  behavior; wire factories and legacy validate wrappers; add equivalence tests
  (valid/invalid/boundary/order/atomicity/diagnostics).
- [x] 1.3 Add provider constructor validation-path behavior that preserves
  current noexcept semantics for raw configs while validated constructors skip
  revalidation; document compatibility.

## 2. Provider/daemon/sink integration

- [x] 2.1 Add `TracerProvider` validated-config constructor overloads
  (template/public and private `SinkBinding` paths) using accessors; raw
  `TracerProviderConfig` overloads validate through factory and preserve
  current behavior/defaults; update app telemetry core caller paths as needed
  without changing behavior.
- [x] 2.2 Update `tools/nexigen-traced`: `load_config` parses JSON and returns
  validated daemon config via factory; session/start consume validated
  accessors while preserving errors/exit codes; raw config compatibility for
  tests if needed.
- [x] 2.3 Add `Iceoryx2TraceSink` validated-config constructor overload; raw
  ctor delegates via factory; preserve validation/start errors. Leave
  `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` as DTOs.

## 3. JSON schemas, generated validation and coverage

- [x] 3.1 Register `tracer-provider-config`, `trace-daemon-config`,
  `iceoryx2-trace-sink-config` in `quality/json-schemas.tsv` (version 1, owner
  tracing, kind config, ADR 0116); create schema files under `schemas/config/`
  matching JSON keys/types/bounds/legacy accepted keys/additionalProperties and
  golden valid/invalid examples.
- [x] 3.2 Add 3 `partial` profiles; regenerate generator outputs
  (`src/tracing/generated/json_schema_validation.hpp` + manifests); integrate
  generated structural validation in tracing config cpp/daemon JSON parsers
  before projection/factory with consumed results; verify drift/compat/
  generated/enforcement gates.
- [x] 3.3 Extend field coverage manifest/probe registry/fixtures for all
  emitter/parser/parser-partial paths of three schemas; extend conformance/
  parity tests; measure counts for ADR 0116; verify compatibility (config
  count +3, `tracing-config` unchanged, `migration_candidates=0`).

## 4. Guardrail, capability, traceability, docs and closeout

- [x] 4.1 Add tracing raw/validated rows and module rules to unified
  `quality/config-api.tsv`/`check_config_api.py` (+fixture tests); verify
  logging+metrics+tracing report counts and all checks.
- [x] 4.2 Add traceability/risk rows `tracing/config-api` (`standard`, floor
  100.0, 20/20 bound) and annotations for all 20 scenarios; verify
  `openspec validate tracing-config-validation --strict` and
  `openspec validate --specs --strict`.
- [x] 4.3 Add ADR 0116 (`0116-tracing-config-api.md`), docs/agents/
  tracing-config-api.md, update tracing specs/docs/architecture/quality-gates/
  thread docs/glossaries/CHANGELOG; append amendments and close facts.
- [x] 4.4 Archive closeout: archive change, regenerate scenario map/floors
  (5 640 scenarios; 70 gates; risk floors for all 234 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 234, requirements 1 862, scenarios 5 640, ADRs 115, archived
  407; amend predecessors and verify.
- [x] 4.5 Run sequential verification: openspec validations; config API gate;
  schema compatibility/generated/field-coverage/enforcement gates (19 -> +3
  per wave cumulative count); tracing/daemon/conformance tests; quality gates;
  `scripts/validate.sh --tier ci --j 64`; both coverage tiers `-j 64`; the
  full eight-cell test matrix is deferred to the final
  `app-settings-validation` wave; temp-copy negative tests
  (invalid provider/daemon/sink config accepted, factory drift, schema drift,
  uncovered path, ignored generated validation, missing guardrail row);
  clean `git status`; no generated logs committed.

Archive facts amended in `amendment.md`.
