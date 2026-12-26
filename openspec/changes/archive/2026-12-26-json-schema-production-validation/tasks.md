# Tasks

Private generated production validators, production parser integration,
field-coverage manifest/gate/probes, tests/docs/traceability and generated
artifacts only: no schema/catalog version or field change, no public header/
target/CLI/module change, no `source_cpp` addition, no payload/default/
diagnostic/acceptance behavior change beyond schema enforcement matching
current schemas, no threshold/floor lowering. Heavy builds/tests/coverage/
matrix must run sequentially with `-j 64`; never run heavy jobs concurrently
(AGENTS.md). Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 8aaa0dd2` (after
  `json-schema-conformance`): 19 modules, 633 headers (580 public + 53 detail),
  274 `src/` `.cpp`, 23 CLI tools, 227 capabilities, 1 828 requirements, 5 493
  scenarios, 108 ADRs, 400 archived changes; scenario map 2 655 / 5 493 =
  48.33 % (70 gates + 227 risk floors); 13 platform contracts; 15 JSON
  schemas at `schemas_version 1` (41 valid / 68 invalid examples,
  `migration_candidates=0`); generated descriptors 849 nodes / 631 fields /
  299 required; parity corpus 75 files / 76 manifest rows. Confirm
  `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/json-schema-production-validation`
  passes.
- [x] 0.2 Inventory exact production parser entry points/TUs for the 11
  `config` schemas: `ObserveConfig::from_json_strict`
  (`tools/nexigen-observe/src/model/config.cpp`), probe config
  (`tools/nexigen-probe/src/probe_config_json.cpp`), exec suite manifest/
  metrics-bridge/recorder configs, logging/metrics/tracing/chrono
  settings loaders, app supervision/application settings loaders. Capture
  current valid/invalid behavior and diagnostics via existing tests and
  conformance examples; verify schema strictness matches each parser
  (`additionalProperties`, defaults, types, bounds) so validation preserves
  acceptance. Identify the 11 config schemas and 4 outbound-only schemas for
  coverage directions.

## 1. Generator: private production headers and manifest

- [x] 1.1 Extend `cmake/generate_json_schema_contracts.py` to emit owner-grouped
  private headers (`src/exec/generated/json_schema_validation.hpp`,
  `src/logging/generated/...`, `src/metrics/generated/...`,
  `src/tracing/generated/...`, `src/chrono/generated/...`,
  `src/app/generated/...`,
  `tools/nexigen-observe/src/generated/json_schema_validation.hpp`,
  `tools/nexigen-probe/src/generated/json_schema_validation.hpp`) containing
  compact descriptor tables and bounded non-throwing
  `validate_<schema>(const nlohmann::json&, ValidationFailure&) noexcept`
  functions for the 11 config schemas; deterministic bytes, no timestamps/
  host paths; header includes only `<nlohmann/json.hpp>`/standard headers and
  stays private (`src/`/tool-local, never installed). Keep test-support
  outputs unchanged in path/semantics.
- [x] 1.2 Emit `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  (`# production_descriptors 1`, owner/schema/version/header/symbol/nodes/
  fields/required/sha256, sorted deterministically); ensure generator writes
  nothing at all on any invalid schema/keyword/metadata/ref input and
  `--check` compares all test + production generated outputs naming stale
  owner/schema/file.
- [x] 1.3 Extend `cmake/check_json_contract_generated.py` to cover production
  outputs/manifest and validate owner/header/symbol consistency with catalog;
  update `tests/quality/json_contract_generated_gate_test.py` for production
  stale/hand-edit/owner/schema errors; verify
  `python3 cmake/check_json_contract_generated.py --root . --report` reports
  test and production descriptor counts and exits zero.

## 2. Production parser integration and parity

- [x] 2.1 Integrate generated validators in the 11 config parsers before
  projection/semantic validation:
  - observe `ObserveConfig` (strict config, preserve token redaction and
    diagnostics);
  - probe JSON config (preserve `schema_version` and strict behavior);
  - exec `SuiteManifest`, `MetricsBridgeConfig`, `RecorderConfig` (preserve
    lenient unknown-key acceptance where `additionalProperties: true`);
  - logging, metrics, tracing, chrono settings loaders (preserve defaults/
    merge semantics);
  - app supervision and application settings loaders.
  Validation failure returns the parser's existing false/error path without
  mutating outputs; existing semantic/cross-field checks remain unchanged.
- [x] 2.2 Ensure each owner `.cpp` includes only its private generated header;
  no new targets/link dependencies, no public headers, no module cross-includes,
  no `source_cpp` changes. Verify COM-free/tools-off configurations and tidy/
  layering/json-free/public-surface/header gates.
- [x] 2.3 Add production-validator parity checks in conformance tests (include
  private owner headers in test TUs via hand-written relative/compile include
  dirs) over the 75 parity fixtures: identical accept/reject and
  path/keyword with Python engine and
  `nexigen_json_contract_support` validator; add parser-equivalence checks and
  run existing config/parser suites proving previously accepted documents stay
  accepted and rejected stay rejected with existing diagnostics.

## 3. Field-coverage manifest, probes and gate

- [x] 3.1 Create `quality/json-schema-field-coverage.tsv` (`# field_coverage
  1`, header `# schema<TAB>path<TAB>direction<TAB>probe`): enumerate every
  property path of all 15 schemas (through `properties`, `items`, `prefixItems`,
  unions/$defs branches) with emitter/parser directions and probe ids; config
  schemas (11) require both emitter and parser coverage, outbound schemas require
  emitter coverage.
- [x] 3.2 Create probe registry
  `tests/contracts/fixtures/field-coverage-probes.tsv` (`# coverage_probes 1`,
  header `# probe<TAB>schema<TAB>direction<TAB>test_target<TAB>fixture`) and
  implement/extend probes in conformance test sources (emitter probes produce
  full fixtures where each covered path is present and schema-valid; parser
  probes exercise covered paths in valid/invalid documents; probe ids match
  manifest rows). Update conformance tests to read the manifest/probe registry
  and fail on missing/extra probes or uncovered paths.
- [x] 3.3 Implement `cmake/check_json_schema_field_coverage.py` (`--root`,
  `--registry`, `--probes`, `--report`; exit 0/1/2): schema/path resolution
  shared with `json_schema_engine.py`, duplicate/stale/unknown rows, mandatory
  directions, probe registry consistency and report counts; add fixture test
  `tests/quality/json_schema_field_coverage_gate_test.py` (temp fixture trees
  only) with `@scenario` annotations covering all scenarios; register
  `nexigen_json_schema_field_coverage_gate` and
  `nexigen_json_schema_field_coverage_gate_selftest` in both Python branches
  of `tests/CMakeLists.txt`; add `check_json_schema_field_coverage` to
  `cmake/quality_gate_runner.py`.

## 4. Capability, traceability, ADR and documentation

- [x] 4.1 Add `quality/json-schema-production-validation` rows to
  `quality/traceability.tsv` (existing/new test ids: generated drift gate/
  selftest, field-coverage gate/selftest, conformance targets, observe/model/
  UI, config/parser suites) and `quality/traceability-risk.tsv` (`standard`,
  floor `100.0`, reason production schema validators, field coverage and
  conformance; measured 24/24 bound). Verify
  `openspec validate json-schema-production-validation --strict` and
  `openspec validate --specs --strict` (227/0 before archive).
- [x] 4.2 Extend rule 8.7 (or add adjacent 8.8) in
  `docs/agents/architecture-rules.md` requiring generated private production
  validators for every config schema and field-coverage manifest/probes for
  every schema property; add AGENTS pointer; add
  `docs/agents/json-schema-production-validation.md` (generated owner layout,
  parser integration rules, field-coverage manifest/probe workflow,
  regeneration, behavior-preservation rules, review checklist); update
  `docs/agents/json-schema-conformance.md`, `json-schemas.md`,
  `platform-contracts.md`, `quality-gates.md`, `architecture.md`,
  `observe.md`, `exec-manifest.md`, `CHANGELOG.md`, glossaries.
- [x] 4.3 Add `docs/adr/0110-json-schema-production-validation.md` (Accepted,
  2026-12-26) recording generated production validators, parser integration,
  field coverage, rejected alternatives and verification; add its row to
  `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 108 -> 109 (after stays 109).

## 5. Archive closeout and verification

- [x] 5.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `quality/json-schema-production-validation` capability with 5 requirements /
  24 scenarios); regenerate `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 517 scenarios, 24 new scenarios bound, 70 gates and risk floors
  equal to all 228 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 227 -> 228, requirements 1 828 ->
  1 833, scenarios 5 493 -> 5 517, ADRs 108 -> 109, archived changes 400 ->
  401; verify `docs/adr/README.md` lists all 109 ADRs and `openspec list` has
  no active change from this work.
- [x] 5.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 228`,
  `requirements: 1833`, `scenarios: 5517`, `adrs: 109`,
  `archived_changes: 401`, plus earlier corrections if required) with exact
  `amendment.md` references where missing; re-verify.
- [x] 5.3 Run verification sequentially:
  `openspec validate json-schema-production-validation --strict`;
  `openspec validate --specs --strict` (228/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`;
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`;
  `python3 tests/quality/json_contract_generated_gate_test.py`;
  `python3 tests/quality/json_schema_field_coverage_gate_test.py`;
  `python3 tests/quality/json_schema_engine_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (13
  contracts); `python3 cmake/check_host_metrics_catalog.py --root . --report`;
  `python3 cmake/check_host_facts.py --root . --report`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_layering.py`; `check_public_surface`,
  `check_build_budget`, `check_header_size`, `check_header_closure`,
  `check_json_free`, `check_docs_links`; `scripts/run-quality-gates.sh`. In a
  temporary copy verify failure modes (stale production header/manifest,
  hand-edited validator, schema/keyword error no partial writes, invalid
  config rejected by production validator, lenient unknown key accepted,
  uncovered/renamed schema property, stale coverage row, unknown probe id,
  missing probe implementation) fail closed; leave repository clean of scratch
  files.
- [x] 5.4 Because production parser sources and tests/CMake change, run
  `scripts/validate.sh --tier ci --j 64`, targeted CTests including
  `nexigen_json_schema_conformance_tests`,
  `nexigen_observe_json_schema_conformance_tests`,
  `nexigen_json_contract_generated_gate`,
  `nexigen_json_contract_generated_gate_selftest`,
  `nexigen_json_schema_field_coverage_gate`,
  `nexigen_json_schema_field_coverage_gate_selftest`,
  `nexigen_json_schema_compatibility_gate`, observe/config parser tests, both
  coverage tiers with `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.5 After archive re-run `check_json_schema_compatibility.py --report`,
  `check_json_contract_generated.py --report`,
  `check_json_schema_field_coverage.py --report`,
  `check_contract_compatibility.py --report`,
  `check_host_metrics_catalog.py --report`, `check_host_facts.py --report`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
