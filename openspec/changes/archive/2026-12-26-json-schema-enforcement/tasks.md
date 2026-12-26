# Tasks

Profile registry, generated profile validators/normalizers, consumed
validation results and structured diagnostics, removal of parser special cases,
partial field coverage/probes, enforcement gate, tests/docs/traceability and
generated artifacts only: no public header/target/CLI/module change, no
`source_cpp` change, no schema/catalog/version or platform-contract change, no
change to existing accepted documents/diagnostics/error codes/defaults, no
threshold/floor lowering. Heavy builds/tests/coverage/matrix must run
sequentially with `-j 64`; never run heavy jobs concurrently (AGENTS.md). Do
not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 290d9d58` (after
  `json-schema-production-validation`): 19 modules, 633 headers (580 public +
  53 detail), 274 `src/` `.cpp`, 23 CLI tools, 228 capabilities, 1 833
  requirements, 5 517 scenarios, 109 ADRs, 401 archived changes; scenario map
  2 679 / 5 517 = 48.56 % (70 gates + 228 risk floors); 13 platform
  contracts; 15 JSON schemas at `schemas_version 1` (41 valid / 68 invalid
  examples, `migration_candidates=0`); test descriptors 849 nodes / 631
  fields / 299 required; production validators 11 schemas / 8 owners;
  field coverage 964 paths / 1 399 rows / 26 probes; parity corpus 75 files /
  76 rows. Confirm `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/json-schema-enforcement` passes.
- [x] 0.2 Inventory exact call sites and behavior for profile work: all 11
  config schema owner parser TUs and existing validator calls (factory strict
  vs best-effort merge); current ignored-result sites
  (`static_cast<void>(validate_...)` in logging/metrics/tracing/chrono/
  supervision merge paths); suite-manifest dependency-state normalization in
  `src/exec/suite/suite_manifest.cpp` and
  `src/exec/instance/manifest_accessor.cpp`; recorder manifest
  `empty_session_root` exception in `src/exec/suite/recorder_config.cpp`;
  current `SettingsDiagnostics` helpers and exact legacy diagnostic texts/
  counts; schema paths and `minLength`/enum locations for declarative
  `lowercase`/`allow_empty` declarations. Record final profile/path/fixture
  inventory in ADR 0111.

## 1. Profiles registry and generator profile output

- [x] 1.1 Create `quality/json-schema-profiles.tsv` with `# schema_profiles 1`,
  header `# schema<TAB>profile<TAB>required<TAB>allow_empty<TAB>lowercase`,
  and initial rows: `partial` (`relaxed`) for all 11 config schemas;
  `suite-manifest` `full` profile with declarative lowercase dependency-state
  path(s); `recorder-config` `manifest` profile with `allow_empty`
  `session_root`; keep schema/catalog untouched.
- [x] 1.2 Extend `cmake/generate_json_schema_contracts.py`: load/validate
  profiles against schemas (paths, string/enum/minLength constraints, profile
  names, every config schema partial, no duplicate rows, invalid profile leaves
  all outputs untouched); emit profile validators
  `validate_<schema>_<profile>` (partial recursively ignores required while
  preserving all constraints; manifest relaxes declared `minLength` paths) and
  normalizers `normalize_<schema>_<profile>` for lowercase paths; preserve
  existing full `validate_<schema>` symbols and test-support outputs; emit
  production manifest `# production_descriptors 2` with profile/validator/
  normalizer rows and deterministic ordering/hashes.
- [x] 1.3 Extend `cmake/check_json_contract_generated.py` and
  `tests/quality/json_contract_generated_gate_test.py` to validate production
  manifest v2/profiles/normalizers and stale/partial outputs; add profile
  validation to shared engine where needed
  (`cmake/json_schema_engine.py`); verify
  `check_json_contract_generated.py --root . --report` shows profiles,
  validators, normalizers and exits zero.

## 2. Production loader enforcement and diagnostics

- [x] 2.1 Integrate generated partial/profile validators in best-effort
  settings loaders: `src/logging/settings.cpp` (`merge_document`),
  `src/metrics/metrics_settings.cpp` (`merge_metrics_document`),
  `src/tracing/tracing_settings.cpp` (`merge_tracing_document`),
  `src/chrono/settings.cpp` (`merge_document`),
  `src/app/supervision_settings.cpp` (`from_json` + `merge_document`).
  Consume the returned bool; on failure add bounded structured diagnostics
  through existing `SettingsDiagnostics` with source, `failure.path` and
  keyword message, avoiding duplicates of identical legacy diagnostics,
  while preserving legacy per-field diagnostics, partial acceptance, defaults
  and redaction. Remove all `static_cast<void>(validate_...)`/ignored calls.
- [x] 2.2 Keep strict parsers enforcing full validation and consumed results:
  observe-config (`tools/nexigen-observe/src/model/config.cpp`), probe-config
  (`tools/nexigen-probe/src/probe_config_parse.cpp`), metrics-bridge section,
  suite manifest load, recorder daemon, application settings; verify existing
  error paths/diagnostics unchanged.
- [x] 2.3 Move suite-manifest normalization to generated helpers: call
  `normalize_suite_manifest_full` before validation in `suite_manifest.cpp`
  and `manifest_accessor.cpp`; remove local lowercase-normalization helpers
  and redundant pre-check logic where generated profiles cover it, proving
  identical acceptance via existing tests/parity fixtures.
- [x] 2.4 Replace recorder manifest special case: `RecorderConfig::from_json`
  calls generated `validate_recorder_config_manifest` instead of the
  `empty_session_root`/`minLength` branch; recorder daemon keeps full
  `validate_recorder_config`; tests pin manifest accepts empty while daemon
  rejects.

## 3. Partial field coverage, probes and parity

- [x] 3.1 Extend `quality/json-schema-field-coverage.tsv` with
  `parser-partial` rows for every property path of all 11 config schemas;
  extend `tests/contracts/fixtures/field-coverage-probes.tsv` and add
  `<schema>_parse_partial.json` fixtures under
  `tests/contracts/fixtures/field-coverage/` for each config schema (valid
  partial documents omitting required fields); update
  `cmake/check_json_schema_field_coverage.py` and its fixture test to require
  and validate `parser-partial` rows/probes/fixtures and stale/unknown paths.
- [x] 3.2 Extend conformance tests and parity corpus
  (`tests/contracts/fixtures/parity/` + manifest) with partial-mode,
  normalization and allow-empty fixtures; verify generated full/partial/
  profile validators and normalizers match Python engine/test-support
  validator on accept/reject/path/keyword; extend loader tests for structured
  validation diagnostics, duplicate suppression, partial override acceptance
  and generated normalizer behavior.
- [x] 3.3 Update field coverage probe/row counts in report/docs and ADR 0111
  after measurement; verify `check_json_schema_field_coverage.py --root .
  --report` passes with parser-partial rows/probes for all 11 config schemas.

## 4. Enforcement gate, capability, traceability and docs

- [x] 4.1 Implement `cmake/check_json_schema_enforcement.py` per design D5:
  validate profile registry/generated symbols/coverage consistency; scan
  owner production parser TUs for validator result consumption (reject
  `static_cast<void>`, `(void)`, bare/ignored calls), required validator
  calls per config schema, generated normalizer calls where declared, legacy
  helper names/patterns, and structured diagnostics use; `--root`,
  `--registry`, `--profiles`, `--probes`, `--report`; exit 0/1/2. Add fixture
  test `tests/quality/json_schema_enforcement_gate_test.py` (temp fixture
  trees) with `@scenario` annotations; register
  `nexigen_json_schema_enforcement_gate` and `..._gate_selftest` in both
  Python branches of `tests/CMakeLists.txt`; add
  `check_json_schema_enforcement` to `cmake/quality_gate_runner.py`.
- [x] 4.2 Add `quality/json-schema-enforcement` rows to
  `quality/traceability.tsv` (existing/new test ids) and
  `quality/traceability-risk.tsv` (`standard`, floor `100.0`, reason
  profiles/normalizers, consumed validation, partial coverage and conformance;
  measured 23/23 bound). Verify
  `openspec validate json-schema-enforcement --strict` and
  `openspec validate --specs --strict` (228/0 before archive).
- [x] 4.3 Extend rule 8.7 in `docs/agents/architecture-rules.md` requiring
  declared profiles/normalizers, consumed validation results, structured
  diagnostics and `parser-partial` coverage; add AGENTS pointer; add
  `docs/agents/json-schema-enforcement.md` (profile registry, generated
  validators/normalizers, loader diagnostics mapping, coverage/gate rules,
  review checklist); update `json-schema-production-validation.md`,
  `json-schema-conformance.md`, `json-schemas.md`, `platform-contracts.md`,
  `quality-gates.md`, `architecture.md`, `observe.md`, `exec-manifest.md`,
  `CHANGELOG.md`, glossaries. Add
  `docs/adr/0111-json-schema-enforcement.md` (Accepted, 2026-12-26) recording
  profiles/normalizers, diagnostics, ignored-result/legacy-helper removal,
  rejected alternatives and verification; add its row to
  `docs/adr/README.md`. If added before archive, rebase `expected-facts.tsv`
  `before` `adrs` 109 -> 110 (after stays 110).

## 5. Archive closeout and verification

- [x] 5.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `quality/json-schema-enforcement` capability with 5 requirements / 23
  scenarios); regenerate `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 540 scenarios, 23 new scenarios bound, 70 gates and risk floors
  equal to all 229 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 228 -> 229, requirements 1 833 ->
  1 838, scenarios 5 517 -> 5 540, ADRs 109 -> 110, archived changes 401 ->
  402; verify `docs/adr/README.md` lists all 110 ADRs and `openspec list` has
  no active change from this work.
- [x] 5.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 229`,
  `requirements: 1838`, `scenarios: 5540`, `adrs: 110`,
  `archived_changes: 402`, plus earlier corrections if required) with exact
  `amendment.md` references where missing; re-verify.
- [x] 5.3 Run verification sequentially:
  `openspec validate json-schema-enforcement --strict`;
  `openspec validate --specs --strict` (229/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`;
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`;
  `python3 cmake/check_json_schema_enforcement.py --root . --report`;
  `python3 tests/quality/json_contract_generated_gate_test.py`;
  `python3 tests/quality/json_schema_field_coverage_gate_test.py`;
  `python3 tests/quality/json_schema_enforcement_gate_test.py`;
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
  temporary copy verify failure modes (invalid profile/path, partial accepting
  wrong type, ignored validator result variants, missing normalizer/validator
  call, legacy helper reintroduced, missing parser-partial coverage, stale
  drift manifest, strict/daemon recorder accepting empty session_root) fail
  closed; leave repository clean of scratch files.
- [x] 5.4 Because parser sources/tests/profiles change, run
  `scripts/validate.sh --tier ci --j 64`, targeted CTests including
  `nexigen_json_schema_enforcement_gate`,
  `nexigen_json_schema_enforcement_gate_selftest`,
  `nexigen_json_contract_generated_gate`,
  `nexigen_json_contract_generated_gate_selftest`,
  `nexigen_json_schema_field_coverage_gate`,
  `nexigen_json_schema_field_coverage_gate_selftest`,
  `nexigen_json_schema_conformance_tests`,
  `nexigen_observe_json_schema_conformance_tests`, both coverage tiers with
  `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.5 After archive re-run `check_json_schema_compatibility.py --report`,
  `check_json_contract_generated.py --report`,
  `check_json_schema_field_coverage.py --report`,
  `check_json_schema_enforcement.py --report`,
  `check_contract_compatibility.py --report`,
  `check_host_metrics_catalog.py --report`, `check_host_facts.py --report`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
