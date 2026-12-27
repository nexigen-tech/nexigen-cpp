# Tasks

Chrono config validated construction, centralized invariants, provider/chronod
integration, two JSON schema registrations, guardrail rows/docs/tests/
traceability and generated artifacts: no runtime output/behavior/hot-path
change, no new public header/module/target/CLI/`source_cpp`, no `chrono-config`
schema/platform-contract change, no threshold/floor lowering. Requires
`config-api-guardrail`; should land after `metrics-config-validation` and
`tracing-config-validation`; rebase `expected-facts.tsv` `before` to
then-current facts at each predecessor archive. Heavy builds/tests/coverage
run sequentially with `-j 64`; full matrix is deferred to the final
`app-settings-validation` wave. Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm current baseline and expected cumulative facts (before
  predecessors: 231 caps/1 848 reqs/5 584 scenarios/112 ADRs/404 archives;
  after guardrail+metrics+tracing when implementing this wave, expected
  `before` = 234/1 862/5 640/115/407; after this wave 235/1 867/5 660/116/408).
  Confirm clean tree and facts.
- [x] 0.2 Inventory chrono provider/daemon fields/defaults/invariants/JSON
  keys from `provider_config.hpp/.cpp`, `settings.cpp`, `worker.hpp`/
  `provider.hpp`, `time_base_daemon_config.hpp/.cpp` (`valid_config`/parser/
  loader), `chronod/main.cpp`/`chronod_telemetry.hpp`, tests; determine exact
  currently accepted bounds/error codes and legacy key behavior (`core_mask`,
  deprecated recorder path, etc.); capture diagnostics/to_string outputs.

## 1. Validated types and centralized invariants

- [x] 1.1 Add immutable `ValidatedProviderConfig` and
  `ValidatedTimeBaseDaemonConfig` + factories in existing owner headers
  (private fields/ctors, read-only accessors, `to_string`, no public data
  members/setters, no new headers).
- [x] 1.2 Create private `src/chrono/chrono_config_validation.hpp` with single
  authority for provider (worker_thread/interval/kind) and daemon
  (publish/holdover/time-sync/spool/threads/domains) rules preserving existing
  `valid_config`/parser/worker behavior and codes; wire factories and legacy
  compatibility helpers; add equivalence tests (valid/invalid/boundary/
  domains/legacy JSON/atomicity/diagnostics).

## 2. Provider/chronod integration

- [x] 2.1 Add `chrono::Provider` validated-config constructor overloads
  (template/public + private `SinkBinding`); validated path uses accessors
  without config revalidation; raw `ProviderConfig` overloads validate through
  factory and preserve existing constructor behavior/defaults; update callers
  to validated path where natural.
- [x] 2.2 Update `nexigen-chronod` loading/start path to obtain and consume
  `ValidatedTimeBaseDaemonConfig` via factory (`load_validated_time_base_daemon_config`
  helper or load+factory) before applying threads/telemetry/history/spool/mlock;
  preserve CLI flags, error codes/messages and best-effort/required behavior;
  update `chronod_telemetry`/time-base publisher access as needed.
- [x] 2.3 Verify `load_chrono_settings`/`apply_to` mapping remains compatible
  and produces configs accepted unchanged by the provider factory; leave
  `HardwareDomainConfig` raw nested value with domains validated/copied by
  daemon factory.

## 3. JSON schemas, generated validation and coverage

- [x] 3.1 Register `chrono-provider-config` and `time-base-daemon-config` in
  `quality/json-schemas.tsv` (version 1, owner chrono, kind config, ADR 0117);
  create schema files under `schemas/config/` matching current JSON keys/types/
  bounds/legacy `core_mask`/additionalProperties; add valid/invalid golden
  examples.
- [x] 3.2 Add 2 `partial` profiles; regenerate generator outputs
  (`src/chrono/generated/json_schema_validation.hpp` + manifests); integrate
  generated structural validation in chrono config cpp/daemon JSON loader
  before projection/factory with consumed results; verify drift/compat/
  generated/enforcement gates.
- [x] 3.3 Extend field coverage manifest/probe registry/fixtures for all
  emitter/parser/parser-partial paths of two schemas; extend conformance/parity
  tests (legacy provider `core_mask`, domains); measure counts for ADR 0117;
  verify compatibility (`chrono-config` unchanged, `migration_candidates=0`).

## 4. Guardrail, capability, traceability, docs and closeout

- [x] 4.1 Add chrono raw rows (`ProviderConfig`, `TimeBaseDaemonConfig`,
  `HardwareDomainConfig`) and validated rows/rules to unified
  `quality/config-api.tsv`/`check_config_api.py` (+fixture tests); verify
  logging+metrics+tracing+chrono report covers all types/members.
- [x] 4.2 Add traceability/risk rows `chrono/config-api` (`standard`, floor
  100.0, 20/20 bound) and `@scenario` annotations for all 20 scenarios; verify
  `openspec validate chrono-config-validation --strict` and
  `openspec validate --specs --strict`.
- [x] 4.3 Add ADR 0117 (`0117-chrono-config-api.md`), docs/agents/
  chrono-config-api.md, update chrono specs/docs/architecture/quality-gates/
  thread docs/glossaries/CHANGELOG; append amendments and close facts.
- [x] 4.4 Archive closeout: archive change, regenerate scenario map/floors
  (5 660 scenarios; 70 gates; risk floors for all 235 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 235, requirements 1 867, scenarios 5 660, ADRs 116, archived
  408; amend predecessors and verify.
- [x] 4.5 Run sequential verification: openspec validations; config API gate;
  schema compatibility/generated/field-coverage/enforcement gates; chrono/
  chronod/clock tests; quality gates; `scripts/validate.sh --tier ci --j 64`;
  both coverage tiers `-j 64`; the full eight-cell test matrix is deferred to
  the final `app-settings-validation` wave; temp-copy negative tests
  (invalid provider/daemon configs accepted, factory drift, JSON schema drift/
  legacy key rejected, uncovered path, ignored validation, missing guardrail
  row); clean `git status`; no generated logs committed.

Archive facts amended in `amendment.md`.
