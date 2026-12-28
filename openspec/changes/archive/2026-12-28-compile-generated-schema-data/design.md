# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 32719a34`:

- 19 modules, 553 headers (500 public + 53 `detail/`), 275 `source_cpp`,
  23 CLI tools, 243 capabilities, 1 906 requirements, 5 816 scenarios, 124
  ADRs, 416 archived changes; 70 ratchet rows / 243 risk floors; 14 platform
  contracts; 28 JSON schemas (24 config), 62 valid / 114 invalid examples,
  `migration_candidates=0`; 24 production validators, 26 profiles, 1
  normalizer, 9 production owners; nodes 1 073 / 803 fields / 299 required;
  field coverage 1 141 paths / 2 365 rows / 76 probes;
- `include/nexigen/core/json_field.hpp` is 694 lines and
  `src/core/json_field.cpp` is 488 lines; all ten owner targets link
  `nexigen_core`; generated headers are private owner-local and not installed;
- 10 generated production headers total **5 446 lines**:
  `app` 216, `chrono` 544, `com` 136, `exec` 1 306, `logging` 1 111,
  `metrics` 489, `recorder` 423 (mirror), `tracing` 497, `nexigen-observe` 334,
  `nexigen-probe` 390. Breakdown: **160 lines** preamble/aliases, **4 908
  lines** descriptor tables/table markers, **378 lines** wrapper definitions
  and footer. The single `MAX_PRODUCTION_GENERATED_LINES = 6000` ceiling has
  554 lines headroom (90.8 % consumed);
- 26 production parser TUs include one owner header each: 2 app, 3 chrono,
  1 com, 4 exec, 5 logging, 4 metrics, 1 recorder, 4 tracing, 1 observe,
  1 probe. Conformance tests `tests/contracts/json_schema_conformance_test.cpp`
  and `tools/nexigen-observe/tests/json_schema_conformance_test.cpp`, plus
  `tests/support/field_coverage.hpp`, include all 10 headers and directly call
  observe/probe/recorder validators even when those tools or COM are disabled;
- `cmake/coverage-exclusions.tsv` excludes
  `src/*/generated/json_schema_validation.hpp` and
  `tools/*/src/generated/json_schema_validation.hpp` as generated code;
- `quality/build-budget.tsv`: `public_headers 500`, `header_ratio
  0.9765625` (500/512), JSON reach 1.4 % (7/500), direct carriers 6, closure
  >50 = 2; `public-surface.tsv` six rows; `header-size-budget` ceiling 0;
- configure fixtures `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`
  pin `nexigen_app`, `nexigen_chrono`, `nexigen_com` (COM only),
  `nexigen_exec_manifest`, `nexigen_logging`, `nexigen_metrics`,
  `nexigen_recorder`, `nexigen_tracing`, `nexigen_observe_model` (COM baseline)
  source lists; `nexigen_probe_core` is opt-in (`NEXIGEN_BUILD_PROBE=OFF` in
  the baseline);
- test-support generated header
  `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
  (7 123 lines) remains tool-test-only; only production owner outputs are in
  this change.

## Goals / Non-Goals

**Goals:**

- Make every owner production generated output a pair: a declaration-only
  `.hpp` and a compiled `.cpp` owning the schema/profile descriptor tables and
  out-of-line validator/normalizer definitions over the existing shared
  `nexigen::core::detail::json_schema` runtime.
- Lower the generated-header line ceiling from 6 000 to **800** (expected
  ~400 lines total) and add a separate compiled-unit ceiling **8 000**
  (expected ~5 370 lines), with fail-closed guards against table/body/engine
  reintroduction in headers and engine copies in either output.
- Deterministic generator outputs and production manifest
  `# production_descriptors 3` with a `source` column; preserve profile
  `sha256` values and all schema/profile semantics.
- Compile the units into existing owner targets with no new target, module,
  CLI, public header, link edge or install artifact; update configure fixtures,
  conformance link closure and coverage exclusions; lower `header_ratio` to
  500/522 = **0.9578544061302682** and record `source_cpp` 283.
- New capability `quality/json-schema-compiled-data` (5 requirements / 20
  scenarios), ADR 0126, traceability/facts/docs/tests and final sequential
  verification, including the full eight-cell matrix in the final wave.

**Non-Goals:**

- No schema, example, catalog/profile row, validator acceptance/rejection,
  diagnostic text, `ValidationFailure` layout, normalization behavior, error
  code, runtime format, public API or config API change.
- No new public header (`public_headers` 500/553/53 stays), module, CMake
  target, link dependency, CLI tool, schema, platform contract or telemetry
  metric; `core/json_field.hpp`/`src/core/json_field.cpp` runtime engine code
  and the six `public-surface.tsv` exceptions stay unchanged.
- No move of the test-support descriptor header
  (`tools/json-contracts/.../generated_json_schema_descriptors.hpp`) or its
  manifest; no Python-driven build-time validation, no runtime schema object,
  no file/Python dependency.
- No removal of parity/conformance/field-coverage gates or probes; no lowering
  of coverage/ratchet/traceability floors or unrelated ceilings (`public_headers`,
  JSON reach, direct carriers, closure >50 unchanged).

## Decisions

### D1 — Paired owner outputs: declaration header + compiled unit

For every owner in `production_header_map`, emit two private generated files
under the existing owner generated directory:

- `generated/json_schema_validation.hpp`: generated banner, `#pragma once`,
  `// clang-format off`, includes `<nlohmann/json.hpp>` and
  `<nexigen/core/json_field.hpp>`, `namespace
  nexigen::<owner>::generated_json_schema`, `ValidationFailure` alias to
  `::nexigen::core::detail::json_schema::ValidationFailure`, per-schema
  `// ---- schema: id@version ----` markers, Doxygen + declarations
  `[[nodiscard]] bool validate_<schema>(const nlohmann::json&, ValidationFailure&) noexcept;`,
  each `validate_<schema>_<profile>` declaration, and
  `void normalize_<schema>_<profile>(nlohmann::json&) noexcept;` where
  declared. No `namespace detail`, no table aliases/tables, no `constexpr`,
  no function bodies and no engine tokens.
- `generated/json_schema_validation.cpp`: generated banner, `#include
  "json_schema_validation.hpp"`, `// clang-format off`, explicit standard
  includes, same owner namespace, `namespace detail` with shared-runtime
  descriptor aliases and `constexpr` tables (retaining `// fields:`,
  `// property:`, `// node:`, `// profile:` markers and deterministic
  ordering), then out-of-line definitions of every validator/normalizer
  calling `detail::validate_descriptor(..., relax)` or
  `detail::normalize_lowercase_path(...)`. Table names/shape and wrapper
  signatures stay identical to the current generated header; definitions are
  no longer `inline` and live once per owner target. The recorder mirror gets
  its own `src/recorder/generated/json_schema_validation.{hpp,cpp}` pair in
  namespace `nexigen::recorder`, while `production_owner("recorder-config")`
  remains `exec` for manifest/catalog ownership.

The shared engine in `include/nexigen/core/json_field.hpp` /
`src/core/json_field.cpp` is unchanged (694/488 lines). Generated outputs
remain tracked private files, never under `include/`, never installed, never
included cross-module. Expected line split: header ~400 lines total (from
5 446); unit ~5 370 lines; combined ~5 770 (measured per owner recorded in
ADR 0126).

### D2 — Generator, manifest v3, report and two-tier guards

`cmake/generate_json_schema_contracts.py`:

- add `production_unit_path(owner)` returning the `.cpp` sibling and
  `production_output_map(compiled)` mapping both `.hpp`/`.cpp` paths to
  `(owner, schemas)`; `render_outputs` returns both files for every owner and
  the recorder mirror; test-support outputs stay byte-identical;
- replace `render_production_header` body/tables with the declaration-only
  renderer and add `render_production_unit`; keep deterministic bytes, no
  timestamps/host paths, and validate all schemas before writing any output;
- bump manifest to `# production_descriptors 3` with 12 fields:
  `# owner<TAB>schema<TAB>version<TAB>profile<TAB>header<TAB>source<TAB>validator_symbol<TAB>normalizer_symbol<TAB>nodes<TAB>fields<TAB>required<TAB>sha256`.
  `source` is the owner `.cpp` path; `sha256` keeps the existing
  schema/profile/descriptor digest semantics and values; `PRODUCTION_MANIFEST_FIELDS=12`;
  row key remains `(owner, schema, profile)`, 26 rows unchanged;
- report fields: `production_runtime=nexigen/core/json_field.hpp;
  production_engine_copies=0; production_header_lines=<H>;
  production_unit_lines=<U>; production_lines=<H+U>` plus per-owner `header=`
  and `source=` paths; retain 24 validators/26 profiles/1 normalizer/9 owners;
- guard both outputs: headers require shared runtime include/alias,
  `ValidationFailure` alias and declarations; headers forbid table markers
  (`kStrings_`, `kLiterals_`, `kEnumLiterals_`, `kProperties_`, `kRequired_`,
  `kNodeLists_`, `kNodes_`, `kSchema_`), `constexpr`, `// node:`, `// property:`,
  `validate_descriptor(...)` call, `normalize_lowercase_path(...)` and all
  `PRODUCTION_ENGINE_TOKENS`; units require `#include
  "json_schema_validation.hpp"`, descriptor tables (`constexpr`) and
  definitions, and forbid `PRODUCTION_ENGINE_TOKENS` (`validate_node(`,
  `PathBuffer`, struct definitions, `inline bool validate_descriptor(`,
  `kMaxRefDepth`) and inline engine definitions;
- ceilings: `MAX_PRODUCTION_HEADER_LINES = 800` (replaces the old header-only
  ceiling 6 000; ~2x measured, shrink-only direction) and
  `MAX_PRODUCTION_UNIT_LINES = 8000` (from ~5 370; bounds compiled schema
  data with ~2 600 lines headroom for future schemas). Exceeding either
  ceiling fails naming surface, owner, measured count and ceiling;
- `check_outputs`/`_check_header_file` check both files byte-for-byte with
  per-schema markers in both so stale/hand-edit diagnostics name schema,
  owner, file, field; missing either file names owner/schema/path; invalid
  schema still produces no writes. `check_json_contract_generated.py` and
  `check_json_schema_enforcement.py` understand manifest v3 and the `source`
  column (13 row indices); enforcement checks symbols declared in header and
  defined in unit, 26 profiles/24 config schemas unchanged.

### D3 — CMake ownership, configure baselines, conformance closure and coverage

- Add generated unit paths explicitly to existing targets:
  `nexigen_app` (`src/app/CMakeLists.txt`), `nexigen_chrono`
  (`src/chrono/CMakeLists.txt`), `nexigen_exec_manifest`
  (`src/exec/CMakeLists.txt`), `nexigen_logging` (`src/logging/CMakeLists.txt`),
  `nexigen_metrics` (`src/metrics/CMakeLists.txt`), `nexigen_recorder`
  (`src/recorder/CMakeLists.txt`), `nexigen_tracing`
  (`src/tracing/CMakeLists.txt`),
  `nexigen_observe_model` (`tools/nexigen-observe/CMakeLists.txt`), and
  `nexigen_probe_core` (`tools/nexigen-probe/CMakeLists.txt`).
  `src/com/CMakeLists.txt` uses `GLOB_RECURSE` and picks up
  `src/com/generated/json_schema_validation.cpp` automatically when COM is
  enabled; do not add a duplicate source. No generated `.hpp` is added to a
  CMake source list.
- Preserve target graph: no new target/module/link edge/install artifact;
  all owner targets already link `nexigen_core`.
- Conformance test closure (tests must still call all 10 validators in
  COM-free and tools-off configurations):
  - `nexigen_json_schema_conformance_tests` (`tests/CMakeLists.txt`):
    in the COM-free branch add
    `${PROJECT_SOURCE_DIR}/src/com/generated/json_schema_validation.cpp`
    beside `telemetry_spool_config.cpp`; always add
    `tools/nexigen-observe/src/generated/json_schema_validation.cpp` (or
    link an existing observe target without adding a tool target) because the
    target includes/calls observe validators without linking observe_model;
    when `NEXIGEN_BUILD_PROBE` is OFF add
    `tools/nexigen-probe/src/generated/json_schema_validation.cpp`, and when
    ON keep linking `nexigen_probe_core` (which carries its unit);
  - `nexigen_observe_json_schema_conformance_tests`
    (`tools/nexigen-observe/CMakeLists.txt`): observe unit comes from
    `nexigen_observe_model`; when probe is OFF add the probe generated unit,
    when ON link `nexigen_probe_core`. No new tool build options/targets.
- Regenerate `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` from
  fresh configure dumps: add generated units for the built module targets
  (app, chrono, exec_manifest, logging, metrics, recorder, tracing in both;
  com and observe_model in COM) and keep probe absent from the baseline.
  Verify `check_configure_baseline.py` and packaging/install tests. Also run
  an opt-in probe configure/build smoke for the probe target source list.
- Update `cmake/coverage-exclusions.tsv`: replace
  `src/*/generated/json_schema_validation.hpp` and
  `tools/*/src/generated/json_schema_validation.hpp` with the `.cpp` paths
  (reason: generated descriptor tables and thin runtime dispatch wrappers,
  exercised by owner/config/parity tests, generated code not hand-maintained
  coverage surface; ADR 0110/0126). Verify `--require-exclusion` and both
  coverage tiers keep floors unchanged.

### D4 — Surface, source facts and build budget

- Public surface unchanged: 500 public / 553 total / 53 detail headers,
  modules 19, CLI 23, six `public-surface.tsv` rows, 14 contracts, 28 schemas,
  JSON reach 1.4 % (7/500), direct carriers 6, JSON-free 219, closure >50 2,
  header-size budget 0, closure budget 40.
- `source_cpp` rises by the 8 new `src/*/generated/*.cpp` units from 275 to
  **283** (2 tools units do not affect `source_cpp` but do affect the ratio
  denominator); total `src/`+`tools/` `.cpp` count rises 512→**522**.
- `quality/build-budget.tsv` lowers `header_ratio` value and target from
  `0.9765625` to exact `0.9578544061302682` (500/522; reported as `0.958`)
  and changes the row ADR to `0126-compiled-schema-data.md`; ADR 0126 names
  `header_ratio` and the new value. Other budget rows unchanged.
- Active docs/tests hardcoding `source_cpp 275`, `500/512`,
  `0.9765625`/`0.977`, `5 446`, `6 000`, generated-header-table claims or
  `production_lines=5446` are updated to the new generated pair/report/values
  except historical ADRs/archives/dates.

### D5 — Behavior, layout and cold-path parity

- No changes to `core/json_field.hpp`/`core/json_field.cpp` engine definitions,
  descriptor field order/types, `ValidationFailure { char path[256]{};
  char keyword[64]{}; }`, `kMaxRefDepth=512`, first-failure traversal order,
  partial/allow-empty/lowercase profile semantics, or normalizer outputs.
- Out-of-line definitions remain `noexcept` and compile under
  `-fno-exceptions`/`JSON_NOEXCEPTION=1`, use no exceptions/loops/hot path,
  no file/Python/schema objects; owner parser TUs include declaration headers
  and link owner units through existing targets. Recorder mirror behavior is
  identical to its current inline copy.
- Profile digest `sha256` values in production manifest and descriptor
  nodes/fields/required counts must be byte-equal to baseline (data moved, not
  changed); 62/114 examples, parity corpus, conformance probes, field
  coverage (1 141/2 365/76) and parser/config suites stay green.
- This is a cold-path compile-surface change; no latency/std::alloc benchmark
  or hot-path allocation-trap change is expected. Still verify latency gates,
  rpath/install, link graph, and record any measured compile-time/object
  improvement in ADR 0126 without making it a gate.

### D6 — Tests, capability spec, traceability and documentation

- Update `tests/quality/json_contract_generated_gate_test.py`:
  demo fixture verifies `.hpp` declarations + `.cpp` tables/definitions and
  manifest v3 (12 columns + `source`), deterministic pair bytes, drift/hand
  edit in both files, missing header/source, engine tokens in header/unit,
  table/body-in-header rejection, header/unit ceiling violations (800/8000),
  invalid-schema no-partial-write snapshots, report fields, repository facts
  `source_cpp 283`.
- Update `tests/quality/json_schema_enforcement_gate_test.py`: generated
  fixture expects manifest v3/source column and declarations in header,
  definitions in unit; profile contract/coverage checks unchanged. Update
  `tests/quality/json_schema_runtime_test.py` to the revised
  `quality/json-schema-runtime` scenarios/titles (still 20 bindings) and new
  counts/ratio; update `test_suite_retirement_test.py`,
  `public_surface_compression_test.py` and any other quality tests hardcoding
  275/512/0.9765625/5446/6000. Do not weaken assertions.
- Add `tests/quality/json_schema_compiled_data_test.py` (<1 500 lines) with
  exactly 20 `# @scenario quality/json-schema-compiled-data#...` annotations
  matching the new capability spec; cover both output sets, guards, manifest
  v3/determinism/no-partial-write, CMake/configure/COM-free/tools-off/conformance
  closure/coverage exclusions, budgets/facts/traceability/docs. Register as
  `nexigen_json_schema_compiled_data_test` in `tests/CMakeLists.txt` in both
  Python branches with `LABELS "quality"`, timeout 120 and `SKIP_RETURN_CODE 77`.
- Update `quality/traceability.tsv` row for `quality/json-schema-compiled-data`
  naming the new test plus conformance/generated/enforcement gates;
  `quality/traceability-risk.tsv` row `standard` floor `100.0` with
  `measured 20/20`; `quality/scenario-map.tsv` and `quality/ratchet.tsv`
  floors updated after archive via `gen_scenario_map.py --update-floors`
  (never lower). Regenerate `docs/agents/quality-gates.md` summary region via
  `check_quality_gates_docs.py --write` after adding the risk row.
- ADR 0126 `docs/adr/0126-compiled-schema-data.md` (Accepted, 2026-12-28)
  records paired-output decision, exact measured header/unit lines/ceilings,
  manifest v3/report fields, CMake/coverage ownership, build-budget lowering,
  rejected alternatives and verification; add row to `docs/adr/README.md`.
  Update CHANGELOG, GLOSSARY/GLOSSARY_RUS (compiled generated schema unit /
  declaration-only generated header terms), AGENTS and
  `openspec/config.yaml` JSON-schema rule, `docs/agents/json-schema-*.md`,
  `platform-contracts.md` if needed, `docs/agents/architecture-rules.md` rule
  8.7/history, `docs/agents/quality-gates.md`, architecture/project overview/
  brief/Russian docs (+ paired `.doc` if source changes), config-api and
  module config docs mentioning generated headers/5 446/6 000/source_cpp 275/
  header_ratio 0.977. Freeze historical ADRs/archives/CHANGELOG history.
- Complete tasks include strict specs, static gates, targeted schema/parser
  suites, CI tier, both coverage tiers, and the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` in the final wave only.

## Risks / Trade-offs

- **Two-tier ceiling replaces one counter** — header surface is tighter
  (6 000→800), compiled data gets 8 000 with explicit headroom; ADR 0126 pins
  measured values and rationale so reviewers see this is not a silent
  relaxation. Reject single 6 000 total alternative in ADR 0126 because it
  would retain the imminent schema-growth blocker and mix cheap header parse
  surface with compiled data.
- **CMake/test link closure subtleties** — all 10 owner validators are called
  from conformance even when tools/COM are off; explicitly compile the
  observe/probe/com generated units in test targets when their libraries are
  not linked, avoid duplicate definitions when linking `nexigen_probe_core`,
  and verify COM-free, tools-off, observe-off, probe-on configurations.
- **Coverage exclusions could go stale** — replace header globs with compiled
  unit globs, run `coverage_report.py --require-exclusion` and both coverage
  tiers; keep generated code out of hand-maintained coverage while preserving
  module/branch floors.
- **Wide documentation/test sweep** — many active docs/tests hardcode 275,
  500/512, 5 446, 6 000 and header-table wording; tasks require a stale-token
  sweep (excluding historical ADR/archive/dates) and docs links/spec
  consistency/facts gates.
- **Recorder mirror duplication** — `src/recorder/generated` remains a mirror
  for `recd.json` loader and now gets its own compiled unit; this duplicates
  descriptor data between exec and recorder libraries as before (header copy
  before), preserving layering (recorder rank 4 cannot include exec rank 6).
- **Compiled generated code in binaries** — each owner static library carries
  one compiled copy of its descriptor tables; parser TUs no longer instantiate
  tables/wrappers; no hot-path or runtime file/Python dependency. Measure
  cold-path compile-time/object effects and keep manifest digest parity.

## Migration and verification

1. Update generator renderers/paths/manifest/guards/report; regenerate with
   `python3 cmake/generate_json_schema_contracts.py --root . --write`; record
   measured per-owner header/unit lines and update ADR 0126 values.
2. Wire existing CMake targets, conformance test source/link closure,
   configure fixtures and coverage exclusions; verify configure equivalence
   in COM/COM-free and opt-in probe build.
3. Update build budget (`header_ratio` 500/522 = 0.9578544061302682, ADR
   0126), hardcoded tests, fixture tests, new capability test/CTest and
   traceability rows; update quality summary region.
4. Update ADR/docs/glossary/CHANGELOG/AGENTS/config; run strict OpenSpec
   validation, all static gates, targeted conformance/parity/parser suites,
   CI tier, both coverage tiers and final sequential eight-cell matrix. Roll
   back is a revert of the change commit(s); regeneration restores inline
   headers if needed, with no runtime/API migration.

## Open Questions

- None; the remaining choices are mechanical (exact measured line counts are
  recorded during implementation, and probe configure verification depends
  only on enabling the existing opt-in option).
