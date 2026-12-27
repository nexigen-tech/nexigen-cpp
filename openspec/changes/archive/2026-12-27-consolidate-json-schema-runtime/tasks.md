# Tasks

Consolidate JSON-schema validation into one hand-written private runtime in
`nexigen_core` (declared in existing `include/nexigen/core/json_field.hpp`,
defined once in new `src/core/json_field.cpp`), reduce all 10 owner-generated
headers to compact descriptor tables + aliases/wrappers (11 136 → ≤6 000
lines, engine copies 0), and register `quality/json-schema-profiles.tsv` as a
versioned `json-schema-profiles` platform contract with baseline-aware
version/ADR enforcement. No schema/example/profile-row/parser behavior or
public API change; no new public header/module/target/CLI; public headers stay
500/553/53; `source_cpp` 274→275, `header_ratio` 0.984→0.982 (500/509),
contracts 13→14. Heavy builds/tests/coverage sequential with `-j 64`; final
wave alone runs the canonical full eight-cell matrix. Do not touch unrelated
dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 54dc53a8`: 19 modules, 553 headers
  (500 public + 53 detail), 274 `source_cpp`, 23 CLI, 240 capabilities,
  1 891 requirements, 5 756 scenarios, 121 ADRs, 413 archived changes;
  scenario map 2 936/5 756 = 51.01 %; 13 platform contracts; 28 JSON schemas
  (24 config), 62/114 examples, migration 0; 24 production validators/26
  profiles/1 normalizer/9 owners; generated owner headers 10 files / 11 136
  lines (596-line engine prefix each = 5 960 lines); JSON reach 1.4 % (7/500),
  direct carriers 6, JSON-free 219, closure 2; `header_ratio` 0.984 (500/508);
  public-surface 500/6; confirm `expected-facts.tsv` `before` matches.
- [x] 0.2 Record per-owner generated line counts and contents (exec 1 875,
  logging 1 680, chrono 1 113, tracing 1 066, metrics 1 058, recorder 992,
  probe 959, observe 903, app 785, com 705; tables+wrappers 5 176) and capture
  baseline parity/conformance/parser/JSON-gate outputs for before/after diff.

## 1. Shared private core runtime

- [x] 1.1 Add `nexigen::core::detail::json_schema` declarations inside
  existing `include/nexigen/core/json_field.hpp` (+ `<string_view>`): constants
  (`kNoIndex`, 11 `kFlagHas*`, 7 `kType*`, `kMaxRefDepth = 512U`),
  `LiteralKind`, `LiteralDescriptor`, `PropertyDescriptor`, `NodeDescriptor`,
  `SchemaDescriptor`, `ValidationFailure { char path[256]{}; char keyword[64]{}; }`,
  `validate_descriptor(..., bool relax_required) noexcept` and
  `normalize_lowercase_path(...) noexcept`; preserve exact field layout/order
  and add Doxygen comments; keep header below 1 000 lines and public
  namespace untouched.
- [x] 1.2 Create `src/core/json_field.cpp` and move the engine definitions
  verbatim from the generated template (`PathBuffer`, `fail`, `node_at`,
  `string_at`, `literal_equals`, `instance_type_bits`, `type_matches`,
  `has_property`, `check_type_and_literals`, `check_number`, `check_string`,
  `check_array`, `check_properties`, `check_additional`, `check_object`,
  `check_branches`, `validate_node`, `validate_descriptor`,
  `lowercase_node_text`, `path_segment_key`, `normalize_array_children`,
  `normalize_lowercase_path`) with identical `noexcept`/includes/first-failure
  order; `nexigen_core` GLOB builds it once; verify every owner module/tool
  links `nexigen_core` (app, chrono, com, exec, logging, metrics, recorder,
  tracing, observe, probe) without new links/targets/edges; no new public
  header.
- [x] 1.3 Update build/ownership fixtures and budgets: add
  `${SOURCE}/src/core/json_field.cpp` to `nexigen_core SOURCES` in both
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`;
  update `quality/build-budget.tsv` `header_ratio` value/target to
  0.9823182711198428 (500/509) with ADR
  `0123-shared-json-schema-runtime.md`; update
  `cmake/public-surface.tsv` reason for `nexigen/core/json_field.hpp` (keep 6
  rows/deadline); verify `source_cpp` 275, public 500/553/53, JSON reach 1.4 %
  (7/500), direct carriers 6, JSON-free 219, closure 50 = 2, header-size 0,
  fan-in ≤150, layering/detail-privacy/install/rpath gates.

## 2. Compact owner-generated headers and guardrails

- [x] 2.1 Update `cmake/generate_json_schema_contracts.py::render_production_header`
  to remove the 596-line engine template: include `<nexigen/core/json_field.hpp>`,
  alias `ValidationFailure`/descriptor types/constants to
  `::nexigen::core::detail::json_schema`, emit owner `detail` descriptor
  tables and thin `validate_<schema>`/`validate_<schema>_<profile>`/
  `normalize_<schema>_<profile>` wrappers calling shared
  `validate_descriptor`/`normalize_lowercase_path`; keep owner namespace,
  symbols, comments/markers (`// ---- schema:`, `// fields:`, `// property:`,
  `// node:`, `// profile:`) and deterministic ordering; keep production
  manifest format `# production_descriptors 2` (SHA values refreshed).
- [x] 2.2 Regenerate all 10 production headers + production manifest with
  `python3 cmake/generate_json_schema_contracts.py --root . --write`; verify
  byte-identical repeated runs, combined generated owner lines ≤6 000
  (record measured per-owner counts in ADR 0123), no engine tokens
  (`validate_node(`, `PathBuffer`, `struct ValidationFailure {`, `struct
  SchemaDescriptor {`, `struct NodeDescriptor {`, `inline bool
  validate_descriptor(`, `kMaxRefDepth`) in any generated header, and generated
  headers remain private owner-local (not installed/in CMake lists/cross-module
  included).
- [x] 2.3 Extend `cmake/check_json_contract_generated.py` / generator checks
  to require the shared runtime include and `ValidationFailure` alias, reject
  engine tokens/edited output/missing shared runtime, enforce the ≤6 000-line
  combined generated ceiling, and report shared runtime + `engine_copies=0` +
  generated lines while keeping 24 validators/26 profiles/1 normalizer/9 owners
  and deterministic drift diagnostics; validate invalid schema still produces
  no partial writes.
- [x] 2.4 Update fixture/gate tests: `tests/quality/json_contract_generated_gate_test.py`
  (fixture dummy core header if needed, assert shared include/aliases/tables/
  wrappers/no engine tokens; repository test replace `char path[256]` assertion
  with shared include/guard assertions; facts `source_cpp: 275`; report
  `engine_copies=0`/lines; stale/hand-edit tests); add missing-include,
  forbidden-engine-token and line-ceiling negative fixtures.

## 3. Versioned profile platform contract and baseline ratchet

- [x] 3.1 Add `json-schema-profiles` row to `quality/platform-contracts.tsv`
  (`owner=tools/nexigen-observe`, `kind=json-schema-profiles`, `version=1`,
  `source=quality/json-schema-profiles.tsv`, `marker=schema_profiles 1`,
  `adr=0123-shared-json-schema-runtime.md`); add `json-schema-profiles` to
  `ALLOWED_KINDS` in `cmake/check_contract_compatibility.py` and
  `docs/agents/platform-contracts.md`; keep existing 13 rows unchanged
  (contracts 13→14); `quality/json-schema-profiles.tsv` stays `# schema_profiles 1`
  with 26 semantically unchanged rows.
- [x] 3.2 Update `cmake/json_schema_engine.py::parse_profiles` to accept any
  positive `# schema_profiles N` (return N, error text `# schema_profiles N`)
  while keeping strict columns/profile tokens/path resolution/mandatory
  `partial`; update generator/engine callers/tests accordingly.
- [x] 3.3 Extend `cmake/check_json_schema_enforcement.py`:
  (a) synchronize profiles version/source/marker/accepted ADR with unique
  `json-schema-profiles` platform-contract row and fail on missing/duplicate/
  mismatch/marker drift; (b) add `--baseline PATH`/`--git-ref REF` (default
  HEAD; absent git baseline skips; explicit unreadable/malformed exits 2):
  changed/added/removed semantic profile rows require higher profile version
  (version decrease fails, unchanged rows pass); (c) report profile version/
  contract sync; preserve 26-profile/24-config/1-normalizer/1-normalizer checks.
- [x] 3.4 Update tests/fixtures: `tests/quality/json_schema_enforcement_gate_test.py`
  fixture writes `quality/platform-contracts.tsv` profile row + accepted ADR
  mentioning `platform-contracts` and `json-schema-profiles`; add version N,
  contract-sync failures, semantic change no-bump fail, bump+new ADR success,
  version decrease, row removal, marker drift, malformed header tests;
  `tests/quality/platform_contracts_gate_test.py` add accepted new-kind row
  case; `tests/quality/json_schema_engine_test.py` add version-N parse check;
  verify existing parity/engine tests remain green.

## 4. Behavior, conformance, coverage and docs/ADR

- [x] 4.1 Verify exact behavior/layout parity: conformance/parity fixtures
  (`tests/contracts/fixtures/parity`), 62 valid/114 invalid examples,
  24 validators/26 profiles/1 normalizer, `parser-partial` probes, field
  coverage (1 141 paths/2 365 rows/76 probes), production parser/config suites
  and validation diagnostics unchanged; add focused runtime branch tests if
  needed to keep `coverage.module core` line 97.6 / branch 89.3 floors (never
  lower floors); verify no hot-path/allocation/latency regression, no header
  prints, no new Python/file runtime dependency.
- [x] 4.2 Add `tests/quality/json_schema_runtime_test.py` with
  `@scenario quality/json-schema-runtime#...` tags for all 20 new scenarios,
  registered in `tests/CMakeLists.txt` in both Python branches with
  skip-return-77 like `public_surface_compression_test`; add scenario tags in
  conformance/enforcement/generated/platform tests as needed; update
  `quality/traceability.tsv` row and `quality/traceability-risk.tsv` row
  (`standard`, floor 100.0, 20/20) and annotate existing modified-spec
  scenario bindings if tests change.
- [x] 4.3 Add ADR 0123 (`docs/adr/0123-shared-json-schema-runtime.md`,
  Accepted, 2026-12-27) recording the single shared runtime
  location/layout/ABI, generated tables/wrappers-only contract, 11 136→measured
  line reduction/engine copies 0, profile contract `json-schema-profiles`
  version/baseline/ADR workflow, rejected alternatives, migration/regeneration
  steps and verification; add `docs/adr/README.md` row. Update
  `docs/agents/json-schema-production-validation.md`,
  `json-schema-enforcement.md`, `json-schema-conformance.md`,
  `json-schemas.md`, `platform-contracts.md`, `architecture-rules.md` rule
  8.7, AGENTS, `openspec/config.yaml` JSON-schema context,
  `docs/agents/quality-gates.md` (values: 500/553, 0.982/509, source_cpp 275,
  14 contracts, generated runtime/guard commands/ADRs), `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`/`.doc`, README facts, CHANGELOG,
  GLOSSARY/GLOSSARY_RUS and module config docs mentioning generated validators.
- [x] 4.4 Update all hardcoded counts/assertions in active tests/docs
  (`274`→`275` source_cpp, `508`→`509`, `0.984`→`0.982`, `13`→`14` contracts
  where current-state, `jq`/fixture generated header content/engine tokens,
  `public_surface_compression_test`/`quality-gates`/project docs/spec
  consistency/authorities); keep historical ADR snapshots frozen.

## 5. Traceability, closeout and final verification

- [x] 5.1 Verify specs: `openspec validate consolidate-json-schema-runtime --strict`,
  `openspec validate --specs --strict`, `openspec status --change ... --json`;
  MODIFIED delta requirements replace main requirement titles one-for-one with
  identical scenario counts (production-validation 3 reqs/14 scenarios,
  enforcement 3/14, conformance 2/9; new capability 5/20); confirm
  `check_architecture_docs --check-change-facts` and after archive facts.
- [x] 5.2 Run quality gates and targeted schema/config/conformance tests:
  `check_json_contract_generated --report`, `check_json_schema_enforcement
  --report`, `check_json_schema_compatibility --report`,
  `check_json_schema_field_coverage --report`, `check_contract_compatibility
  --report`, `check_build_budget`, `check_public_surface`, `check_json_free`,
  `check_header_size`, `check_header_closure`, `check_configure_baseline`,
  `check_layering`, `check_detail_privacy`, `check_docs_links`,
  `spec_consistency_test`, new runtime/enforcement/generated/platform/engine
  tests, conformance CTests, production parser suites, packaging/install tests.
- [x] 5.3 Archive closeout: archive change, regenerate scenario map/floors
  (5 776 scenarios, 70 gates, 241 capability floors; script-computed, never
  lower manually), refresh facts with `check_architecture_docs --write`;
  verify facts modules 19, headers_total 553, headers_public 500,
  headers_detail 53, source_cpp 275, cli_tools 23, capabilities 241,
  requirements 1 896, scenarios 5 776, adrs 122, archived_changes 414;
  amend predecessors and verify change facts/archive validation.
- [x] 5.4 Final sequential verification (only this wave runs full matrix):
  strict OpenSpec validations (active/specs/archived); `check_config_api
  --report`; JSON schema compatibility/generated/field-coverage/enforcement;
  contract/host/schema gates; targeted config/conformance/parser/bridge/tools/
  examples tests; full quality gates; `scripts/validate.sh --tier ci --j 64`;
  both coverage tiers `-j 64` (core floors preserved); canonical full
  eight-cell `scripts/run-test-matrix.sh -j 64`; temporary-copy negative
  fixtures (engine reintroduction, missing shared include, line ceiling,
  profile no-bump/marker drift/version decrease/contract removal, stale
  manifest/schema, public header added) fail closed; all cells/steps PASS with
  zero failures and only existing named skips; no generated logs committed;
  clean `git status`.


Archive fact corrections are recorded in `amendment.md`.
