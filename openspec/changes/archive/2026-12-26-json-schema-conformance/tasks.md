# Tasks

Schema-to-C++ generator, shared Python/C++ validation engine, tool-test-only
conformance targets, four remaining schemas, legacy platform-contract row
migration, gates/docs/traceability and generated artifacts only: no existing
payload/field/default/route/event/parser-acceptance change, no production
schema dependency or public header/target/CLI/module change, no threshold/floor
lowering. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md). Do not touch unrelated
dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 90f278f4` (after
  `json-schema-contracts` and `coverage-debt-wave5`): 19 modules, 633 headers
  (580 public + 53 detail), 274 `src/` `.cpp`, 23 CLI tools, 226 capabilities,
  1 823 requirements, 5 469 scenarios, 107 ADRs, 399 archived changes;
  scenario map 2 631 / 5 469 = 48.11 % (70 gates + 226 risk floors); 13
  platform contracts; 11 JSON schemas at `schemas_version 1` (32 valid / 48
  invalid examples, `migration_candidates=0`); host facts 71 v1; host metrics
  87 v1. Confirm `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/json-schema-conformance` passes.
- [x] 0.2 Extract the shared Python engine contract and capture current
  behavior: catalog/schema metadata rules, supported keyword subset and
  validator accept/reject/path semantics from
  `cmake/check_json_schema_compatibility.py`; enumerate all production
  emitters/parsers for the 11 existing schemas plus `chrono.json`,
  `supervision.json`, `application.json` and probe config; identify which
  adapters are COM-free vs COM/observe-gated; record probe/config schema
  details (including `config_version`) and example inventory in ADR 0109.

## 1. Shared Python engine and generator

- [x] 1.1 Extract `cmake/json_schema_engine.py` (stdlib-only) containing
  catalog/schema metadata validation, allowed-keyword/`$defs`/local-ref checks,
  the subset instance validator with deterministic `(path, keyword)` failure
  reporting, example discovery and compatibility-diff helpers; refactor
  `cmake/check_json_schema_compatibility.py` to import it (no duplicate local
  validator; existing fixture tests and behavior stay green).
- [x] 1.2 Implement `cmake/generate_json_schema_contracts.py` with `--root`,
  `--write`, `--check`, `--report`: load catalog+schema files through the
  shared engine, validate complete input before writing, emit
  `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
  (stable descriptor tables in `nexigen::tools::contracts`) and
  `tools/json-contracts/generated/json_schema_descriptors.tsv` (manifest with
  hashes/counts); deterministic bytes, no timestamps/paths; `--check` compares
  committed outputs and exits non-zero naming stale schema/file; malformed
  schema or unsupported keyword writes nothing.
- [x] 1.3 Fix the shared Python/C++ validation semantics and parity fixture
  contract: document supported keywords and first-failure path/keyword rules
  in `docs/agents/json-schema-conformance.md`; create shared parity fixtures
  under `tests/contracts/fixtures/parity/` with manifest mapping fixture ->
  schema -> expected result/path/keyword covering types, properties, required,
  additionalProperties bool/object, enum/const, oneOf/anyOf/allOf,
  `$defs`/`$ref`, bounds, lengths, patterns, items/prefixItems and nested
  errors. Add `tests/quality/json_schema_engine_test.py` exercising the Python
  engine and parity oracle.

## 2. Tool-only conformance support and real-emitter tests

- [x] 2.1 Create `tools/json-contracts/CMakeLists.txt` defining build-tree-only
  STATIC `nexigen_json_contract_support` (alias `nexigen::tools::contracts`)
  with include dir `tools/json-contracts/include`, linking only `nexigen_core`
  and `nlohmann_json::nlohmann_json`; add it from top-level `CMakeLists.txt`
  before tests when `NEXIGEN_BUILD_TESTS`; no install rules, no
  `include/nexigen/` public headers, no module rank; update rule 3.7 and
  `check_layering_review_rules`/docs as needed.
- [x] 2.2 Implement `tools/json-contracts/include/nexigen/tools/contracts/json_schema_validator.hpp`
  and `tools/json-contracts/src/json_schema_validator.cpp`: bounded subset
  validator over generated descriptor tables using `nlohmann::json`, matching
  Python engine decisions and failing path/keyword semantics; verify against
  parity fixtures in C++.
- [x] 2.3 Add conformance adapters + tests:
  - `tests/contracts/json_schema_conformance_test.cpp` (CTest
    `nexigen_json_schema_conformance_tests`; build when tests enabled,
    COM-free-compatible config contracts including suite manifest, logging/
    metrics/tracing/recorder configs, chrono/supervision/application configs,
    metrics-bridge config and parity fixtures; conditionally include COM-only
    adapters only when available);
  - `tools/nexigen-observe/tests/json_schema_conformance_test.cpp` (CTest
    `nexigen_observe_json_schema_conformance_tests`; built with observe;
    covers ObserveEnvelope/ApiError routes/errors, all 8 SSE events,
    HostSnapshot, UI preference profile, ObserveConfig and probe config as
    available; exec/COM config emitters/parsers are covered by the
    COM-free-compatible conformance target built in both COM and COM-free
    configurations).
  Adapters call real production emitters/parsers, validate actual emitted JSON
  against generated descriptors, check strict parsers accept valid/reject
  invalid home examples and lenient parsers accept extra fields where
  `additionalProperties: true`, and report schema id/emitter/path on failure.
  No production target includes or links `nexigen_json_contract_support`.

## 3. Remaining schemas and legacy contract migration

- [x] 3.1 Add catalog rows + draft 2020-12 schema files + examples for
  `chrono-config`, `supervision-config`, `application-config` and
  `probe-config` (all version 1, `stable`, ADR 0109, consumers/owners per
  design D4; `schemas/config/{chrono,supervision,application,probe}-config.schema.json`);
  derive from current emitters/parsers, keep strictness matching current
  parsers, add valid/invalid examples (with `.expect.json` where useful).
- [x] 3.2 Migrate `metrics-bridge-config`: update schema file
  `x-nexigen-schema` to `metrics-bridge-config@2` (payload shape unchanged);
  update catalog row version 1 -> 2 and adr -> 0109; update
  `quality/platform-contracts.tsv` row `metrics-bridge-config` to version 2,
  source `schemas/config/metrics-bridge-config.schema.json`, marker exact
  literal `"x-nexigen-schema": "metrics-bridge-config@2"`, ADR
  `0109-json-schema-conformance.md`; keep `json-schema-catalog` row unchanged
  (v1, `schemas_version 1`, ADR 0107); verify contracts stay 13 and
  `check_json_schema_compatibility.py --report` reports 15 schemas and
  `migration_candidates=0`.
- [x] 3.3 Regenerate descriptor header/manifest after schema additions and
  migration; add conformance probes/examples and test bindings for the four
  new schemas and migrated metrics-bridge schema.

## 4. Drift gate, capability, traceability and tests

- [x] 4.1 Add `cmake/check_json_contract_generated.py` (`--root`, `--report`)
  wrapping generator `--check` + manifest/descriptor/catalog parity + report
  counts; add fixture test
  `tests/quality/json_contract_generated_gate_test.py` covering deterministic
  regeneration, stale header/manifest, hand-edited descriptors, unsupported
  keyword, non-local ref, metadata drift and valid tree; register
  `nexigen_json_contract_generated_gate` and
  `nexigen_json_contract_generated_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_json_contract_generated` to
  `cmake/quality_gate_runner.py`.
- [x] 4.2 Add `quality/json-schema-conformance` rows to
  `quality/traceability.tsv` (generator gate/selftest, engine test,
  conformance tests, observe/ui-static, relevant config/manifest tests) and
  `quality/traceability-risk.tsv` (`standard`, floor `100.0`, reason
  schema-first generated descriptors and real-emitter conformance; measured
  24/24 bound). Annotate tests with `@scenario
  quality/json-schema-conformance#<heading>` for all 24 scenarios. Verify
  `openspec validate json-schema-conformance --strict` and
  `openspec validate --specs --strict` (226/0 before archive).

## 5. Rules, ADR and documentation

- [x] 5.1 Extend rule 8.7 (or add adjacent 8.8) in
  `docs/agents/architecture-rules.md` requiring generated descriptor freshness,
  Python/C++ parity fixtures and a real-emitter/parser conformance probe for
  registered JSON schemas; add AGENTS pointer; add
  `docs/agents/json-schema-conformance.md` (generator/descriptor layout,
  supported subset parity, adapter/probe authoring, regeneration workflow,
  migration procedure, review checklist) and update
  `docs/agents/json-schemas.md` review/migration steps.
- [x] 5.2 Add `docs/adr/0109-json-schema-conformance.md` (Accepted,
  2026-12-26) recording baseline inventory, generator/engine/conformance
  architecture, four new schemas, `metrics-bridge-config` v2 migration,
  rejected alternatives and verification; ADR must mention `platform-contracts`,
  `json-schema-contracts` and the schema ids `metrics-bridge-config`,
  `chrono-config`, `supervision-config`, `application-config`, `probe-config`;
  add its row to `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 107 -> 108 (after stays 108).
- [x] 5.3 Update `docs/agents/platform-contracts.md` (`metrics-bridge-config`
  v2 schema source/marker), `docs/agents/quality-gates.md` (gate table/current
  state, 13 contracts, 15 schemas), `docs/architecture.md`, `docs/observe.md`,
  `docs/exec-manifest.md`, `CHANGELOG.md` Unreleased entry, glossaries where
  useful, sync overview counts and regenerate
  `docs/project-overview-rus.doc`.

## 6. Archive closeout and verification

- [x] 6.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `quality/json-schema-conformance` capability with 5 requirements / 24
  scenarios); regenerate `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 493 scenarios, 24 new scenarios bound, 70 gates and risk floors
  equal to all 227 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 226 -> 227, requirements 1 823 ->
  1 828, scenarios 5 469 -> 5 493, ADRs 107 -> 108, archived changes 399 ->
  400; verify `docs/adr/README.md` lists all 108 ADRs and `openspec list` has
  no active change from this work.
- [x] 6.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 227`, `requirements: 1828`,
  `scenarios: 5493`, `adrs: 108`, `archived_changes: 400`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 6.3 Run verification sequentially:
  `openspec validate json-schema-conformance --strict`;
  `openspec validate --specs --strict` (227/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`;
  `python3 tests/quality/json_contract_generated_gate_test.py`;
  `python3 tests/quality/json_schema_engine_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (13
  contracts, `metrics-bridge-config` v2);
  `python3 cmake/check_host_metrics_catalog.py --root . --report`;
  `python3 cmake/check_host_facts.py --root . --report`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_layering.py`; `check_public_surface`,
  `check_build_budget`, `check_docs_links`, `check_json_free`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify failure modes
  (stale generated header/manifest, hand-edited descriptor, unsupported
  keyword, non-local ref, metadata drift, Python/C++ parity mismatch, strict
  parser accepting invalid schema doc, lenient parser rejecting extra field,
  emitter producing schema-invalid JSON) fail closed; leave repository clean of
  scratch files.
- [x] 6.4 Because CMake targets/tests change, run `scripts/validate.sh --tier
  ci --j 64`, targeted CTests including
  `nexigen_json_schema_conformance_tests`,
  `nexigen_observe_json_schema_conformance_tests`,
  `nexigen_json_contract_generated_gate`,
  `nexigen_json_contract_generated_gate_selftest`,
  `nexigen_json_schema_compatibility_gate`,
  `nexigen_json_schema_compatibility_gate_selftest`, both coverage tiers with
  `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 6.5 After archive re-run `check_json_schema_compatibility.py --report`,
  `check_json_contract_generated.py --report`,
  `check_contract_compatibility.py --report`,
  `check_host_metrics_catalog.py --report`, `check_host_facts.py --report`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
