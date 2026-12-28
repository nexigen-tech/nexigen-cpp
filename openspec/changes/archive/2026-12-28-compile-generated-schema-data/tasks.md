# Tasks

Move production JSON-schema descriptor tables and validator/normalizer
definitions out of owner generated headers into paired private owner-local
compiled `.cpp` units, keep headers declaration-only, lower the header ceiling
to 800 and add an 8 000-line unit ceiling, emit manifest v3 with source paths,
and wire existing targets/fixtures/coverage without behavior, public surface,
schema or profile change. Heavy builds/tests run sequentially with `-j 64`;
only the final wave runs the canonical full eight-cell matrix.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 32719a34`: 19 modules, 553 headers
  (500 public + 53 detail), 275 `source_cpp`, 23 CLI, 243 capabilities, 1 906
  requirements, 5 816 scenarios, 124 ADRs, 416 archived changes; 70 ratchet
  rows / 243 risk floors; 14 platform contracts; 28 schemas (24 config), 62
  valid / 114 invalid, migration 0; 24 production validators / 26 profiles /
  1 normalizer / 9 production owners; nodes 1 073 / fields 803 / required 299;
  field coverage 1 141 paths / 2 365 rows / 76 probes; build budget
  `public_headers 500`, `header_ratio 0.9765625` (500/512), JSON reach 1.4 %
  (7/500), direct 6, JSON-free 219, closure >50 = 2; `public-surface.tsv` 6
  rows; `header-size-budget` ceiling 0; confirm `expected-facts.tsv` `before`
  matches with `python3 cmake/check_architecture_docs.py --root .
  --check-change-facts openspec/changes/compile-generated-schema-data`.
- [x] 0.2 Inventory generated outputs and parser users: 10 owner headers total
  5 446 lines (app 216, chrono 544, com 136, exec 1 306, logging 1 111,
  metrics 489, recorder 423, tracing 497, observe 334, probe 390 = 4 908
  table lines + 378 wrapper/footer lines + 160 preamble); 26 parser TUs
  including own header (2 app, 3 chrono, 1 com, 4 exec, 5 logging, 4 metrics,
  1 recorder, 4 tracing, 1 observe, 1 probe); conformance/field-coverage tests
  include all 10 headers and call observe/probe/recorder validators even when
  tools/COM are off; record baseline gate outputs
  (`check_json_contract_generated --report` with
  `production_lines=5446`, `check_json_schema_enforcement --report`,
  compatibility/field coverage, build budget, configure baselines, coverage
  exclusions) and hardcoded-reference sites in tests/docs.

## 1. Generator, paired outputs, manifest v3 and guards

- [x] 1.1 Update `cmake/generate_json_schema_contracts.py` path/render helpers:
  add `production_unit_path(owner)` and a paired output map for both `.hpp` and
  `.cpp` including the recorder mirror; make `render_production_header` emit
  only banner/pragma/includes (`<nlohmann/json.hpp>`,
  `<nexigen/core/json_field.hpp>`), owner namespace, `ValidationFailure`
  alias, per-schema `// ---- schema: id@version ----` markers and Doxygen
  declarations for base/profile validators and normalizers (no tables,
  `constexpr`, `namespace detail`, function bodies or engine tokens); add
  `render_production_unit` emitting the owner `.cpp` with
  `#include "json_schema_validation.hpp"`, `namespace detail` shared-runtime
  aliases and `constexpr` descriptor tables (same values/markers as before)
  plus out-of-line `validate_*`/`normalize_*` definitions delegating to the
  shared runtime. Leave test-support descriptor header/manifest unchanged.
- [x] 1.2 Update production manifest/report: bump to
  `# production_descriptors 3`, header
  `# owner\tschema\tversion\tprofile\theader\tsource\tvalidator_symbol\tnormalizer_symbol\tnodes\tfields\trequired\tsha256`
  (12 fields; `source` = owner generated `.cpp` path), keep 26 rows and
  `sha256` profile digest semantics/values; set `PRODUCTION_MANIFEST_FIELDS=12`
  and update row parsing; report
  `production_runtime=nexigen/core/json_field.hpp;
  production_engine_copies=0; production_header_lines=<H>;
  production_unit_lines=<U>; production_lines=<H+U>` and per-owner
  `header=... source=...`, preserving 24 validators/26 profiles/1
  normalizer/9 owners.
- [x] 1.3 Update guards and drift checking in generator and
  `check_json_contract_generated.py`: require shared runtime include/alias and
  all declarations/symbols in headers; forbid table markers/`constexpr`/
  `detail` tables/function bodies/`validate_descriptor` call/normalizer call
  and `PRODUCTION_ENGINE_TOKENS` in headers; require unit includes own header,
  owns tables and definitions, and forbids `PRODUCTION_ENGINE_TOKENS`/inline
  engine definitions. Replace single 6 000 ceiling with
  `MAX_PRODUCTION_HEADER_LINES = 800` and `MAX_PRODUCTION_UNIT_LINES = 8000`
  (both fail closed naming surface/owner/count/ceiling); check both files
  byte-for-byte in `check_outputs`/`_check_header_file`, keep schema markers
  in both for schema/owner/file/field diagnostics, handle missing header or
  source, and preserve validate-before-write (invalid schema writes nothing).
- [x] 1.4 Update `check_json_schema_enforcement.py` for manifest v3/source
  column and header declarations + unit definitions; keep profile contract,
  symbol/name/diagnostics/legacy-helper scans unchanged (generated dirs remain
  excluded from parser-source scan). Regenerate with
  `python3 cmake/generate_json_schema_contracts.py --root . --write`; verify
  10 `.hpp` + 10 `.cpp` pairs (8 under `src/`, 2 under `tools/`), manifest v3
  26x12, repeated write byte-identical, `--check` clean, expected header ~400
  lines and units ~5 370 lines (combined ~5 770 below old 6 000); record exact
  per-owner measured counts in ADR 0126 and ensure no engine tokens/tables in
  headers.

## 2. CMake ownership, configure baselines, conformance closure and coverage

- [x] 2.1 Add each generated owner `.cpp` to its existing target:
  `nexigen_app` (`src/app/CMakeLists.txt`), `nexigen_chrono`,
  `nexigen_exec_manifest` (source list), `nexigen_logging`, `nexigen_metrics`,
  `nexigen_recorder`, `nexigen_tracing`,
  `nexigen_observe_model` (`tools/nexigen-observe/CMakeLists.txt`), and
  `NEXIGEN_PROBE_CORE_SOURCES` (`tools/nexigen-probe/CMakeLists.txt`). Verify
  `src/com/CMakeLists.txt` `GLOB_RECURSE` includes
  `src/com/generated/json_schema_validation.cpp` without duplicate explicit
  source. Do not add generated `.hpp` files to CMake lists or create any new
  target/module/CLI/link edge/install artifact; confirm all owner targets
  already link `nexigen_core`.
- [x] 2.2 Fix conformance test link/source closure without adding tool
  targets/options: in `tests/CMakeLists.txt` add the com generated unit to
  `nexigen_json_schema_conformance_tests` in the COM-free branch, add the
  observe generated unit to that target when it does not link observe_model
  (or link existing observe model equivalent), and add the probe generated
  unit when `NEXIGEN_BUILD_PROBE=OFF` while keeping `nexigen_probe_core` link
  when ON; in `tools/nexigen-observe/CMakeLists.txt` add probe generated unit
  to `nexigen_observe_json_schema_conformance_tests` when probe is OFF (observe
  unit comes from `nexigen_observe_model`). Ensure no duplicate definitions
  when probe target is linked, and both conformance targets still build/run in
  COM/COM-free and tools-off configurations.
- [x] 2.3 Update/regenerate `tests/quality/fixtures/configure-baseline-com.tsv`
  and `configure-baseline-nocom.tsv` source rows for every built module target
  with generated units (app, chrono, exec_manifest, logging, metrics, recorder,
  tracing in both; com and observe_model in COM; probe absent because opt-in
  OFF). Run `check_configure_baseline.py` against fresh configure dumps, plus
  packaging/install and an opt-in probe configure/build smoke to verify
  `nexigen_probe_core` source list and packaging/install surface unchanged.
- [x] 2.4 Update `cmake/coverage-exclusions.tsv`: replace
  `src/*/generated/json_schema_validation.hpp` and
  `tools/*/src/generated/json_schema_validation.hpp` rows with the `.cpp`
  equivalents and reason naming generated descriptor tables/outbound runtime
  wrappers not hand-maintained coverage surface (ADR 0110/0126); verify
  coverage_report exclusion validation and no stale header exclusion rows.

## 3. Budgets, tests and quality gates

- [x] 3.1 Lower `quality/build-budget.tsv` `header_ratio` value/target to
  `0.9578544061302682` (500/522) and set row ADR to
  `0126-compiled-schema-data.md`; verify `check_build_budget.py` reports
  `500 public header(s)`, `header ratio 0.958 (500 headers / 522 cpp)`, JSON
  reach 1.4 % (7/500), direct 6, closure >50 = 2; `source_cpp` 283; public
  headers 500/553/53, modules 19, CLI 23, `public-surface.tsv` 6 rows,
  `check_json_free` 219, header-size 0, closure-budget 40 unchanged.
- [x] 3.2 Update fixture/gate tests: `json_contract_generated_gate_test.py`
  (paired demo header/unit bytes, manifest v3 12 columns+source, declarations
  only in header, tables/definitions in unit, determinism/no paths, drift/hand
  edits in both files, missing header/source, table/body-in-header, engine
  tokens in either, 800/8000 ceiling negatives, no-partial-write snapshots,
  report fields, repository facts `source_cpp 283`);
  `json_schema_enforcement_gate_test.py` (manifest v3/source, header
  declarations + unit definitions, 26 profiles unchanged);
  `json_schema_runtime_test.py` (revised runtime scenario titles/bodies still
  20 bindings, declaration/unit checks, 400/~5370/two ceilings/report,
  `source_cpp 283`/ratio/522); and any quality tests hardcoding
  `source_cpp 275`, `512`, `0.9765625`/`0.977`, `5446`, `6000` such as
  `test_suite_retirement_test.py`, `public_surface_compression_test.py`;
  preserve or strengthen assertions, update `@scenario` headings to match
  revised specs.
- [x] 3.3 Add `tests/quality/json_schema_compiled_data_test.py` (<1 500
  lines) with exactly 20 `# @scenario quality/json-schema-compiled-data#...`
  annotations covering all new capability scenarios; register
  `nexigen_json_schema_compiled_data_test` in both Python branches of
  `tests/CMakeLists.txt` with `LABELS "quality"`, timeout 120 and
  `SKIP_RETURN_CODE 77`; verify it passes and `gen_scenario_map.py --check`
  accepts provisional bindings; update traceability rows (`quality/traceability.tsv`
  new row naming test/gates; `quality/traceability-risk.tsv` `standard 100.0`
  with measured `20/20`).
- [x] 3.4 Update `quality/traceability-risk.tsv`/`quality/traceability.tsv`
  and regenerate the `docs/agents/quality-gates.md` numeric summary region via
  `python3 cmake/check_quality_gates_docs.py --root . --write` after adding
  the new risk row/scenario bindings; verify `check_quality_gates_docs.py`,
  `check_ratchet.py`, `check_traceability.py` and `gen_scenario_map.py --check`
  pass with no existing floor lowered (final scenario-map/floors update after
  archive).

## 4. ADR, docs, glossary and records

- [x] 4.1 Add ADR 0126 `docs/adr/0126-compiled-schema-data.md` (Accepted,
  2026-12-28) recording paired declaration header/compiled unit decision,
  exact measured per-owner header/unit lines, ceilings 800/8000, manifest
  v3/report fields, existing-target/coverage ownership, `source_cpp 275->283`,
  `header_ratio` `0.9765625 -> 0.9578544061302682` (500/522), rejected
  alternatives (inline tables; tables-only out-of-line; per-schema units;
  public header; single 6 000 total ceiling), migration and verification; add
  row in `docs/adr/README.md`; add CHANGELOG entry. Keep ADR 0123 and all
  historical ADRs/archives frozen.
- [x] 4.2 Update active docs to paired output/report/ceilings/facts:
  AGENTS.md, `openspec/config.yaml` JSON-schema context,
  `docs/agents/json-schema-production-validation.md`,
  `json-schema-enforcement.md`, `json-schema-conformance.md`,
  `json-schemas.md`, `quality-gates.md` (gate table + report fields + current
  source/ratio numbers),
  `architecture-rules.md` (rule 8.7 and history entry),
  `docs/architecture.md` (facts/current prose/Mermaid check no module-edge
  change), `README.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ paired `.doc`
  if changed and `soffice` available, else record release-checklist gap),
  `docs/agents/config-api.md` and module config-api docs referencing
  generated headers/5 446/6 000/source_cpp 275/ratio, `platform-contracts.md`
  only if references require sync, `GLOSSARY.md`/`GLOSSARY_RUS.md` (compiled
  generated schema unit / declaration-only generated header terms). Sweep
  active prose/tests for stale tokens (`5 446`, `5446`, `6 000`, `6000`,
  `source_cpp 275`, `500/512`, `0.9765625`, `0.977`, tables/wrappers in
  headers), excluding historical ADRs/archives/dated snapshots; run
  `check_docs_links.py`, spec consistency and docs-drift/architecture-facts
  tests.
- [x] 4.3 Update Doxygen/comment accuracy in generator templates and any
  touched source comments; no `include/` public header edits are expected
  (verify `git diff -- include/` empty). Confirm rule 8.7/AGENTS/
  `openspec/config.yaml` describe shared runtime + paired generated outputs
  and manifest v3; run `check_json_schema_compatibility`, generated/enforcement,
  field-coverage and contract reports and update active assertions.
- [x] 4.4 Verify generated quality summary/facts and documentation consistency:
  `check_quality_gates_docs --write`, `check_architecture_docs --write` after
  archive, docs index/ADR index/facts parity; ensure only `openspec/changes`
  artifacts exist as uncommitted work before implementation and no historical
  records are rewritten.

## 5. Behavior, build, coverage and matrix verification

- [x] 5.1 Verify exact behavior/layout/parity: `check_json_schema_compatibility
  --report` (28 schemas / 24 config, 62 valid / 114 invalid, migration 0);
  `check_json_schema_field_coverage --report` (1 141 paths / 2 365 rows / 76
  probes); `check_json_schema_enforcement --report` (26 profiles, 24 config,
  manifest v3); `check_json_contract_generated --report` (24 validators/26
  profiles/1 normalizer/9 owners, `engine_copies=0`, header/unit lines under
  ceilings, unchanged profile `sha256` values); run conformance/parity and
  parser/config suites (C++/COM/COM-free/tools-off/observe/probe) and
  conformance/field-coverage CTests; confirm no hot-path/latency/allocation
  effect and no Python/schema/file runtime dependency.
- [x] 5.2 Run static and targeted gates sequentially: clang-format on changed
  C++ (generated outputs via generator; no manual format edits), generator
  `--check`, all static `scripts/run-quality-gates.sh` gates, configure
  equivalence COM/COM-free, packaging/install, layering/detail-privacy/
  link-graph/public-surface/header/JSON-free/build-budget/contracts, new
  compiled-data/runtime/generated/enforcement/engine/platform tests, and
  `tests/CMakeLists.txt` CTest listing; temporarily test negative fixtures
  (table/body in header, engine token in header/unit, over 800/8000, missing
  source, stale manifest v2, invalid schema no writes, missing generated unit
  in target) and delete fixture temp data.
- [x] 5.3 Run sequential heavy verification:
  `scripts/validate.sh --tier ci --j 64`, then both coverage tiers
  `scripts/validate.sh --tier coverage --j 64` and
  `--tier coverage-com --j 64` (generated-unit exclusions valid, all floors
  unchanged), one at a time; in the final wave run canonical eight-cell
  `scripts/run-test-matrix.sh -j 64` (Debug/Release/TSan/ASan x COM/COM-free)
  and confirm all cells PASS with zero failures and only existing named skips;
  record any compile-time/object observation in ADR 0126 and ensure no build
  logs/artifacts tracked.
- [x] 5.4 Scope/hygiene audit: `git diff --stat` contains only generator,
  paired generated headers/units, manifest v3, CMake target/source lists,
  configure fixtures, coverage exclusions, tests, docs/ADR/CHANGELOG/AGENTS/
  glossary/openspec records/capability specs; no public header, module
  rank/target edge, CLI, schema, example, profile semantic, contract, hot path
  or runtime engine changes; `public_headers` 500, total 553, detail 53,
  modules 19, CLI 23, source_cpp 283, ratio 0.9578544061302682, all budgets
  within/lowered ceilings; no unrelated dirty files.

## 6. OpenSpec validation and archive closeout

- [x] 6.1 Validate active change artifacts before implementation:
  `openspec validate compile-generated-schema-data --strict`,
  `openspec validate --specs --strict`, `openspec status --change
  compile-generated-schema-data --json`, and
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/compile-generated-schema-data`; confirm 5 new requirements/
  20 scenarios, modified spec title/requirement/scenario counts match existing
  specs, and requirement bodies ≤500 characters.
- [x] 6.2 After implementation archive the change; run
  `python3 cmake/gen_scenario_map.py --update-floors --root .` (never lower
  existing floors), `python3 cmake/check_architecture_docs.py --root . --write`
  and `python3 cmake/check_quality_gates_docs.py --root . --write`; verify
  facts modules 19, headers 553 (500 public + 53 detail), `source_cpp` 283,
  CLI 23, capabilities 244, requirements 1 911, scenarios 5 836, ADRs 125,
  archived changes 417, 14 platform contracts, 28 schemas; amend predecessor
  archives only where `check-change-facts` requires; run strict
  active/specs/archived validations and clean worktree check.

## Workflow follow-up

- Archive with OpenSpec after review/implementation; keep the full eight-cell
  matrix only in the final wave; if later changes alter facts, append
  same-commit predecessor amendment records rather than rewriting history.
- Optional separate follow-ups (not this change): `graphify update .`, stale
  traceability risk-reason wording, remaining `public-surface.tsv` six dated
  exceptions, and the test-support generated descriptor header split if it
  later becomes a compile bottleneck.
