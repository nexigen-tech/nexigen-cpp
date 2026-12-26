# Tasks

JSON schema catalog, JSON Schema files/examples, compatibility gate, golden
test bindings, docs and generated artifacts only: no payload/route/event/
config value change, no C++ production dependency on schemas, no public
header/target/CLI/module change, no threshold/floor lowering. Heavy builds/
tests/coverage/matrix must run sequentially with `-j 64`; never run heavy jobs
concurrently (AGENTS.md). Do not touch unrelated dirty `docs/platform-ideas`
files.

## 0. Baseline and schema inventory

- [x] 0.1 Confirm clean baseline at `HEAD 0c0116ae` (after
  `host-facts-layer`): 19 modules, 633 headers (580 public + 53 detail), 273
  `src/` `.cpp`, 23 CLI tools, 225 capabilities, 1 818 requirements, 5 446
  scenarios, 105 ADRs, 397 archived changes; scenario map 2 608 / 5 446 =
  47.89 % (70 gates + 225 risk floors); 12 platform contracts; host facts 71
  at `facts_version 1`; host metrics 87 at `catalog_version 1`. Confirm
  `--show-facts` matches `expected-facts.tsv` `before` and `--check-change-facts
  openspec/changes/json-schema-contracts` passes.
- [x] 0.2 Derive the 11 initial schemas from current emitters/parsers:
  observe `ObserveEnvelope`/routes/errors/SSE events (`docs/observe.md`,
  `src/http/http_server.cpp`, `sse_event_type.hpp`), `HostSnapshot` JSON,
  `ObserveConfig` strict parser, `settings.js` `nexigen.observe.ui.v1`;
  `MetricsBridgeConfig`, `SuiteManifest`/`suite.json`, generated
  `logging.json`/`metrics.json`/`tracing.json` and `recd.json`/`RecorderConfig`.
  Capture canonical valid/invalid golden documents and record exact
  schema/example inventory in ADR 0107. Confirm current strictness
  (`additionalProperties` true/false) matches each parser.

## 1. Schema catalog, schema files and examples

- [x] 1.1 Create `quality/json-schemas.tsv` with `# schemas_version 1`,
  header
  `# schema<TAB>owner<TAB>version<TAB>schema_file<TAB>kind<TAB>consumers<TAB>status<TAB>adr`
  and the 11 initial rows (`observe-http-api`, `observe-sse-events`,
  `observe-host-snapshot`, `observe-ui-preferences`, `observe-config`,
  `metrics-bridge-config`, `suite-manifest`, `logging-config`,
  `metrics-config`, `tracing-config`, `recorder-config`), all version 1,
  status `stable`, ADR `0107-json-schema-contracts.md`.
- [x] 1.2 Create `schemas/observe/*.schema.json` (5) and
  `schemas/config/*.schema.json` (6) as draft 2020-12 JSON Schema documents
  with `$id`, `type: object`, exact `x-nexigen-schema:
  "<schema>@1"`, local-only `$ref`/`$defs`, supported keyword subset and
  strictness matching current parsers (lenient `suite-manifest` keeps
  `additionalProperties: true`; strict configs use false where parsers reject
  unknown keys). Do not add or alter any runtime JSON field.
- [x] 1.3 Create golden examples under
  `schemas/examples/<schema>/{valid,invalid}/*.json` for all 11 schemas,
  including observe envelope/routes/errors, all 8 SSE events, full/partial
  host snapshot, UI preference profile with credential-key invalid examples,
  observe config valid/invalid, suite manifest, generated instance settings,
  metrics-bridge config and recd config. Include optional expected-error
  metadata where helpful.
- [x] 1.4 Implement `cmake/check_json_schema_compatibility.py` per design
  D3: strict catalog parser/validation, schema-file metadata/local-ref/keyword
  validation, built-in stdlib subset validator for valid/invalid examples,
  platform-contract sync (`json-schema-catalog` + version agreement with
  existing `json-schema` rows, migration candidate report), baseline catalog
  and schema-file structural compatibility classifier with version+ADR rules,
  `--root`, `--registry`, `--baseline`, `--git-ref`, `--report`; exit 0/1/2.
  No compiler/build tree or external packages.
- [x] 1.5 Add `json-schema-catalog` row to `quality/platform-contracts.tsv`
  (`json-schema-catalog\ttools/nexigen-observe\tjson-schema-catalog\t1\tquality/json-schemas.tsv\tschemas_version 1\t0107-json-schema-contracts.md`);
  extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `json-schema-catalog`; update `docs/agents/platform-contracts.md` kind list;
  leave `metrics-bridge-config` row unchanged. Verify
  `check_contract_compatibility.py --root . --report` reports 13 contracts
  after ADR 0107 exists and `check_json_schema_compatibility.py --root .
  --report` reports 11 schemas.

## 2. Capability, fixture tests, golden bindings and traceability

- [x] 2.1 Add `tests/quality/json_schema_compatibility_gate_test.py` (fixture
  trees only, never mutating repository) with `# @scenario
  quality/json-schema-contracts#<heading>` annotations covering all 23
  scenarios: catalog schema/uniqueness, schema metadata drift, valid/invalid
  examples, malformed/unknown rows, platform-contract sync, breaking property/
  type/required/enum/constraint/route changes with and without version/ADR,
  additive optional changes, stable vs experimental enum additions, version
  decrease, removal, unchanged/new schema pass, migration candidate report and
  validator failure paths.
- [x] 2.2 Register `nexigen_json_schema_compatibility_gate` (real root) and
  `nexigen_json_schema_compatibility_gate_selftest` (fixture test) in both
  Python branches of `tests/CMakeLists.txt` (skip-return-77 pattern); add
  `check_json_schema_compatibility` to `cmake/quality_gate_runner.py`; add
  golden example/schema assertions to existing observe model/http/host/live/
  ui-static tests, exec manifest/settings tests, logging/metrics/tracing/
  recorder config tests. Register scenario annotations for the 23 scenarios
  across those tests and the gate test. Verify CTest exposure in COM and
  COM-free configurations.
- [x] 2.3 Add `quality/json-schema-contracts` row to
  `quality/traceability.tsv` (existing test ids: gate/selftest, observe
  model/http/host/live/ui-static, exec settings/manifest, logging/metrics/
  tracing/recorder config tests) and `quality/traceability-risk.tsv`
  (`standard`, floor `100.0`, reason external JSON schema registry/compat
  gate/golden examples; measured 23/23 bound). Verify
  `openspec validate json-schema-contracts --strict` and
  `openspec validate --specs --strict` (225/0 before archive).

## 3. Rule, ADR and documentation

- [x] 3.1 Extend rule 8.7 in `docs/agents/architecture-rules.md` (or add
  adjacent 8.8 wording) to name `quality/json-schemas.tsv` and
  `schemas/*.schema.json` as the external JSON schema registry with version/
  ADR/golden-example policy; add AGENTS pointer; add
  `docs/agents/json-schemas.md` (catalog schema, supported JSON Schema subset,
  compatibility rules, golden examples, migration workflow, review checklist)
  and `GLOSSARY.md`/`GLOSSARY_RUS.md` terms.
- [x] 3.2 Add `docs/adr/0107-json-schema-contracts.md` (Accepted, 2026-12-26)
  recording baseline inventory, 11 initial schemas/examples, supported subset,
  compatibility classification, `json-schema-catalog` contract row, rejected
  alternatives (ad-hoc validation, docs-only schemas, generator-only without
  registry/gate, version bump for description edits, all-at-once config
  migration) and verification; ADR must mention `platform-contracts` and all
  11 schema ids; add its row to `docs/adr/README.md`. If added before archive,
  rebase `expected-facts.tsv` `before` `adrs` 105 -> 106 (after stays 106).
- [x] 3.3 Update `docs/agents/platform-contracts.md` (catalog row and
  migration guidance for `json-schema` rows), `docs/agents/quality-gates.md`
  (gate table/current state, 13 contracts), `docs/architecture.md`,
  `docs/observe.md`, `docs/exec-manifest.md`, `CHANGELOG.md` Unreleased entry,
  sync overview counts and regenerate `docs/project-overview-rus.doc`.

## 4. Archive closeout and verification

- [x] 4.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `quality/json-schema-contracts` capability with 5 requirements / 23
  scenarios); regenerate `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 469 scenarios, 23 new scenarios bound, 70 gates and risk floors
  equal to all 226 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 273
  `source_cpp`, 23 CLI tools, capabilities 225 -> 226, requirements 1 818 ->
  1 823, scenarios 5 446 -> 5 469, ADRs 105 -> 106, archived changes 397 ->
  398; verify `docs/adr/README.md` lists all 106 ADRs and `openspec list` has
  no active change from this work.
- [x] 4.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 226`, `requirements: 1823`,
  `scenarios: 5469`, `adrs: 106`, `archived_changes: 398`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 4.3 Run verification sequentially:
  `openspec validate json-schema-contracts --strict`;
  `openspec validate --specs --strict` (226/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report`;
  `python3 tests/quality/json_schema_compatibility_gate_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (13
  contracts); `python3 cmake/check_host_metrics_catalog.py --root . --report`
  (87 metrics, v1); `python3 cmake/check_host_facts.py --root . --report` (71
  facts, v1); `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_layering.py`; `check_public_surface`, `check_build_budget`,
  `check_docs_links`; `scripts/run-quality-gates.sh`. In a temporary copy
  verify every failure mode (malformed row, schema id/version drift, invalid
  example accepted, breaking property/type/required/enum/constraint change
  without version/ADR, stable enum addition without bump, experimental enum
  addition accepted, version decrease, removal, platform contract mismatch)
  fails closed or passes as specified; leave repository clean of scratch files.
- [x] 4.4 Because tests/CMake change, run `scripts/validate.sh --tier ci
  --j 64`, targeted CTests including
  `nexigen_json_schema_compatibility_gate`,
  `nexigen_json_schema_compatibility_gate_selftest`,
  `nexigen_contract_compatibility_gate`, observe model/http/host/live tests,
  ui_static test and config tests, both coverage tiers with `-j 64`, and
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
- [x] 4.5 After archive re-run `check_json_schema_compatibility.py --root .
  --report`, `check_contract_compatibility.py --root . --report`,
  `check_host_metrics_catalog.py --root . --report`,
  `check_host_facts.py --root . --report`, `check_ratchet.py --root .`,
  `gen_scenario_map.py --root . --check`, `scripts/run-quality-gates.sh`,
  final `openspec validate --specs --strict` and
  `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
