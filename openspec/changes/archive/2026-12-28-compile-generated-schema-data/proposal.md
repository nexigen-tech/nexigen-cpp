# Proposal

## Why

The shared JSON-schema validation runtime is now compiled once in
`src/core/json_field.cpp` (ADR 0123), but the generated data and wrappers are
still header-resident. On clean `HEAD 32719a34`:

- **10 owner-generated headers** under
  `src/{app,chrono,com,exec,logging,metrics,recorder,tracing}/generated/json_schema_validation.hpp`
  and
  `tools/{nexigen-observe,nexigen-probe}/src/generated/json_schema_validation.hpp`
  total **5 446 lines**: **4 908 lines** of `constexpr` descriptor tables,
  **378 lines** of wrapper definitions/footer and **160 lines** of preamble
  (exec 1 306, logging 1 111, chrono 544, tracing 497, metrics 489, recorder
  423, probe 390, observe 334, app 216, com 136);
- they are included by **26 production parser translation units** (24 under
  `src/`, 2 under `tools/`) plus conformance/field-coverage tests. Exec's
  1 306-line header is parsed by four parser TUs, logging's 1 111 lines by
  five, tracing/metrics by four each; every TU repeats the same tables and
  inline wrapper definitions even though every owner target already links
  `nexigen_core`;
- the single `MAX_PRODUCTION_GENERATED_LINES = 6000` header ceiling is
  **90.8 % consumed** (554 lines of headroom). One more config schema wave
  would force raising a shrink-oriented generated-surface ceiling, contrary to
  the ADR 0122/ADR 0123 direction;
- moving cold-path serializer definitions out of headers is already the
  repository pattern (ADR 0031–0035, rule 8.7); generated schema tables and
  wrappers are the last large cold-path block still compiled inline from
  headers.

The tables and wrappers are cold-path data, not can-be-inlined hot code. The
runtime already has one compiled definition; the remaining duplication is the
parse/AST cost and header volume of generated schema data.

## What Changes

- **Pair every generated owner header with a compiled owner unit.** The
  generator emits declaration-only `generated/json_schema_validation.hpp` plus
  private `generated/json_schema_validation.cpp` for each owner (including the
  recorder mirror): the header includes `<nexigen/core/json_field.hpp>`, aliases
  `ValidationFailure`, keeps schema markers and declares every
  `validate_<schema>`/`validate_<schema>_<profile>`/`normalize_<schema>_<profile>`
  symbol; the compiled unit owns the `constexpr` descriptor tables and
  out-of-line definitions calling the single shared
  `nexigen::core::detail::json_schema` runtime. No engine definitions, no
  public header, no new module/target/CLI.
- **Compact, two-tier generated-surface guard and manifest v3.**
  `generate_json_schema_contracts.py` and
  `check_json_contract_generated.py` verify both files byte-for-byte, reject
  tables/function bodies in headers and engine tokens in either file, enforce
  `MAX_PRODUCTION_HEADER_LINES = 800` (down from 6 000; expected ~400) and
  `MAX_PRODUCTION_UNIT_LINES = 8000` (expected ~5 370), and report
  `production_engine_copies=0`, header/unit/total lines and per-owner header
  + source paths. The production manifest becomes
  `# production_descriptors 3` with a `source` column (12 columns); profile
  `sha256` digest semantics/values stay unchanged. Invalid input still writes
  nothing.
- **Wire compiled units into existing CMake targets and test link closure.**
  Add each generated `.cpp` to its existing owner target (`nexigen_app`,
  `nexigen_chrono`, `nexigen_exec_manifest`, `nexigen_logging`,
  `nexigen_metrics`, `nexigen_recorder`, `nexigen_tracing`,
  `nexigen_observe_model`, `nexigen_probe_core`; `nexigen_com` picks it up via
  its existing `GLOB_RECURSE`). Update configure-baseline fixtures, make both
  conformance targets resolve observe/probe/com validators in COM-free and
  tools-off builds without adding tool targets, and switch
  `cmake/coverage-exclusions.tsv` from generated headers to compiled units.
  `source_cpp` 275 → **283**; total `.cpp` denominator 512 → **522** and
  `header_ratio` becomes **500/522 = 0.9578544061302682** (lowered with ADR
  0126); public headers stay 500/553/53, JSON reach/direct/closure and
  contracts stay unchanged.
- **Preserve validation behavior, diagnostics and cold-path guarantees.** All
  28 schemas (24 config), 62 valid/114 invalid examples, 24 validators, 26
  profiles, 1 normalizer, 1 141 field-coverage paths/2 365 rows/76 probes,
  node/field/required counts (1 073/803/299), `ValidationFailure` layout,
  first-failure order, `noexcept`/`JSON_NOEXCEPTION=1`, profile/normalization
  semantics and parser diagnostics remain identical; the compiled units stay
  cold-path with no file/Python/schema-object runtime dependency and no
  hot-path allocation/latency change.
- **Tests, traceability, docs and ADR 0126.** Add pattern-guard/fixture tests
  for every new surface and capability `quality/json-schema-compiled-data`
  (5 requirements/20 scenarios, floor 100.0), update existing schema/runtime
  gate and quality tests hardcoding generated line counts/source facts, add
  ADR 0126, update the manifest/report docs, AGENTS/rules/`openspec/config.yaml`,
  quality summary, glossary, CHANGELOG and facts. Expected facts after
  archive: `source_cpp` `275 -> 283`, `capabilities` `243 -> 244`,
  `requirements` `1906 -> 1911`, `scenarios` `5816 -> 5836`, `adrs`
  `124 -> 125`, `archived_changes` `416 -> 417`; modules 19, headers 553
  (500 public + 53 detail) and CLI 23 unchanged.

## Capabilities

### New Capabilities

- `quality/json-schema-compiled-data`: declaration-only owner headers, paired
  private compiled units with descriptor tables/definitions, two-tier volume
  ceilings and engine/table guards, deterministic generator + manifest v3,
  CMake/configure/conformance/coverage ownership, and preserved behavior,
  budgets, traceability, ADR and verification (5 requirements, 20 scenarios).

### Modified Capabilities

- `quality/json-schema-runtime`: generated production headers become
  declaration-only and compiled owner units carry tables/definitions; ceilings,
  report, manifest and surface facts update for the paired outputs.
- `quality/json-schema-production-validation`: generator/gates emit and check
  paired header/source outputs, source_cpp/ratio facts update, and COM-free/
  tools-off conformance link closure covers generated units.
- `quality/json-schema-enforcement`: profile validators/normalizers are
  declared in owner headers and defined in compiled generated units; surface
  counts and manifest v3/source checks update without changing 26 profiles.
- `quality/json-schema-conformance`: shared Python/C++ validation now uses
  declaration-only generated headers plus compiled owner tables/definitions;
  CTests and docs record the compiled-unit output and ADR 0126.

## Impact

- **Performance/latency/memory:** no hot-path change; JSON-schema validation
  remains cold-path and non-throwing. Moving cold tables and wrapper
  definitions out of 26 parser TUs into 10 owner-local compiled units removes
  repeated header parsing/AST/instantiation from owner parser TUs (expected
  compile-time improvement; measure in tasks) while keeping one definition per
  owner library/tool (the recorder mirror remains a separate owner copy as
  before). No new allocation, lock, thread or runtime schema object is added;
  no latency or real-time memory effect.
- **Public API/contracts:** no `include/`, public signature, config API,
  schema, example, profile semantics, JSON dialect, diagnostics, platform
  contract or telemetry change. Public headers stay 500 (553 total, 53
  detail), modules 19, CLI 23, `public-surface.tsv` six rows, 14 platform
  contracts and 28 schemas unchanged. `core/json_field.hpp` remains the
  existing accepted exception; `source_cpp` 275→283 and `header_ratio`
  0.9765625→0.9578544061302682 (500/522).
- **Code/generated/tooling:** generator render functions/manifest/guards, 10
  regenerated headers + 10 new private generated `.cpp` files, production
  manifest v3, CMake source lists for existing targets, configure fixtures,
  conformance test link closure, coverage exclusions, gate scripts/tests and
  `tests/quality/json_schema_compiled_data_test.py`.
- **Docs/records:** ADR 0126 and index, CHANGELOG, AGENTS/rule 8.7/config,
  JSON-schema/quality-gates/config-api docs, architecture/project
  overview/brief/Russian docs, glossary and generated facts/quality summary;
  historical ADRs and archives stay frozen.
- **Gates/verification:** strict OpenSpec validation;
  `check_json_contract_generated.py --report` (24/26/1/9,
  `engine_copies=0`, header ≤800, unit ≤8000, manifest v3);
  enforcement/compatibility/field-coverage/contract/build-budget/
  configure/install/layering gates; targeted conformance/parity/parser suites;
  CI tier, both coverage tiers and the canonical sequential eight-cell matrix
  with `-j 64`; no floor or existing ceiling lowered except the explicitly
  replaced generated-header ceiling split (ADR 0126).
